/* evroute_core: see evroute_core.h. GPL-3.0-or-later. C99, no libc beyond memcpy/strlen. */
#include "evroute_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t ev_rd16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
void ev_wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

uint16_t ev_msgid(const uint8_t *msg, size_t len) {
    if (!msg || len < 6 || msg[0] != 0x40 || msg[1] != 0x40) return 0;
    return ev_rd16(msg + 4);
}

int ev_param_at(const uint8_t *msg, size_t len, size_t *off, uint16_t *id,
                const uint8_t **data, size_t *dlen) {
    size_t o = *off;
    if (o + 4 > len) return 0;
    uint16_t plen = ev_rd16(msg + o);
    if (plen < 4 || o + plen > len) return 0;
    *id = ev_rd16(msg + o + 2);
    *data = msg + o + 4;
    *dlen = plen - 4u;
    *off = o + plen;
    return 1;
}

/* --- small writer with bounds checking --- */
typedef struct { uint8_t *p; size_t n, cap; int bad; } wbuf;
static uint8_t *wreserve(wbuf *w, size_t k) {
    if (w->bad || w->n + k > w->cap) { w->bad = 1; return 0; }
    uint8_t *r = w->p + w->n; w->n += k; return r;
}
static void put_hdr(wbuf *w, uint16_t id, size_t datalen) {
    uint8_t *h = wreserve(w, 4);
    if (h) { ev_wr16(h, (uint16_t)(4 + datalen)); ev_wr16(h + 2, id); }
}
static void put_none(wbuf *w, uint16_t id) { put_hdr(w, id, 0); }
static void put_u8(wbuf *w, uint16_t id, uint8_t v) {
    put_hdr(w, id, 1); uint8_t *d = wreserve(w, 1); if (d) d[0] = v;
}
static void put_u16(wbuf *w, uint16_t id, uint16_t v) {
    put_hdr(w, id, 2); uint8_t *d = wreserve(w, 2); if (d) ev_wr16(d, v);
}
static void put_u32(wbuf *w, uint16_t id, uint32_t v) {
    put_hdr(w, id, 4); uint8_t *d = wreserve(w, 4); if (d) wr32(d, v);
}
static void put_str(wbuf *w, uint16_t id, const char *s) {  /* UTF-8 with trailing NUL */
    size_t k = strlen(s) + 1;
    if (k > 0xFFFF - 4) { w->bad = 1; return; }
    put_hdr(w, id, k); uint8_t *d = wreserve(w, k); if (d) memcpy(d, s, k);
}
static void put_bytes(wbuf *w, const uint8_t *s, size_t k) {
    uint8_t *d = wreserve(w, k); if (d) memcpy(d, s, k);
}
/* open a group param; returns its offset so close_group can fix the length */
static size_t open_group(wbuf *w, uint16_t id) { size_t at = w->n; put_hdr(w, id, 0); return at; }
static void close_group(wbuf *w, size_t at) {
    if (w->bad) return;
    size_t len = w->n - at;
    if (len > 0xFFFF) { w->bad = 1; return; }
    ev_wr16(w->p + at, (uint16_t)len);
}

/* --- component identifiers --- */
/* A component is a top-level group param whose first sub-param is 0x0000 (uint16 id). */
static int component_id_of(const uint8_t *data, size_t dlen, uint16_t *cid) {
    if (dlen < 6) return 0;
    if (ev_rd16(data) != 6 || ev_rd16(data + 2) != 0x0000) return 0;
    *cid = ev_rd16(data + 4);
    return 1;
}

static int id_used(const uint8_t *msg, size_t len, uint16_t cid) {
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl;
    while (ev_param_at(msg, len, &off, &id, &d, &dl)) {
        uint16_t c;
        if (id == EV_ID_VEHICLE_INFO || id == EV_ID_VEHICLE_STATUS) continue; /* replaced */
        if (component_id_of(d, dl, &c) && c == cid) return 1;
    }
    return 0;
}

