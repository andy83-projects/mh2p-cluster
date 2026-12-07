/* Host unit tests for evroute_core. Build and run: src/evroute/test.sh */
#include "evroute_core.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef struct { uint8_t b[2048]; size_t n; } buf;
static void p16(buf *m, uint16_t v) { ev_wr16(m->b + m->n, v); m->n += 2; }
static void param_raw(buf *m, uint16_t id, const void *d, size_t k) {
    p16(m, (uint16_t)(4 + k)); p16(m, id); memcpy(m->b + m->n, d, k); m->n += k;
}
static void param_list(buf *m, uint16_t id, const uint16_t *ids, size_t k) {
    p16(m, (uint16_t)(4 + 2 * k)); p16(m, id);
    for (size_t i = 0; i < k; i++) p16(m, ids[i]);
}
static void component(buf *m, uint16_t id, uint16_t cid, const char *name) {
    size_t at = m->n; p16(m, 0); p16(m, id);
    p16(m, 6); p16(m, 0); p16(m, cid);
    param_raw(m, 1, name, strlen(name) + 1);
    ev_wr16(m->b + at, (uint16_t)(m->n - at));
}
static void begin(buf *m) { m->n = 0; m->b[0] = 0x40; m->b[1] = 0x40; m->n = 4; p16(m, 0x1D01); }
static void end(buf *m) { ev_wr16(m->b + 2, (uint16_t)m->n); }

/* an Identify like Audi's after dio_cluster.so merged route guidance in */
static void sample_identify(buf *m, uint16_t extra_component_cid) {
    static const uint16_t sent[] = { 0xAE00, 0x5200, 0x5203 };
    static const uint16_t recv[] = { 0xAE01, 0x5201, 0x5202, 0x5204 };
    begin(m);
    param_raw(m, 0x0000, "MMI", 4);
    param_raw(m, 0x0001, "MH2p", 5);
    param_raw(m, 0x0002, "Audi AG", 8);
    param_list(m, 0x0006, sent, 3);
    param_list(m, 0x0007, recv, 4);
    component(m, 0x0010, 0x0001, "USB");
    component(m, 0x0011, 0x0002, "Bluetooth");
    component(m, 0x0018, 0x0003, "WiFi");
    component(m, 0x001E, 0x0010, "RouteGuidanceDisplayComponent");
    if (extra_component_cid) component(m, 0x0019, extra_component_cid, "Other");
    end(m);
}

static int count_param(const uint8_t *msg, size_t len, uint16_t want) {
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl; int n = 0;
    while (ev_param_at(msg, len, &off, &id, &d, &dl)) if (id == want) n++;
    return n;
}
static int list_has(const uint8_t *msg, size_t len, uint16_t list, uint16_t v, int *count) {
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl; *count = 0;
    while (ev_param_at(msg, len, &off, &id, &d, &dl))
        if (id == list) for (size_t j = 0; j + 1 < dl; j += 2) if (ev_rd16(d + j) == v) (*count)++;
    return *count > 0;
}
static int parses_fully(const uint8_t *msg, size_t len) {
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl;
    while (ev_param_at(msg, len, &off, &id, &d, &dl)) {}
    return off == len && ev_rd16(msg + 2) == len;
}
static int group_subparam(const uint8_t *msg, size_t len, uint16_t group, uint16_t sub,
                          const uint8_t **sd, size_t *sdl) {
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl;
    while (ev_param_at(msg, len, &off, &id, &d, &dl)) {
        if (id != group) continue;
        /* params inside a group use the same framing; walk them with a fake 6-byte header */
        size_t o = 0;
        while (o + 4 <= dl) {
            uint16_t pl = ev_rd16(d + o), pid = ev_rd16(d + o + 2);
            if (pl < 4 || o + pl > dl) return 0;
            if (pid == sub) { *sd = d + o + 4; *sdl = pl - 4u; return 1; }
            o += pl;
        }
    }
    return 0;
}

static const ev_vehicle_t VEH = { "Audi e-tron", EV_CONNECTOR_CCS, 150000, 11000 };

