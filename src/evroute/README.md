# evroute: Apple Maps EV routing over iAP2 (Audi MH2p)

Our fork's addition. Plan, evidence and phases: [docs/ev-routing/PLAN.md](../../docs/ev-routing/PLAN.md). Tracked in issues #5, #10 and #11.

| File | What it is |
|---|---|
| `evroute_core.c/.h` | Pure message building: rewrites the outgoing Identify (0x1D01) by merging 0xA101 into 0x0006 and 0xA100/0xA102 into 0x0007, then appends VehicleInformation (0x14) and VehicleStatus (0x15) with component IDs no other component uses. Also builds 0xA101 VehicleStatusUpdate. No I/O. |
| `test_evroute_core.c`, `test.sh` | Host unit tests under ASan/UBSan. Covers keeping route guidance, no duplicate lists, idempotence, ID collisions, malformed input and bounds. |
| `evroute.c` | The hook in `dio_manager`. Hooks `deployMessage` (Identify rewrite, 0xA101 sends) and `sendToSession` (watches for 0xA100/0xA102, 0x1D02/0x1D03). Fail-open. Logs to `/mnt/ota/modkit/Logs/evroute-runtime.log`. |
| `build.sh` | Runs the tests, then cross-compiles with the QNX 6.5 armv7 Docker image (same as `src/altscreen/build.sh`). |
| `evroute.conf.example` | Config: `identify=1 status=0` for the phase 2a go/no-go test. |
| `evroute_charging.json`, `evroute_consumption.json` | **Placeholder** e-tron 55 contracts (model IDs 12582922/12582921). The charging curve is a rough public-knowledge shape, and consumption is the E-GMP reference values scaled by about 1.25. Unvalidated; phase 5 calibrates them. |

The `dio_manager` wrapper preloads `evroute.so` last, after `altscreen.so` and `dio_cluster.so`, and only when `evroute.so` and `evroute.conf` are both installed. For testing, `modkit/Mods/EvRoute` is a separate ModKit mod that copies `evroute.so`, `evroute.conf` and the contracts into `/mnt/app/eso/bin/apps/cluster/` (`uninstall.txt` in `Mods/EvRoute/` removes exactly those files). Put it on the card together with our fork's `ClusterIntegration`: its installer refreshes the wrapper safely when `dio_manager.real` already exists. Full installer support (`ev_routing=1`) is issue #9.

**Reading the result after a drive.** Re-insert the card. `Logs/evroute-runtime.log` shows:
- `IDENTIFY: N -> M bytes`: the rewrite happened.
- `IdentificationAccepted` / `IdentificationRejected`: what iOS answered. On a rejection the rejected parameters are logged.
- `0xA100 StartVehicleStatusUpdates`: **go**. iOS took the e-tron as an EV.