static uint16_t free_component_id(const uint8_t *msg, size_t len, uint16_t start, uint16_t avoid) {
    uint16_t c = start;
    for (int i = 0; i < 0x100; i++, c++) {
        if (c != avoid && !id_used(msg, len, c)) return c;
    }
    return 0;
}

/* merge msgids into a 0x0006/0x0007 list, skipping ones already present */
static void put_merged_list(wbuf *w, uint16_t id, const uint8_t *d, size_t dl,
                            const uint16_t *extra, size_t n_extra) {
    size_t add = 0;
    for (size_t i = 0; i < n_extra; i++) {
        int have = 0;
        for (size_t j = 0; j + 1 < dl; j += 2) if (ev_rd16(d + j) == extra[i]) { have = 1; break; }
        if (!have) add++;
    }
    put_hdr(w, id, dl + 2 * add);
    put_bytes(w, d, dl);
    for (size_t i = 0; i < n_extra; i++) {
        int have = 0;
        for (size_t j = 0; j + 1 < dl; j += 2) if (ev_rd16(d + j) == extra[i]) { have = 1; break; }
        if (!have) { uint8_t *p = wreserve(w, 2); if (p) ev_wr16(p, extra[i]); }
    }
}

static const uint16_t SENT_EXTRA[] = { EV_MSG_STATUS_UPDATE };
static const uint16_t RECV_EXTRA[] = { EV_MSG_STATUS_START, EV_MSG_STATUS_STOP };

size_t ev_rewrite_identify(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap,
                           const ev_vehicle_t *veh) {
    if (!in || !out || !veh || !veh->name || ev_msgid(in, in_len) != EV_MSG_IDENTIFY_INFO) return 0;
    size_t declared = ev_rd16(in + 2);
    if (declared != in_len) return 0;

    /* the whole message must parse cleanly, and carry exactly one 0x0006 and one 0x0007 */
    size_t off = 6; uint16_t id; const uint8_t *d; size_t dl; int n6 = 0, n7 = 0;
    while (ev_param_at(in, in_len, &off, &id, &d, &dl)) {
        if (id == EV_ID_MSGS_SENT) n6++;
        if (id == EV_ID_MSGS_RECV) n7++;
    }
    if (off != in_len || n6 != 1 || n7 != 1) return 0;

    uint16_t info_cid = free_component_id(in, in_len, 0x0020, 0xFFFF);
    uint16_t stat_cid = free_component_id(in, in_len, (uint16_t)(info_cid + 1), info_cid);
    if (!info_cid || !stat_cid) return 0;

    wbuf w = { out, 0, out_cap, 0 };
    put_bytes(&w, in, 6);                       /* 40 40 LL LL 1D 01; length fixed below */
    off = 6;
    while (ev_param_at(in, in_len, &off, &id, &d, &dl)) {
        if (id == EV_ID_MSGS_SENT)
            put_merged_list(&w, id, d, dl, SENT_EXTRA, sizeof SENT_EXTRA / sizeof *SENT_EXTRA);
        else if (id == EV_ID_MSGS_RECV)
            put_merged_list(&w, id, d, dl, RECV_EXTRA, sizeof RECV_EXTRA / sizeof *RECV_EXTRA);
        else if (id == EV_ID_VEHICLE_INFO || id == EV_ID_VEHICLE_STATUS)
            continue;                            /* never two of ours */
        else
            put_bytes(&w, d - 4, dl + 4);
    }

    /* 20 VehicleInformationComponent (identity.c info_copy order) */
    size_t g = open_group(&w, EV_ID_VEHICLE_INFO);
    put_u16(&w, 0x0000, info_cid);
    put_str(&w, 0x0001, "VehicleInformationComponent");
    put_u8 (&w, 0x0002, EV_ENGINE_ELECTRIC);
    put_str(&w, 0x0006, veh->name);
    put_str(&w, 0x0008, veh->name);
    put_u8 (&w, 0x000B, veh->dc_connector);
    put_u8 (&w, 0x000B, EV_CONNECTOR_AC);
    put_u32(&w, 0x000C, veh->dc_max_w);
    put_u32(&w, 0x000E, veh->ac_max_w);
    close_group(&w, g);

    /* 21 VehicleStatusComponent: which status params we will send */
    g = open_group(&w, EV_ID_VEHICLE_STATUS);
    put_u16(&w, 0x0000, stat_cid);
    put_str(&w, 0x0001, "VehicleStatusComponent");
    put_none(&w, 0x0003);   /* Range */
    put_none(&w, 0x0006);   /* LowRangeWarning */
    put_none(&w, 0x000B);   /* RangeElectric */
    put_none(&w, 0x000F);   /* LowRangeWarningElectric */
    put_none(&w, 0x0015);   /* EV battery energy (min/current/max/SOC block) */
    put_none(&w, 0x001E);   /* full-charge range */
    close_group(&w, g);

    if (w.bad || w.n > 0xFFFF) return 0;
    ev_wr16(out + 2, (uint16_t)w.n);
    return w.n;
}