static void test_rewrite(void) {
    buf in, out; sample_identify(&in, 0);
    size_t n = ev_rewrite_identify(in.b, in.n, out.b, sizeof out.b, &VEH);
    CHECK(n > in.n);
    CHECK(parses_fully(out.b, n));
    CHECK(ev_msgid(out.b, n) == EV_MSG_IDENTIFY_INFO);
    CHECK(count_param(out.b, n, 0x0006) == 1);
    CHECK(count_param(out.b, n, 0x0007) == 1);
    CHECK(count_param(out.b, n, 0x0014) == 1);
    CHECK(count_param(out.b, n, 0x0015) == 1);
    CHECK(count_param(out.b, n, 0x001E) == 1);   /* route guidance kept */
    int c;
    CHECK(list_has(out.b, n, 0x0006, 0xA101, &c) && c == 1);
    CHECK(list_has(out.b, n, 0x0006, 0x5200, &c) && c == 1); /* existing kept */
    CHECK(list_has(out.b, n, 0x0007, 0xA100, &c) && c == 1);
    CHECK(list_has(out.b, n, 0x0007, 0xA102, &c) && c == 1);
    CHECK(list_has(out.b, n, 0x0007, 0x5204, &c) && c == 1);
    const uint8_t *sd; size_t sdl;
    CHECK(group_subparam(out.b, n, 0x0014, 0x0002, &sd, &sdl) && sdl == 1 && sd[0] == 2);
    CHECK(group_subparam(out.b, n, 0x0014, 0x0006, &sd, &sdl) && strcmp((const char *)sd, "Audi e-tron") == 0);
    CHECK(group_subparam(out.b, n, 0x0014, 0x000C, &sd, &sdl) && sdl == 4 &&
          ((uint32_t)sd[0] << 24 | sd[1] << 16 | sd[2] << 8 | sd[3]) == 150000);
    CHECK(group_subparam(out.b, n, 0x0014, 0x0000, &sd, &sdl) && ev_rd16(sd) == 0x0020);
    CHECK(group_subparam(out.b, n, 0x0015, 0x0000, &sd, &sdl) && ev_rd16(sd) == 0x0021);
    CHECK(group_subparam(out.b, n, 0x0015, 0x001E, &sd, &sdl) && sdl == 0);
    /* untouched params byte-identical at the front */
    CHECK(memcmp(out.b + 6, in.b + 6, 4 + 4 + 4 + 5 + 4 + 8) == 0);
}

static void test_idempotent(void) {
    buf in, once, twice; sample_identify(&in, 0);
    size_t n1 = ev_rewrite_identify(in.b, in.n, once.b, sizeof once.b, &VEH);
    size_t n2 = ev_rewrite_identify(once.b, n1, twice.b, sizeof twice.b, &VEH);
    CHECK(n1 && n1 == n2 && memcmp(once.b, twice.b, n1) == 0);
}

static void test_component_id_collision(void) {
    buf in, out; sample_identify(&in, 0x0020);   /* someone already uses 0x0020 */
    size_t n = ev_rewrite_identify(in.b, in.n, out.b, sizeof out.b, &VEH);
    const uint8_t *sd; size_t sdl;
    CHECK(n && group_subparam(out.b, n, 0x0014, 0x0000, &sd, &sdl) && ev_rd16(sd) == 0x0021);
    CHECK(group_subparam(out.b, n, 0x0015, 0x0000, &sd, &sdl) && ev_rd16(sd) == 0x0022);
}

static void test_rejects(void) {
    buf in, out; sample_identify(&in, 0);
    CHECK(ev_rewrite_identify(in.b, in.n - 1, out.b, sizeof out.b, &VEH) == 0);   /* length mismatch */
    buf bad = in; ev_wr16(bad.b + 4, 0x1D00);
    CHECK(ev_rewrite_identify(bad.b, bad.n, out.b, sizeof out.b, &VEH) == 0);     /* not 0x1D01 */
    bad = in; ev_wr16(bad.b + 6, 2);                                               /* param len < 4 */
    CHECK(ev_rewrite_identify(bad.b, bad.n, out.b, sizeof out.b, &VEH) == 0);
    CHECK(ev_rewrite_identify(in.b, in.n, out.b, in.n + 10, &VEH) == 0);          /* no room */
    /* two 0x0006 lists: refuse rather than guess */
    buf two; begin(&two); static const uint16_t l[] = { 1 };
    param_list(&two, 6, l, 1); param_list(&two, 6, l, 1); param_list(&two, 7, l, 1); end(&two);
    CHECK(ev_rewrite_identify(two.b, two.n, out.b, sizeof out.b, &VEH) == 0);
}

