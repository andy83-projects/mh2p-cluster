/* evroute.so: Apple Maps EV routing over iAP2 for the Audi MH2p (dio_manager preload).
 * GPL-3.0-or-later. Design and evidence: docs/ev-routing/PLAN.md.
 *
 * Loaded by the dio_manager wrapper AFTER altscreen.so and dio_cluster.so in LD_PRELOAD, so
 * dio_cluster.so's hooks run first and pass on with dlsym(RTLD_NEXT) to ours; we see its
 * already-patched Identify (route guidance merged) and add the EV components to it.
 *
 * Off unless /mnt/app/eso/bin/apps/cluster/evroute.conf exists (the installer writes it when
 * settings.txt has ev_routing=1). Fail-open everywhere: anything unexpected passes the
 * original message on unchanged.
 *
 *   identify=1  phase 2a: advertise the e-tron as an EV in Identify (0x1D01)
 *   status=1    phase 2b: answer 0xA100 with 0xA101 VehicleStatusUpdate every interval_s
 *
 * Log: /mnt/ota/modkit/Logs/evroute-runtime.log (dio_manager runs as user carplay; that folder is
 * world-writable and the ModKit copies it to the card on the next insert, no SSH needed).
 */
#define _GNU_SOURCE
#include "evroute_core.h"
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdint.h>

#define CONF_PATH   "/mnt/app/eso/bin/apps/cluster/evroute.conf"
#define LOG_PATH    "/mnt/ota/modkit/Logs/evroute-runtime.log"  /* not evroute.log: the card is FAT (case-insensitive) and the ModKit writes Logs/EvRoute.log for the mod install */
#define LOG_LIMIT   600        /* lines per dio_manager start */
#define LOG_MAX_BYTES 300000L  /* then rotate to .1: the ModKit never clears its Logs folder (#19) */
#define JSON_MAX    4096

#define SYM_DEPLOY   "_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE"
#define SYM_SEND2SES "_ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE"
#define SYM_VIEWCTOR "_ZN4iap230CIAP2ControlSessionMessageViewC1ESt22_Vector_const_iteratorISt11_Vector_valISt13_Simple_typesIhEEES6_"

typedef int  (*fn_deploy_t)(void *session, const void *view);
typedef int  (*fn_send2ses_t)(void *link, const void *packet_view);
typedef void (*fn_viewctor_t)(void *self, const uint8_t *begin, const uint8_t *end);

static fn_deploy_t   real_deploy;
static fn_send2ses_t real_send2ses;
static fn_viewctor_t view_ctor;

static int g_enabled, g_identify, g_status;
static int g_interval_s = 10;
static char g_name[64] = "Audi e-tron";
static ev_vehicle_t g_veh;
static ev_status_t  g_st;
static char g_charging[JSON_MAX], g_consumption[JSON_MAX];

static volatile int g_subscribed;      /* iPhone sent 0xA100 and no 0xA102 since */
static volatile time_t g_last_sent;
static uint8_t g_ident_buf[8192];     /* lives for the session, like dio_cluster's buffer */
static int g_in_inject;               /* no re-entry from our own deploy */
static long g_logged;

static void elog(const char *fmt, ...) {
    if (g_logged >= LOG_LIMIT) return;
    FILE *f = fopen(LOG_PATH, "a");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) == 0 && ftell(f) >= LOG_MAX_BYTES) {
        /* rotate: keep the newest data, at most 2 x LOG_MAX_BYTES on disk */
        fclose(f);
        rename(LOG_PATH, LOG_PATH ".1");
        f = fopen(LOG_PATH, "a");
        if (!f) return;
    }
    g_logged++;
    fprintf(f, "%ld ", (long)time(NULL));
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void elog_hex(const char *label, const uint8_t *p, size_t n) {
    char line[3 * 32 + 1];
    elog("%s (%u bytes):", label, (unsigned)n);
    for (size_t i = 0; i < n; i += 32) {
        size_t k = n - i < 32 ? n - i : 32, o = 0;
        for (size_t j = 0; j < k; j++) o += (size_t)snprintf(line + o, sizeof line - o, "%02x ", p[i + j]);
        elog("  %04x: %s", (unsigned)i, line);
    }
}

static int read_file(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t n = fread(buf, 1, cap - 1, f);
    int too_big = !feof(f);
    fclose(f);
    if (too_big) return 0;
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) n--;
    buf[n] = 0;
    return n > 0;
}