size_t ev_build_status(uint8_t *out, size_t out_cap, const ev_status_t *st) {
    if (!out || !st || !st->charging_json || !st->consumption_json) return 0;
    if (st->min_wh > st->max_wh || st->current_wh < st->min_wh || st->current_wh > st->max_wh) return 0;
    if (st->soc_e3 > 100000) return 0;
    wbuf w = { out, 0, out_cap, 0 };
    uint8_t *h = wreserve(&w, 6);
    if (h) { h[0] = 0x40; h[1] = 0x40; ev_wr16(h + 4, EV_MSG_STATUS_UPDATE); }
    put_u16(&w, 0x0003, st->range_km);
    put_u8 (&w, 0x0006, st->low_range_warning ? 1 : 0);
    put_u16(&w, 0x000B, st->range_km);
    put_u8 (&w, 0x000F, st->low_range_warning ? 1 : 0);
    put_u32(&w, 0x0015, st->min_wh);
    put_u32(&w, 0x0016, st->current_wh);
    put_u32(&w, 0x0017, st->max_wh);
    put_u32(&w, 0x0018, st->soc_e3);
    put_str(&w, 0x001A, st->charging_json);
    put_str(&w, 0x001B, st->consumption_json);
    put_u16(&w, 0x001E, st->full_range_km);
    if (w.bad || w.n > 0xFFFF) return 0;
    ev_wr16(out + 2, (uint16_t)w.n);
    return w.n;
}

/* ---------------- live car data ---------------- */

/* value of "key=" at the start of a line, or NULL */
static const char *kv(const char *text, const char *key) {
    size_t k = strlen(key);
    const char *p = text;
    while (p && *p) {
        if (strncmp(p, key, k) == 0 && p[k] == '=') return p + k + 1;
        p = strchr(p, '\n');
        if (p) p++;
    }
    return 0;
}
static int kv_num(const char *text, const char *key, double *out) {
    const char *v = kv(text, key);
    char *end;
    if (!v) return 0;
    double d = strtod(v, &end);
    if (end == v) return 0;
    *out = d;
    return 1;
}
static int kv_is(const char *text, const char *key, double want) {
    double d;
    return kv_num(text, key, &d) && d == want;
}

