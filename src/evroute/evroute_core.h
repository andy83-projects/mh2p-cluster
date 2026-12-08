/* evroute_core: pure iAP2 message building for Apple Maps EV routing on MH2p.
 * No hooks, no I/O: everything here is unit-tested on the host (test_evroute_core.c).
 * GPL-3.0-or-later. Parameter layout after Open-HMG hmgapi-wireless-cp-aa (identity.c) and
 * samrum/egmp-carplay-ev-routing (ev_extension.c, CONTRACTS.md); see docs/ev-routing/PLAN.md.
 *
 * iAP2 control-session message: 40 40 LL LL MM MM <params>
 * parameter: LL LL II II <data>   (big-endian length incl. the 4-byte header, then id)
 */
#ifndef EVROUTE_CORE_H
#define EVROUTE_CORE_H
#include <stddef.h>
#include <stdint.h>

#define EV_MSG_IDENTIFY_INFO     0x1D01
#define EV_MSG_STATUS_START      0xA100  /* iPhone -> accessory */
#define EV_MSG_STATUS_UPDATE     0xA101  /* accessory -> iPhone */
#define EV_MSG_STATUS_STOP       0xA102  /* iPhone -> accessory */

#define EV_ID_MSGS_SENT          0x0006  /* Identify: messages sent by accessory */
#define EV_ID_MSGS_RECV          0x0007  /* Identify: messages received from device */
#define EV_ID_VEHICLE_INFO       0x0014  /* 20 VehicleInformationComponent */
#define EV_ID_VEHICLE_STATUS     0x0015  /* 21 VehicleStatusComponent */

#define EV_CONNECTOR_CCS         0
#define EV_CONNECTOR_CHADEMO     1
#define EV_CONNECTOR_AC          2
#define EV_ENGINE_ELECTRIC       2

typedef struct {
    const char *name;        /* display name in Apple Maps, e.g. "Audi e-tron" */
    uint8_t  dc_connector;   /* EV_CONNECTOR_CCS or _CHADEMO */
    uint32_t dc_max_w;       /* e.g. 150000 */
    uint32_t ac_max_w;       /* e.g. 11000 */
} ev_vehicle_t;

typedef struct {
    uint32_t min_wh, current_wh, max_wh;  /* battery energy */
    uint32_t soc_e3;                       /* state of charge x1000, 80% = 80000 */
    uint16_t range_km;                     /* current range */
    uint16_t full_range_km;                /* range at 100% */
    uint8_t  low_range_warning;            /* 0/1 */
    const char *charging_json;             /* model_id 12582922 contract, compact JSON */
    const char *consumption_json;          /* model_id 12582921 contract, compact JSON */
} ev_status_t;

/* Rewrite an outgoing IdentificationInformation (0x1D01) message:
 * merge 0xA101 into 0x0006 and 0xA100/0xA102 into 0x0007 (only ids not already listed;
 * Apple rejects a second 0x0006/0x0007 parameter), drop any existing 0x0014/0x0015
 * component, and append ours with component identifiers not used by any other component.
 * Returns the new length, or 0 if the input is not a well-formed 0x1D01 (caller then
 * passes the original on unchanged). */
size_t ev_rewrite_identify(const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap,
                           const ev_vehicle_t *veh);

/* Build a VehicleStatusUpdate (0xA101) message. Returns length or 0. */
size_t ev_build_status(uint8_t *out, size_t out_cap, const ev_status_t *st);