static void load_conf(void) {
    FILE *f = fopen(CONF_PATH, "r");
    if (!f) return;
    char line[512], charging_path[256] = "", consumption_path[256] = "";
    g_veh.dc_connector = EV_CONNECTOR_CCS; g_veh.dc_max_w = 150000; g_veh.ac_max_w = 11000;
    g_st.max_wh = 86500; g_st.soc_e3 = 80000; g_st.range_km = 300; g_st.full_range_km = 380;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *v;
        if (line[0] == '#' || !eq) continue;
        *eq = 0; v = eq + 1; v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(line, "identify")) g_identify = atoi(v);
        else if (!strcmp(line, "status")) g_status = atoi(v);
        else if (!strcmp(line, "interval_s")) g_interval_s = atoi(v);
        else if (!strcmp(line, "name")) snprintf(g_name, sizeof g_name, "%s", v);
        else if (!strcmp(line, "dc_max_w")) g_veh.dc_max_w = (uint32_t)strtoul(v, 0, 10);
        else if (!strcmp(line, "ac_max_w")) g_veh.ac_max_w = (uint32_t)strtoul(v, 0, 10);
        else if (!strcmp(line, "max_wh")) g_st.max_wh = (uint32_t)strtoul(v, 0, 10);
        else if (!strcmp(line, "soc_e3")) g_st.soc_e3 = (uint32_t)strtoul(v, 0, 10);
        else if (!strcmp(line, "range_km")) g_st.range_km = (uint16_t)atoi(v);
        else if (!strcmp(line, "full_range_km")) g_st.full_range_km = (uint16_t)atoi(v);
        else if (!strcmp(line, "charging_json")) snprintf(charging_path, sizeof charging_path, "%s", v);
        else if (!strcmp(line, "consumption_json")) snprintf(consumption_path, sizeof consumption_path, "%s", v);
    }
    fclose(f);
    if (g_interval_s < 5) g_interval_s = 5;
    g_veh.name = g_name;
    g_st.min_wh = 0;
    /* 32-bit only: no 64-bit division helper (__aeabi_uldivmod) needed at runtime */
    if (g_st.max_wh > 400000u) g_st.max_wh = 400000u;
    if (g_st.soc_e3 > 100000u) g_st.soc_e3 = 100000u;
    g_st.current_wh = (g_st.max_wh / 100u) * g_st.soc_e3 / 1000u;
    if (g_status && (!read_file(charging_path, g_charging, sizeof g_charging) ||
                     !read_file(consumption_path, g_consumption, sizeof g_consumption))) {
        elog("status: contract files missing or too big (%s, %s), status OFF", charging_path, consumption_path);
        g_status = 0;
    }
    g_st.charging_json = g_charging; g_st.consumption_json = g_consumption;
    g_enabled = g_identify || g_status;
}

/* Live values from the HMI's EvDataFeed (/tmp/evdata). Anything missing or in an unexpected unit
 * keeps the static evroute.conf value. Charging curve: placeholder until measured on a DC charge. */
#define EVDATA_PATH "/tmp/evdata"
static const uint32_t CHARGE_W[11] = { 150000, 150000, 150000, 150000, 150000, 150000,
                                       150000, 140000, 100000, 60000, 30000 };
static char g_live_charging[JSON_MAX], g_live_consumption[JSON_MAX];
static ev_smooth_t g_smooth;
static double g_aux_w = EV_AUX_DEFAULT_W;
static time_t g_last_live;

static int load_live(void) {
    char text[4096];
    ev_live_t lv;
    if (!read_file(EVDATA_PATH, text, sizeof text) || !ev_live_parse(text, &lv)) return -1;
    int applied = ev_live_apply(&lv, &g_st);
    /* (applied & 1): max_wh is this update's energy / SOC; average it (#8) */
    if (applied & 1) g_st.max_wh = ev_smooth_max(&g_smooth, g_st.max_wh, g_st.current_wh);
    time_t now = time(NULL);
    g_aux_w = ev_smooth_aux(&g_smooth, &lv, g_last_live ? (double)(now - g_last_live) : 0.0);
    g_last_live = now;
    if (ev_consumption_json(g_live_consumption, sizeof g_live_consumption, &lv, g_aux_w))
        { g_st.consumption_json = g_live_consumption; applied |= 4; }
    if ((applied & 1) && ev_charging_json(g_live_charging, sizeof g_live_charging, g_st.max_wh, CHARGE_W))
        { g_st.charging_json = g_live_charging; applied |= 8; }
    return applied;
}