int ev_live_parse(const char *text, ev_live_t *lv) {
    if (!text || !lv) return 0;
    memset(lv, 0, sizeof *lv);
    if (!kv_is(text, "end", 1)) return 0;
    double d, s;
    if (kv_num(text, "charge.currentChargeLevel", &d) && d >= 0 && d <= 100) {
        lv->soc_pct = d; lv->has_soc = 1;
    }
    if (kv_num(text, "residual_energy.value", &d) && kv_is(text, "residual_energy.unit", 1) &&
        kv_is(text, "residual_energy.state", 1) && d > 0 && d < 200) {
        lv->energy_kwh = d; lv->has_energy = 1;
    }
    if (kv_num(text, "range_total.currentRangeValue", &d) && kv_is(text, "range_total.currentRangeUnit", 1) &&
        kv_is(text, "range_total.state", 1) && d >= 0 && d < 2000) {
        lv->range_km = d; lv->has_range = 1;
    }
    /* speed_cons_unit is not a unit: it was 15 on 2026-12-06 and 4 on 2026-12-07 with values on the
     * same scale (probably the drive/efficiency mode). Accept by plausible range instead. */
    {
        int ok = 1;
        for (int i = 0; i < 10 && ok; i++) {
            char kval[32], kst[32];
            snprintf(kval, sizeof kval, "speed_cons_%d.value", i + 1);
            snprintf(kst, sizeof kst, "speed_cons_%d.state", i + 1);
            if (!kv_num(text, kval, &d) || !kv_num(text, kst, &s) || s != 1 || d < 0.5 || d > 20) ok = 0;
            else lv->cons_wh_per_m[i] = d / 10.0;
        }
        lv->has_cons = ok;
    }
    if (kv_num(text, "grade_rise.value", &d) && kv_is(text, "grade_rise.state", 1) && d > 0 && d < 500 &&
        kv_num(text, "grade_fall.value", &s) && kv_is(text, "grade_fall.state", 1) && s > 0 && s < 500) {
        lv->rise_wh_per_m = d / 10.0; lv->fall_wh_per_m = s / 10.0; lv->has_grade = 1;
    }
    /* auxiliary consumers: all four valid (state 1, 0..20 kW each), or none is used */
    {
        static const char *const AUX[4] = { "aux_tme_interior", "aux_tme_components", "aux_comfort", "aux_residual" };
        double sum = 0;
        int ok = 1;
        for (int i = 0; i < 4 && ok; i++) {
            char kval[40], kst[40];
            snprintf(kval, sizeof kval, "%s.value", AUX[i]);
            snprintf(kst, sizeof kst, "%s.state", AUX[i]);
            if (!kv_num(text, kval, &d) || !kv_is(text, kst, 1) || d < 0 || d > 200) ok = 0;
            else sum += d * 100.0;
        }
        if (ok) { lv->aux_w = sum; lv->has_aux = 1; }
    }
    return 1;
}

double ev_smooth_aux(ev_smooth_t *sm, const ev_live_t *lv, double dt_s) {
    if (!sm) return EV_AUX_DEFAULT_W;
    if (lv && lv->has_aux) {
        if (!sm->aux_valid) { sm->aux_avg = lv->aux_w; sm->aux_valid = 1; }
        else {
            double k = dt_s <= 0 ? 0 : dt_s >= EV_AUX_TAU_S ? 1.0 : dt_s / EV_AUX_TAU_S;
            sm->aux_avg += (lv->aux_w - sm->aux_avg) * k;
        }
    }
    if (!sm->aux_valid) return EV_AUX_DEFAULT_W;
    return (double)(long)(sm->aux_avg / EV_AUX_STEP_W + 0.5) * EV_AUX_STEP_W;
}

uint32_t ev_smooth_max(ev_smooth_t *sm, uint32_t raw_max_wh, uint32_t current_wh) {
    if (!sm) return raw_max_wh;
    if (!sm->max_valid) { sm->max_avg = (double)raw_max_wh; sm->max_valid = 1; }
    else sm->max_avg += ((double)raw_max_wh - sm->max_avg) * EV_MAX_ALPHA;
    uint32_t out = (uint32_t)(sm->max_avg / (double)EV_MAX_STEP_WH + 0.5) * EV_MAX_STEP_WH;
    return out < current_wh ? current_wh : out;
}

int ev_live_apply(const ev_live_t *lv, ev_status_t *st) {
    int applied = 0;
    if (!lv || !st) return 0;
    if (lv->has_soc && lv->has_energy && lv->soc_pct >= 5) {
        uint32_t cur = (uint32_t)(lv->energy_kwh * 1000.0 + 0.5);
        uint32_t max = (uint32_t)(lv->energy_kwh * 100000.0 / lv->soc_pct + 0.5);
        if (max >= cur && max < 200000) {
            st->min_wh = 0; st->current_wh = cur; st->max_wh = max;
            st->soc_e3 = (uint32_t)(lv->soc_pct * 1000.0 + 0.5);
            applied |= 1;
        }
    }
    if (lv->has_range) {
        st->range_km = (uint16_t)(lv->range_km + 0.5);
        if (lv->has_soc && lv->soc_pct >= 5) {
            double full = lv->range_km * 100.0 / lv->soc_pct;
            if (full < 2000) st->full_range_km = (uint16_t)(full + 0.5);
        }
        st->low_range_warning = lv->range_km < 40 ? 1 : 0;
        applied |= 2;
    }
    return applied;
}