/* ---- live car data (/tmp/evdata, written by the HMI's EvDataFeed) ----
 * Units decoded on the e-tron P2873 US, 2026-12-06:
 *   charge.currentChargeLevel       state of charge, %
 *   residual_energy.value / .unit   kWh when unit == 1
 *   range_total.currentRangeValue   km when currentRangeUnit == 1 (327 km while the car showed ~203 mi)
 *   speed_cons_1..10.value          Wh per 10 m, accepted 0.5..20 (1.72 -> 0.172 Wh/m); speed_cons_unit
 *                                   is NOT a unit (15 one day, 4 the next, same scale)
 *   grade_rise / grade_fall .value  Wh per 10 vertical m (90.26 -> 9.03 Wh/m)
 *   aux_tme_interior, aux_tme_components, aux_comfort, aux_residual .value
 *                                   auxiliary consumers, read as 100 W per unit (2026-12-07: heat off
 *                                   0 + 0 + 0..0.7 + 5.3 = ~0.6 kW; heat on, interior 31.9 = 3.19 kW);
 *                                   state 4 / 655.35 = not available yet. Unit not yet confirmed by a
 *                                   parked max-heat test. */
typedef struct {
    int has_soc, has_energy, has_range, has_cons, has_grade, has_aux;
    double soc_pct, energy_kwh, range_km;
    double cons_wh_per_m[10];
    double rise_wh_per_m, fall_wh_per_m;
    double aux_w;                          /* sum of the four consumers, W */
} ev_live_t;

/* Parses an evdata snapshot. Returns 0 unless it ends with end=1. Each has_* is set only when the
 * value is present, valid (state 1) and in the unit decoded above. */
int ev_live_parse(const char *text, ev_live_t *lv);

/* Apply live values to a status (soc, energies, ranges). Returns a bitmask of what was applied:
 * 1 soc+energy, 2 range. Leaves fields alone that have no valid live value. */
int ev_live_apply(const ev_live_t *lv, ev_status_t *st);

/* Consumption contract (model 12582921) from the car's speed and grade tables; aux_w is the
 * auxiliary power. Returns length or 0. */
size_t ev_consumption_json(char *out, size_t cap, const ev_live_t *lv, double aux_w);

/* Smoothing between live updates, so Apple Maps does not recalculate on every small change.
 * Zero-initialise before first use. */
#define EV_AUX_DEFAULT_W  500.0   /* sent until the car reports its consumers */
#define EV_AUX_TAU_S      60.0    /* averaging time constant, s */
#define EV_AUX_STEP_W     25.0    /* sent value is rounded to this */
#define EV_MAX_ALPHA      0.05    /* weight of each new usable-capacity estimate */
#define EV_MAX_STEP_WH    100u    /* sent usable capacity is rounded to this */
typedef struct {
    int    aux_valid;     /* aux_avg holds a value */
    double aux_avg;       /* W, time-weighted average */
    int    max_valid;
    double max_avg;       /* Wh, running average of energy / SOC */
} ev_smooth_t;

/* Auxiliary power to send (W, multiple of EV_AUX_STEP_W): the car's consumers averaged over about
 * EV_AUX_TAU_S (dt_s = seconds since the last call). Without a valid value it keeps the last
 * average, or EV_AUX_DEFAULT_W if there has never been one. */
double ev_smooth_aux(ev_smooth_t *sm, const ev_live_t *lv, double dt_s);

/* Usable capacity to send (Wh, multiple of EV_MAX_STEP_WH, never below current_wh): energy / SOC
 * jumps by up to 1% each time the whole-percent SOC ticks over, so it is averaged. */
uint32_t ev_smooth_max(ev_smooth_t *sm, uint32_t raw_max_wh, uint32_t current_wh);

/* Charging contract (model 12582922): 11-point energy axis 0..max_wh with the given charge power
 * curve (W), 21-point energy_w_per_h scaled to max_wh. Returns length or 0. */
size_t ev_charging_json(char *out, size_t cap, uint32_t max_wh, const uint32_t charge_w[11]);

/* Helpers, also used by the hook and the tests. */
uint16_t ev_rd16(const uint8_t *p);
void     ev_wr16(uint8_t *p, uint16_t v);
uint16_t ev_msgid(const uint8_t *msg, size_t len);   /* 0 if not 40 40 framed */
/* Walk the top-level params of a message: returns 1 and fills id/data/dlen for index i. */
int      ev_param_at(const uint8_t *msg, size_t len, size_t *off, uint16_t *id,
                     const uint8_t **data, size_t *dlen);

#endif