/* view layout (libesoiap2 MessageView, see dio_manager_preload.c): [0] vtable, [1] begin, [2] end */
static void send_status(void *session) {
    int live = load_live();
    uint8_t frame[2 * JSON_MAX + 256], view[16];
    size_t n = ev_build_status(frame, sizeof frame, &g_st);
    if (!n || !view_ctor || !real_deploy) { elog("status: build/symbols failed (n=%u)", (unsigned)n); return; }
    memset(view, 0, sizeof view);
    view_ctor(view, frame, frame + n);
    g_in_inject = 1;
    int rc = real_deploy(session, view);
    g_in_inject = 0;
    g_last_sent = time(NULL);
    static int first = 1;
    if (first) { elog_hex("0xA101 first", frame, n); first = 0; }
    /* one line a minute, not every send (#19) */
    static unsigned long sends;
    static time_t last_logged;
    sends++;
    if (g_last_sent - last_logged >= 60) {
        elog("0xA101 sent x%lu: soc_e3=%u current_wh=%u max_wh=%u range_km=%u full_km=%u aux_w=%d live=%d rc=%d",
             sends, g_st.soc_e3, g_st.current_wh, g_st.max_wh, g_st.range_km, g_st.full_range_km,
             (int)g_aux_w, live, rc);
        if (live & 4) elog("consumption: %s", g_st.consumption_json);
        last_logged = g_last_sent;
    }
}

int _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE(
    void *self, const void *msgView) {
    if (!real_deploy) real_deploy = (fn_deploy_t)dlsym(RTLD_NEXT, SYM_DEPLOY);
    if (!real_deploy) return -1;
    if (!g_enabled || g_in_inject || !msgView) return real_deploy(self, msgView);

    uintptr_t *view = (uintptr_t *)msgView;  /* 32-bit on the unit */
    const uint8_t *b = (const uint8_t *)view[1], *e = (const uint8_t *)view[2];
    size_t len = (b && e > b) ? (size_t)(e - b) : 0;
    uint16_t msgid = ev_msgid(b, len);

    if (g_identify && msgid == EV_MSG_IDENTIFY_INFO) {
        size_t n = ev_rewrite_identify(b, len, g_ident_buf, sizeof g_ident_buf, &g_veh);
        if (n) {
            elog("IDENTIFY: %u -> %u bytes (EV components 0x14/0x15, 0xA100-0xA102)", (unsigned)len, (unsigned)n);
            elog_hex("IDENTIFY in", b, len);
            elog_hex("IDENTIFY out", g_ident_buf, n);
            view[1] = (uintptr_t)g_ident_buf;
            view[2] = (uintptr_t)(g_ident_buf + n);
        } else {
            elog("IDENTIFY: not rewritten (unexpected layout), passed on unchanged");
            elog_hex("IDENTIFY in", b, len);
        }
    }

    if (g_status && g_subscribed && (long)(time(NULL) - g_last_sent) >= (long)g_interval_s) send_status(self);
    return real_deploy(self, msgView);
}

/* incoming packets; layout per dio_manager_preload.c: view[1] = link packet, payload at +9 */
int _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE(void *self, const void *packetView) {
    if (!real_send2ses) real_send2ses = (fn_send2ses_t)dlsym(RTLD_NEXT, SYM_SEND2SES);
    if (!real_send2ses) return -1;
    if (g_enabled && packetView) {
        const uint8_t *d = (const uint8_t *)((const uintptr_t *)packetView)[1];
        if (d && d[9] == 0x40 && d[10] == 0x40) {
            uint16_t id = (uint16_t)((d[13] << 8) | d[14]);
            if (id == 0x1D02) elog("IdentificationAccepted");
            else if (id == 0x1D03) {
                uint16_t plen = (uint16_t)((d[11] << 8) | d[12]);
                elog("IdentificationRejected");
                if (plen >= 6 && plen <= 512) elog_hex("rejected params", d + 9, plen);
            } else if (id == EV_MSG_STATUS_START) {
                g_subscribed = 1; g_last_sent = 0;
                elog("0xA100 StartVehicleStatusUpdates from iPhone: EV identity accepted by iOS");
            } else if (id == EV_MSG_STATUS_STOP) {
                g_subscribed = 0;
                elog("0xA102 StopVehicleStatusUpdates");
            }
        }
    }
    return real_send2ses(self, packetView);
}

__attribute__((constructor)) static void evroute_load(void) {
    load_conf();
    if (!g_enabled) return;
    view_ctor = (fn_viewctor_t)dlsym(RTLD_DEFAULT, SYM_VIEWCTOR);
    elog("=== evroute loaded pid=%d identify=%d status=%d name=\"%s\" dc=%u ac=%u view_ctor=%p ===",
         (int)getpid(), g_identify, g_status, g_name, g_veh.dc_max_w, g_veh.ac_max_w, (void *)view_ctor);
}