size_t ev_consumption_json(char *out, size_t cap, const ev_live_t *lv, double aux_w) {
    if (!out || !lv || !lv->has_cons || !lv->has_grade) return 0;
    size_t n = 0;
    int r = snprintf(out, cap, "{\"model_id\":12582921,\"vehicle_parameters\":{\"vehicle_auxiliary_power_w\":%.1f,"
                     "\"vehicle_consumption_values_wh_per_m\":[", aux_w);
    if (r < 0 || (size_t)r >= cap) return 0;
    n = (size_t)r;
    for (int i = 0; i < 10; i++) {
        r = snprintf(out + n, cap - n, "%s%.4f", i ? "," : "", lv->cons_wh_per_m[i]);
        if (r < 0 || (size_t)r >= cap - n) return 0;
        n += (size_t)r;
    }
    r = snprintf(out + n, cap - n, "],\"vehicle_altitude_gain_consumption_wh_per_m\":%.2f,"
                 "\"vehicle_altitude_loss_consumption_wh_per_m\":%.2f}}", lv->rise_wh_per_m, lv->fall_wh_per_m);
    if (r < 0 || (size_t)r >= cap - n) return 0;
    return n + (size_t)r;
}

/* energy_w_per_h shape from the E-GMP reference (77.4 kWh), normalised to 1.0 at the end */
static const double EWPH_SHAPE[21] = {
    0, 0.04737, 0.09539, 0.14666, 0.19598, 0.24270, 0.29332, 0.34199, 0.39131, 0.44192, 0.49124,
    0.53991, 0.58923, 0.64114, 0.68851, 0.74173, 0.79104, 0.84296, 0.89228, 0.94419, 1.0 };

size_t ev_charging_json(char *out, size_t cap, uint32_t max_wh, const uint32_t charge_w[11]) {
    if (!out || !charge_w || max_wh < 10000 || max_wh > 200000) return 0;
    size_t n = 0;
    int r = snprintf(out, cap, "{\"model_id\":12582922,\"vehicle_parameters\":{\"vehicle_energy_axis_wh\":[");
    if (r < 0 || (size_t)r >= cap) return 0;
    n = (size_t)r;
    for (int i = 0; i <= 10; i++) {
        r = snprintf(out + n, cap - n, "%s%lu", i ? "," : "", (unsigned long)(max_wh / 10u * (uint32_t)i));
        if (r < 0 || (size_t)r >= cap - n) return 0;
        n += (size_t)r;
    }
    r = snprintf(out + n, cap - n, "],\"vehicle_charge_axis_w\":[");
    if (r < 0 || (size_t)r >= cap - n) return 0;
    n += (size_t)r;
    for (int i = 0; i <= 10; i++) {
        r = snprintf(out + n, cap - n, "%s%lu", i ? "," : "", (unsigned long)charge_w[i]);
        if (r < 0 || (size_t)r >= cap - n) return 0;
        n += (size_t)r;
    }
    r = snprintf(out + n, cap - n, "],\"energy_w_per_h\":[");
    if (r < 0 || (size_t)r >= cap - n) return 0;
    n += (size_t)r;
    for (int i = 0; i < 21; i++) {
        r = snprintf(out + n, cap - n, "%s%.0f", i ? "," : "", EWPH_SHAPE[i] * (double)max_wh);
        if (r < 0 || (size_t)r >= cap - n) return 0;
        n += (size_t)r;
    }
    r = snprintf(out + n, cap - n, "],\"efficiency_factor\":0.95}}");
    if (r < 0 || (size_t)r >= cap - n) return 0;
    return n + (size_t)r;
}
