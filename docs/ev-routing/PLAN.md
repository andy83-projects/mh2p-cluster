> Development record of the EV routing trial on a 2019 Audi e-tron (US, `MH2p_US_AUG35_P2873`). Issue numbers refer to [andy83-projects/mh2p-cluster](https://github.com/andy83-projects/mh2p-cluster/issues); paths under `mh2p_backups/` are on the developer's machine.

# Apple Maps EV routing over CarPlay (iAP2) for the Audi e-tron (MH2p)

Status (2026-12-07): **built and running on our e-tron.** iOS accepts the EV identification and `0xA101` status goes out every 10 s; live SOC/range from `EvDataFeed` is being verified, charging-curve calibration still needs a logged DC fast charge (#8). The sections below are the original plan and research, kept as the record.

## Goal

With CarPlay connected, Apple Maps should treat the e-tron as an EV in Maps → Vehicles. It should show the predicted battery % on arrival and add charging stops, using the car's live state of charge and range. Audi doesn't do this from the factory on MH2p. The iPhone side already supports it, as Apple showed at WWDC: the car identifies itself as an EV over iAP2 and then streams vehicle status.

## Reference implementation

[samrum/egmp-carplay-ev-routing](https://github.com/samrum/egmp-carplay-ev-routing) (GPL-3.0) does this on Hyundai/Kia E-GMP Gen5W head units and is confirmed working on a car (Ioniq 5, US). It has two parts.

1. **iAP2 identification** (`IdentificationInformation`, 0x1D01). It adds two components:
   - **VehicleInformation**: display name, engine type = electric, and the charge connectors with their maximum power (CCS and AC/J1772 or Type 2).
   - **VehicleStatus**, plus the message lists that announce it: the accessory sends `0xA101` VehicleStatusUpdate; the iPhone sends `0xA100` StartVehicleStatusUpdates and `0xA102` StopVehicleStatusUpdates.
2. **`0xA101` VehicleStatusUpdate**, sent about every 10 s while the iPhone is subscribed. Parameter IDs, from `src/native/ev_extension.c`:

   | ID | Type | Meaning |
   |---|---|---|
   | 3 / 11 | uint16 | Range, km (11 is RangeElectric; stock types it as Boolean, and EV routing needs uint16) |
   | 6 / 15 | bool | Low-range warning |
   | 21 | uint32 | Minimum battery energy, Wh |
   | 22 | uint32 | Current battery energy, Wh (live) |
   | 23 | uint32 | Maximum battery energy, Wh |
   | 24 | uint32 | State of charge × 1000 |
   | 26 | UTF-8 JSON | **Charging contract**, model_id 12582922 (power by energy curve) |
   | 27 | UTF-8 JSON | **Consumption contract**, model_id 12582921 (Wh/m, auxiliary W, altitude) |
   | 30 | uint16 | Full-charge range, km |

   The JSON field layout is in their `docs/CONTRACTS.md`. Their profiles are Hyundai numbers, so we would need e-tron curves: 95 kWh gross / 86.5 kWh net for the e-tron 55, peak DC charging around 150 kW, plus its charging curve. Those values are what make the arrival estimates accurate.

The project also says: re-pair the phone after installing (delete the pairing on both the car and the iPhone), because the iPhone caches identification. Sending status every 10 s and changing auxiliary power only at minute boundaries reduced repeated route recalculation.

## How it maps onto this repo

The MH2p iAP2 session for CarPlay runs in **`dio_manager`** (libiap2 C++), which this mod already wraps and preloads (`Update/dio_manager` loads `altscreen.so` and optionally `dio_cluster.so`).

`src/dio_manager_preload.c` (fifthBro's Porsche route guidance hook) **already does the hard part for a different feature.** It hooks `iap2::CIAP2ControlSessionModuleIdent::identificationInformation` and rebuilds the Identify message, extending the existing `0x0006` (messages the accessory sends) and `0x0007` (messages it receives) lists in place. Apple rejects duplicate 0x0006/0x0007 entries (0x1D03), a lesson already learned there. It also injects outgoing messages through `CIAP2ControlSession::deployMessage`, and watches incoming ones through `CIAP2Link::sendToSession`.

So EV routing needs:

| Piece | Where | Notes |
|---|---|---|
| Add `0xA101` to 0x0006 and `0xA100` / `0xA102` to 0x0007, and add the VehicleInformation and VehicleStatus component TLVs to Identify | New `src/evroute/evroute.c`, preloaded next to `altscreen.so` via the `dio_manager` wrapper, passing calls on with `dlsym(RTLD_NEXT)` | Must compose with `dio_cluster.so` when `carplay_turns` is on, since both edit the Identify message. Do the edit in one place, or chain carefully. |
| React to `0xA100` (start) / `0xA102` (stop) from the phone | Same hook, on the incoming path | Start or stop a 10 s timer. |
| Build and send `0xA101` | Same hook, `deployMessage` | Encode the TLVs ourselves (the reference reuses Hyundai's own serializer table; we don't have that). |
| Live SOC, range, capacity and auxiliary power | **Java side** (HMI, OSGi): read the e-tron's battery and range DSI, the same data the cockpit shows. Write it to a small file or PPS object (`/tmp/evstatus` or `/pps/...`). | The C hook reads it, so the vehicle bus is never touched. The DSI classes need to be found in the unit's stock `lsd.jar` (`javap`), e.g. the car hybrid/EV or range services. |
| Vehicle profile (connectors, curves) | `Mods/ClusterIntegration/ev_profile.json` on the card, plus `settings.txt` key `ev_routing=1` (off by default) | Same marker and settings pattern as the existing features. |
| Install / uninstall | `install.sh` copies `evroute.so`; it's backed up and recorded in the manifest like everything else | Add a test gate in `modkit/test/`. |
| Build | Same Docker QNX 6.5 toolchain as `src/altscreen/build.sh` | |

## Findings 2026-12-06 (after beta 5 on our e-tron)

**Our car already runs a working Identify rewrite.** Beta 5 preloads fifthBro's `dio_cluster.so` into `dio_manager` ("carplay turns", wireless only). Its strings show it rebuilds the outgoing Identify message (`IDENTIFY PATCHED: %zu -> %zu bytes (merged 0006/0007 + 001E)`, `RouteGuidanceDisplayComponent`) and injects `0x5200` through `deployMessage`. The road test showed CarPlay turn directions on the head-up display. That route guidance needs Apple to accept the patched Identify, so **the iPhone accepts an extended identification from our Audi unit on P2873.** EV routing is the same edit with two more components.

Symbols it hooks, which are present in our `dio_manager`'s libiap2 (exported from `dio_cluster.so`):
- `_ZN4iap230CIAP2ControlSessionModuleIdent25identificationInformationERKNS_8messages14identification42CMessageParameterIdentificationInformationE`
- `_ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE`
- `_ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE`
- `_ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE`

**Identify parameters for EV.** From Open-HMG/hmgapi-wireless-cp-aa `native/identity/identity.c`, the serializer the E-GMP mod uses on cars. The types are the serializer's codes: 5 = uint16, 6 = uint32, 8 = enum/uint8, 10 = UTF-8, 12 = none (a "supported" flag), 13 = group.

| Identify param | Content |
|---|---|
| **20 VehicleInformationComponent** (group) | 0, 1 (stock: component id and name) · **2 EngineType** enum: 0 gasoline, 1 diesel, **2 electric**, 3 CNG · **6** and **8** UTF-8 display name · **11** connector-type enum, repeated once per connector: **0 CCS**, 1 CHAdeMO, **2 AC** (J1772/Type 2) · **12** uint32 DC max power, W · **14** uint32 AC max power, W |
| **21 VehicleStatusComponent** (group) | stock status flags, with **3, 6, 11, 15** set to used · plus **21** and **30** (type none) to advertise the EV energy and full-range status |
| 24 WirelessCarPlayTransportComponent | unchanged (HMG only adds its theme params 5 and 6 here) |
| 30 (0x1E) RouteGuidanceDisplayComponent | already added by `dio_cluster.so` on our car |

On Hyundai the stock library also gets `iap2.init_info.use_vehicle_status=1`, which turns on the VehicleStatus messages. For us that means adding **0xA101** to the accessory-sent list (0x0006) and **0xA100/0xA102** to the received list (0x0007), merged in place like `dio_cluster.so` does for the 0x52xx messages.

**e-tron 55 values for the first test:** CCS DC 150000 W, AC 11000 W (a 19.2 kW onboard charger is optional in the US; check the car's option), EngineType 2, name "Audi e-tron".

**Composing with `dio_cluster.so`.** Both libraries would rewrite the same Identify. Cleanest is one hook that does both: build `evroute` on `src/dio_manager_preload.c` (the source of `dio_cluster.so`, though the shipped binary is newer) or contribute an extension point upstream. Chaining two rewriters is the fallback. It works only if each one merges into the 0x0006/0x0007 lists the other produced, and never appends duplicates (Apple rejects duplicates with 0x1D03).

**Phase 1 (dump stock Identify) needs SSH.** `diag.txt` makes the hooks log to `/tmp/dio_cluster.log` (RAM), with `IDENTIFY orig` / `IDENTIFY new raw`, but it also turns off injection, so there's no cockpit map while it's on. Use it briefly, then read the log over SSH. Get Wi-Fi SSH (via netdiag) or the DUB-E100 first.

**Firmware image.** The P2873 image is in OneDrive (`Downloads/MH2p_US_AUG35_P2873`), but `app.img` (2 GB) is online-only and timed out. Set it to "Always keep on this device" to extract libiap2 / `dio_manager.real` offline. `dio_manager.real` is also in the card backup (`Backup/dio_manager.real`), but the iAP2 code lives in its shared libraries.

## Findings 2026-12-06: stock P2873 firmware, read offline

Source: the official `MH2p_US_AUG35_P2873` update, `MMX2P.app…/20/app.img` (the QNX6 image of `/mnt/app`). All 4,096 SHA-1 chunks match `installer.txt`. It was read with our read-only `tools/qnx6.py` (parent repo). The extracted `dio_manager` has sha256 `7d13eca9015d33f7c250bd15c7cbf70543a387359bb4f714bcc6078d68e04c1a` and is **byte-identical to `Backup/dio_manager.real` taken from our car**. Extracted files are in `mh2p_backups/firmware_p2873_extract/` (gitignored; stock Audi files never go in a repo).

- **The iAP2 stack** is `/eso/lib/libesoiap2.so` (exports every hooked `iap2::` symbol: `ModuleIdent::identificationInformation` @0x38fec, `ModuleIdent::process` @0x38cc0, `ControlSession::deployMessage` @0x34084, `Link::sendToSession` @0x27904). The identification is assembled by `dio::CIAP2AccessoryIdentification` in `dio_manager` (the Cinemo-based `CIAP2ServiceCinemo`).
- **Stock Audi declares no VehicleInformation, VehicleStatus or RouteGuidanceDisplay component.** The only identification parameter classes are `CMessageParameterIdentificationInformation(Update)`, the components it logs are BT/USB/WiFi transport only, and there's no `vehicle` message namespace (namespaces: communications, medialibraryaccess, nowplaying, hid, power, oobbtpairing, identification, wifi, location, eap, applaunch). Unlike Hyundai, there's **no built-in switch to turn on**. We add the components at the message level, the way `dio_cluster.so` already adds 0x1E. Incoming 0xA100/0xA102 have no module, so we catch them in the `sendToSession` hook (as `dio_cluster.so` does for 0x52xx), and send 0xA101 through `deployMessage`.
- **`dio_manager` already subscribes to the car's DSI vehicle services** `DSICarVehicleStates` and `DSIGeneralVehicleStates` (dsi_spy proxies). That's a possible native data path, but the Java side is better documented.
- **EV data on the HMI (Java, `lsd.jar`)**, for phase 4:
  - `de.esolutions.fw.comm.dsi.careco` **RangeData**: `SOCValues`, `ResidualEnergy`, `EnergyRanges`, `CurrentRanges` / `CurrentRangesRRWB`, `RangeValue`, `CalculatedRangeData`, **`SpeedRelatedConsumptionValues`**, **`GradeConsumptions`**, `AdditionalConsumersConsumptionValues`, `ConsumptionValue`, `Configuration`; plus `BCmECurrentRange`, `BCmEConsumerListRange*`, `BCmERangeGainTotal`
  - `de.esolutions.fw.comm.dsi.carhybrid.DSICarHybrid` (+ `de.audi.app.car.bl.core.dsi.util.hybrid.BatteryControlConverter`, `…eco.RangeDataConverter`)
  - The car's own speed-band and grade consumption figures could seed the **consumption contract** (`vehicle_consumption_values_wh_per_m` ×10, altitude gain/loss) from Audi's model instead of guesses, and the auxiliary consumers could feed `vehicle_auxiliary_power_w`.
  - Next: `javap` these classes, then find the listener and attribute IDs the cockpit range display subscribes to.

## Phases

0. **Prerequisites.** Get the CarPlay cockpit mod (beta 5) running on our e-tron, with SSH working.
1. **Look only, no changes.** Ship a logging-only preload that dumps our stock Identify message, as the `identificationInformation` hook in `dio_manager_preload.c` already does. Confirm the process (`dio_manager`), the symbol names on P2873, and whether Audi's identification already carries any VehicleInformation or VehicleStatus (some OEMs ship it with only some parameters).
2. **Identification only.** Add VehicleInformation (electric, CCS 150 kW + Type 2/J1772 11 kW) and the VehicleStatus messages. Re-pair. **The go/no-go test:** does Apple Maps → Vehicles offer the e-tron? Does the phone send `0xA100`? If Apple rejects it (0x1D03) or ignores it, we stop here cheaply.
3. **Static status.** Send `0xA101` with fixed values, SOC 80% and a hand-made e-tron profile. Check that route planning shows arrival % and charging stops.
4. **Live data.** Java DSI reader to `/tmp` or PPS, then the C hook. Add the auxiliary-power averaging the reference uses.
5. **Calibration.** Build the e-tron 55 curves from measured charge sessions and trip data (ABRP and public curves to start). Compare Maps' predictions with real drives.

## Risks and unknowns

- **Apple-side gating.** It's unknown whether the iPhone filters by the accessory's MFi certificate or manufacturer. One report on a non-OEM head unit ([DiPlay #1098](https://github.com/shihabal3amri/DiPlay/issues/1098)) saw no EV features. It works on Hyundai's own MFi identity, so a real OEM unit (ours is one) is the best case. Phase 2 answers this.
- **Contract model IDs** are reverse-engineered, not documented by Apple. The reference uses 12582921 and 12582922; Porsche's app uses different ones.
- **Identify edits are fragile.** A malformed Identify means no CarPlay at all until the hook is removed. Keep it behind `ev_routing=1`, with `uninstall.txt` and SSH recovery.
- **Wired vs. wireless** may be separate iAP2 sessions or processes. The route guidance hook says "wireless CarPlay only". Check both.
- **Licensing.** The reference is GPL-3.0. We study it and write our own code under GPL-3.0, which matches CrEaK's own parts. fifthBro's base is CC BY-NC-SA, so the result stays non-commercial.

## Alternative (phone-side, no head-unit change)

[augard/evmaps](https://github.com/augard/evmaps) is an iOS app that gives Apple Maps EV data through SiriKit car intents (`INGetCarPowerLevelStatus`), pulling state of charge from the car maker's cloud API. It signs under a `com.porsche.*` bundle ID, apparently because Maps only accepts approved car-maker apps. That raises Apple developer-terms questions and needs the myAudi cloud API. It's a possible fallback if Phase 2 fails, but it works without CarPlay and doesn't use this mod.
