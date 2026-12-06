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

/* Helpers, also used by the hook and the tests. */
uint16_t ev_rd16(const uint8_t *p);
void     ev_wr16(uint8_t *p, uint16_t v);
uint16_t ev_msgid(const uint8_t *msg, size_t len);   /* 0 if not 40 40 framed */
/* Walk the top-level params of a message: returns 1 and fills id/data/dlen for index i. */
int      ev_param_at(const uint8_t *msg, size_t len, size_t *off, uint16_t *id,
                     const uint8_t **data, size_t *dlen);

#endif