static void test_status(void) {
    ev_status_t st = { 0, 69200, 86500, 80000, 300, 380, 0, "{\"model_id\":12582922}", "{\"model_id\":12582921}" };
    uint8_t out[512];
    size_t n = ev_build_status(out, sizeof out, &st);
    CHECK(n > 6 && ev_msgid(out, n) == EV_MSG_STATUS_UPDATE && ev_rd16(out + 2) == n);
    CHECK(count_param(out, n, 0x0016) == 1 && count_param(out, n, 0x001A) == 1);
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl; int ok = 0;
    while (ev_param_at(out, n, &off, &id, &d, &dl))
        if (id == 0x0018) ok = (dl == 4 && ((uint32_t)d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3]) == 80000);
    CHECK(ok && off == n);
    ev_status_t bad = st; bad.current_wh = 90000;
    CHECK(ev_build_status(out, sizeof out, &bad) == 0);
    bad = st; bad.soc_e3 = 100001;
    CHECK(ev_build_status(out, sizeof out, &bad) == 0);
    CHECK(ev_build_status(out, 20, &st) == 0);
}

/* /tmp/evdata as EvDataFeed writes it, values from the e-tron on 2026-12-06 */
static const char *SAMPLE =
    "charge.chargeMode=0\ncharge.chargeState=1\ncharge.currentChargeLevel=91\n"
    "grade_fall.state=1\ngrade_fall.value=43.26\ngrade_rise.state=1\ngrade_rise.value=90.259995\n"
    "range_total.currentRangeUnit=1\nrange_total.currentRangeValue=327\nrange_total.state=1\n"
    "residual_energy.state=1\nresidual_energy.unit=1\nresidual_energy.value=70.0\n"
    "speed_cons_1.state=1\nspeed_cons_1.value=3.2200003\nspeed_cons_2.state=1\nspeed_cons_2.value=2.322\n"
    "speed_cons_3.state=1\nspeed_cons_3.value=1.7210001\nspeed_cons_4.state=1\nspeed_cons_4.value=1.7170001\n"
    "speed_cons_5.state=1\nspeed_cons_5.value=1.8690001\nspeed_cons_6.state=1\nspeed_cons_6.value=2.085\n"
    "speed_cons_7.state=1\nspeed_cons_7.value=2.085\nspeed_cons_8.state=1\nspeed_cons_8.value=2.42\n"
    "speed_cons_9.state=1\nspeed_cons_9.value=2.6750002\nspeed_cons_10.state=1\nspeed_cons_10.value=3.0890002\n"
    "speed_cons_unit=15\nts=11\nend=1\n";

static void test_live(void) {
    ev_live_t lv;
    CHECK(ev_live_parse(SAMPLE, &lv) == 1);
    CHECK(lv.has_soc && lv.soc_pct == 91 && lv.has_energy && lv.energy_kwh == 70.0);
    CHECK(lv.has_range && lv.range_km == 327 && lv.has_cons && lv.has_grade);
    CHECK(lv.cons_wh_per_m[0] > 0.321 && lv.cons_wh_per_m[0] < 0.323 && lv.cons_wh_per_m[3] > 0.171 && lv.cons_wh_per_m[3] < 0.172);
    CHECK(lv.rise_wh_per_m > 9.02 && lv.rise_wh_per_m < 9.03 && lv.fall_wh_per_m > 4.32 && lv.fall_wh_per_m < 4.33);

    ev_status_t st = { 0, 69200, 86500, 80000, 300, 380, 0, "{}", "{}" };
    CHECK(ev_live_apply(&lv, &st) == 3);
    CHECK(st.soc_e3 == 91000 && st.current_wh == 70000 && st.max_wh == 76923);
    CHECK(st.range_km == 327 && st.full_range_km == 359 && st.low_range_warning == 0);

    char js[1024];
    size_t n = ev_consumption_json(js, sizeof js, &lv, 500.0);
    CHECK(n > 0 && strstr(js, "\"model_id\":12582921") && strstr(js, "[0.3220,0.2322,0.1721,0.1717,"));
    CHECK(strstr(js, "\"vehicle_altitude_gain_consumption_wh_per_m\":9.03") != 0);
    static const uint32_t cw[11] = { 150000,150000,150000,150000,150000,150000,150000,140000,100000,60000,30000 };
    n = ev_charging_json(js, sizeof js, 76923, cw);
    CHECK(n > 0 && strstr(js, "\"vehicle_energy_axis_wh\":[0,7692,") && strstr(js, ",76920]"));
    CHECK(ev_charging_json(js, 40, 76923, cw) == 0);   /* too small: refuse, never truncate */

    /* wrong unit codes or no end marker: nothing is trusted */
    char bad[2048];
    snprintf(bad, sizeof bad, "%s", SAMPLE);
    char *u = strstr(bad, "residual_energy.unit=1"); u[21] = '2';
    u = strstr(bad, "speed_cons_3.value=1.7210001"); memcpy(u + 19, "99", 2);   /* 99.21: implausible */
    CHECK(ev_live_parse(bad, &lv) == 1 && !lv.has_energy && !lv.has_cons && lv.has_soc);
    CHECK(ev_live_apply(&lv, &st) == 2);   /* range only */
    snprintf(bad, sizeof bad, "%s", SAMPLE);
    u = strstr(bad, "speed_cons_unit=15"); memcpy(u + 16, "4\n", 2);   /* "mode" 4, as on 2026-12-07 */
    CHECK(ev_live_parse(bad, &lv) == 1 && lv.has_cons);
    snprintf(bad, sizeof bad, "%s", SAMPLE);
    *strstr(bad, "end=1") = 'x';
    CHECK(ev_live_parse(bad, &lv) == 0);
    CHECK(ev_live_parse(SAMPLE, &lv) == 1 && !lv.has_aux);   /* no consumers in the 2026-12-06 sample */
}

/* consumers as EvDataFeed writes them; values from the e-tron on 2026-12-07 */
static void aux_text(char *out, size_t cap, const char *interior, int st_interior) {
    snprintf(out, cap, "aux_comfort.state=1\naux_comfort.value=0.7\naux_residual.state=1\naux_residual.value=5.3\n"
             "aux_tme_components.state=1\naux_tme_components.value=0.0\n"
             "aux_tme_interior.state=%d\naux_tme_interior.value=%s\nend=1\n", st_interior, interior);
}

static void test_aux(void) {
    char t[512];
    ev_live_t lv;
    aux_text(t, sizeof t, "0.0", 1);                       /* heat off */
    CHECK(ev_live_parse(t, &lv) == 1 && lv.has_aux && lv.aux_w > 599 && lv.aux_w < 601);
    aux_text(t, sizeof t, "31.9", 1);                      /* heat on */
    CHECK(ev_live_parse(t, &lv) == 1 && lv.has_aux && lv.aux_w > 3789 && lv.aux_w < 3791);
    aux_text(t, sizeof t, "655.35", 4);                    /* not available yet (startup) */
    CHECK(ev_live_parse(t, &lv) == 1 && !lv.has_aux);
    aux_text(t, sizeof t, "655.35", 1);                    /* implausible even with state 1 */
    CHECK(ev_live_parse(t, &lv) == 1 && !lv.has_aux);

    ev_smooth_t sm;
    memset(&sm, 0, sizeof sm);
    CHECK(ev_smooth_aux(&sm, &lv, 10) == EV_AUX_DEFAULT_W);   /* nothing valid yet */
    aux_text(t, sizeof t, "0.0", 1); ev_live_parse(t, &lv);
    CHECK(ev_smooth_aux(&sm, &lv, 0) == 600);                /* first value is taken as is */
    aux_text(t, sizeof t, "31.9", 1); ev_live_parse(t, &lv);
    double a = ev_smooth_aux(&sm, &lv, 10);                   /* heater on: 1/6 of the way in 10 s */
    CHECK(a == 1125);                                         /* 600 + 3190/6 = 1131.7 -> 1125 */
    for (int i = 0; i < 30; i++) a = ev_smooth_aux(&sm, &lv, 10);
    CHECK(a == 3775 || a == 3800);                            /* settles near 3790 */
    CHECK((long)a % 25 == 0);
    aux_text(t, sizeof t, "655.35", 4); ev_live_parse(t, &lv);
    CHECK(ev_smooth_aux(&sm, &lv, 10) == a);                  /* a gap keeps the last average */
    CHECK(ev_smooth_aux(0, &lv, 10) == EV_AUX_DEFAULT_W);
}

static void test_smooth_max(void) {
    ev_smooth_t sm;
    memset(&sm, 0, sizeof sm);
    /* 2026-12-07: energy / whole-percent SOC gave 77500, 78176, 78059, 77706 Wh */
    CHECK(ev_smooth_max(&sm, 77500, 66650) == 77500);
    uint32_t m = ev_smooth_max(&sm, 78176, 66450);
    CHECK(m == 77500);                                        /* 77533.8 -> 77500, not a 676 Wh jump */
    m = ev_smooth_max(&sm, 78059, 66350);
    m = ev_smooth_max(&sm, 77706, 66050);
    CHECK(m == 77600 && m % EV_MAX_STEP_WH == 0);
    CHECK(ev_smooth_max(&sm, 60000, 77700) == 77700);          /* never below the energy we have */
}

int main(void) {
    test_live(); test_aux(); test_smooth_max();
    test_rewrite(); test_idempotent(); test_component_id_collision(); test_rejects(); test_status();
    if (fails) { fprintf(stderr, "%d check(s) failed\n", fails); return 1; }
    printf("evroute_core: all tests passed\n");
    return 0;
}
