# CarPlay and Android Auto map in the Audi virtual cockpit (MH2p)

> **This is andy83-projects' fork of [CrEaK/mh2p-cluster](https://github.com/CrEaK/mh2p-cluster).** Everything below the line is CrEaK's README (beta 5). Our additions are merged into `main` (development continues on [`ev-routing`](https://github.com/andy83-projects/mh2p-cluster/tree/ev-routing)), and the work is tracked in this fork's [issues](https://github.com/andy83-projects/mh2p-cluster/issues). This is not a release. For the supported mod, use [CrEaK's releases](https://github.com/CrEaK/mh2p-cluster/releases).

## What this fork adds

**Our car:** 2019 Audi e-tron (US), 12.3" Virtual Cockpit with head-up display, MMI software `MH2p_US_AUG35_P2873`.

**Apple Maps EV routing over CarPlay.** The goal is for Apple Maps to treat the e-tron as an EV: arrival battery % and charging stops, from the car's own battery data. Audi doesn't offer this on MH2p. The design follows [samrum/egmp-carplay-ev-routing](https://github.com/samrum/egmp-carplay-ev-routing). The full plan and the evidence behind it are in [`docs/ev-routing/PLAN.md`](docs/ev-routing/PLAN.md).

- **`src/evroute/` → `evroute.so`**, preloaded into `dio_manager`. It adds the iAP2 components VehicleInformation (electric, CCS 150 kW / AC 11 kW) and VehicleStatus to CarPlay's identification. It answers the iPhone's `0xA100` with `0xA101` VehicleStatusUpdate every 10 s and builds Apple's charging and consumption contracts. The core is host-tested and built with the QNX toolchain (32-bit math only).
- **`EvDataFeed` (HMI Java)** reads the car's range model from DSICarEco / DSICarHybrid (SOC, battery energy, range, the speed-related consumption values, grade rise/fall, charge state and consumers) into `/tmp/evdata`, where `evroute.so` picks it up. The vehicle bus is never touched directly.
- **Live values sent to Apple Maps:** SOC, current and usable energy (smoothed), range and full-charge range; the consumption contract from the car's own 10 speed-related values (Wh per 10 m) and grade rise/fall; **auxiliary power** = the car's four consumers (interior climate, components, comfort, residual network) x 100 W, averaged over a minute and rounded to 25 W.
- **`modkit/Mods/EvRoute`** is a separate ModKit mod that installs `evroute.so` and its config. Its `uninstall.txt` removes exactly those files.
- **Logs rotate instead of stopping:** `evroute-runtime.log` (300 KB) and `evdata.log` (400 KB) roll over to `.1`.

**Head-up display fixes for US units:** a `.` decimal mark for imperial distances ("1.2 mi", not "1,2 mi"), and feet in place of yards.

### Status (2026-12-07, on our e-tron)

| Area | Status |
|---|---|
| CrEaK beta 5 CarPlay map in the cockpit, directions on the HUD | ✅ Working (Apple Maps, wireless) |
| e-tron identified as an EV over iAP2 | ✅ iOS accepts it every session. Apple Maps offers EV and charging-network setup |
| Battery status (`0xA101`) to the iPhone | ✅ Sent every 10 s |
| Live SOC / energy / range and the car's own consumption model | ✅ Verified on the car (`live=15`) |
| Auxiliary power from the car's consumers | ✅ Live (for example 1625 W with heat on, about 600-700 W with it off) |
| HUD decimal mark (`1.2 mi`) and feet | ✅ Verified on drives |
| DC charging curve | ⏳ Placeholder until a logged DC fast charge (#8) |
| Battery preconditioning before fast charging | ⏳ To test on a cold day with Audi's route planner (#21) |
| NACS / Supercharger routing (adapter) | ⏳ Check Apple Maps' charging networks (#20) |
| Countdown bar to the turn for CarPlay routes | ⏳ Planned upstream by CrEaK (#27) |
| Video when parked (AirPlay mirroring) | 💤 Backlog (#22) |

---

Puts the phone's own navigation map into the Audi virtual cockpit, in place of the Audi map: Google Maps, Apple Maps or Waze through CarPlay, and Google Maps through Android Auto. It is the map the phone lays out for a car's instrument cluster, with turn card, distances and arrival time, and not a copy of the MMI screen. Installed from one SD card, removed the same way.

![Apple Maps through CarPlay in the cockpit of an A6 C8, the next turn in Audi's box on the right](docs/img/cockpit-a6c8-carplay.jpg)

*Apple Maps through CarPlay in an Audi A6 C8, the next turn in Audi's box.*

| ![The CarPlay map between the round dials of an S6 C8](docs/img/cockpit-s6-sport.jpg) | ![The CarPlay map in the Performance layout of an S6 C8](docs/img/cockpit-s6-performance.jpg) |
|---|---|
| *Between the round dials (S6 C8, layout Sport).* | *In the layout Performance.* |

> **Status: beta.** For MMI software `MH2p_…_P2711` and `MH2p_…_P2873`. Use at your own risk.
>
> **Download:** [Releases](https://github.com/CrEaK/mh2p-cluster/releases) · **Guide:** [English](docs/carplay-cockpit/GUIDE-EN.md) · [Deutsch](docs/carplay-cockpit/ANLEITUNG.md) · **Questions and reports:** [Issues](https://github.com/CrEaK/mh2p-cluster/issues)

This project is built on [fifthBro/mh2p-cluster](https://github.com/fifthBro/mh2p-cluster), which brought Android Auto and CarPlay navigation to the instrument cluster on Porsche PCM5. See [Thanks](#thanks).

## What you get

- **CarPlay map in the cockpit**, wireless or by cable, in the large-map view and between the large gauges, in the layouts Classic, Dynamic and Performance.
- **Android Auto map in the cockpit** (by cable), Google Maps across the full width.
- **Zoom with the steering-wheel roller** (CarPlay: Google Maps and Apple Maps; Waze ignores it). Each cockpit view remembers its zoom.
- The map **stays in the cockpit** while the MMI shows the radio, the reverse camera or Audi menus (CarPlay).
- The map **follows day and night**.
- A **Smartphone Map** checkbox in the cockpit menu *Navigation* switches back to the Audi map.
- The Audi zoom scale and the traffic and satellite logos are hidden over the phone's map.
- LawPaul's NavCompassIgnore is included, so the cockpit does not switch to the compass when a route starts.

New in beta 6, on software P2711 and P2873:

- **CarPlay calls in the cockpit's phone tab**, on without any setting, in place of Audi's note "Your iPhone is in Apple CarPlay mode". The call shows with name, state and duration; answer, decline, end it and mute the microphone from the steering wheel or the cockpit. Audi's call popup comes up in the cockpit for an incoming CarPlay call, with "mute ringtone". The status bar shows the iPhone's signal and provider.
- Also **the iPhone's recent calls and favourites** in the cockpit's call list and favourites list (the favourites through the options menu of the phone tab). Choosing one calls it through CarPlay.
- **Turn animation**, on without any setting where the turn box or the head-up display arrow is: shortly before a turn Audi's box, and the head-up display, show the junction with an arrow and a bar that empties towards the turn, much like Audi's own guidance. Needs Audi's own navigation on the unit.
- **CarPlay stays beside the parking sensors**, on without any setting: when Audi shows only the sensor picture on the right half of the MMI, CarPlay stays on the left instead of making way. Camera and park assist take the screen as before, and after the camera the MMI goes back to CarPlay instead of Audi's main menu. As an option (`park_auto_camera=1`) the camera opens by itself when the sensors come on while driving slowly.
- **Turn Box on Map**: a second row in the cockpit menu *Navigation*, below *Smartphone Map*. Checked, Audi's box stays over the phone's map and CarPlay leaves out its own turn card and arrival line; unchecked, it is as before. It switches on the running connection and is kept.
- The distance to a turn 20 km or more away is shown in whole kilometres (seen on tester-02's S6).

| ![The turn animation in Audi's box: the exit, the lanes and the bar that empties towards the turn](docs/img/cockpit-a6-turn-animation.jpg) | ![The turn animation on the head-up display: arrow, bar and street](docs/img/hud-turn-animation.jpg) |
|---|---|
| *The turn animation in Audi's box: the exit, the lanes and a bar that empties towards the turn (A6 C8).* | *The same on the head-up display: arrow, bar and street (Q8, Alex1907).* |

New in beta 5, on software P2711 and P2873, and on without any setting:

- **The phone's next turn in Audi's own box** next to the right dial (arrow, distance, street, arrival time), in the cockpit tabs that show no map. While the cockpit shows the phone's map the box makes way, the iPhone draws its own turn card there. With CarPlay and with Android Auto.
- **Arrow and distance on the head-up display.**
- **Audi's picture with the flag** for the last 200 m before the destination.

Each of them can be turned off in `settings.txt`, see [Options](#options).

| ![The phone's next turn in Audi's box next to the right dial](docs/img/cockpit-s6-turn-box.jpg) | ![Arrow, distance and street on the head-up display](docs/img/hud-s6-arrow.jpg) |
|---|---|
| *Audi's box with the phone's data: arrival time and distance to go, below them the next turn.* | *Arrow, distance and street on the head-up display.* |

Also new in beta 5:

- **One settings file** on the card, `settings.txt`, in place of single switch files. Every value is explained in the file.
- The cockpit video uses a port Audi's firewall already passes. That closes a gap in which the map sometimes did not come after connecting.
- Switches for what the iPhone draws on the cockpit map (its turn card, its arrival line), and a fixed cockpit size for cars where the picture ends too early (Q3 with the Virtual Cockpit Plus).

## Tested vehicles

What people have reported so far. A tick means the map shows in the cockpit and was driven with.

| Car | MMI software | CarPlay map | Android Auto map | Reported by |
|---|---|---|---|---|
| A6 C8 | `MH2p_ER_AUG35_P2711` | ✓ wireless and by cable | ✓ | development car |
| A6 C8 2019 (US), head-up display | `MH2p_US_AUG35_P2711` | ✓ wireless | not reported | pbalazaar |
| A6 C8 | P2711 | not reported | ✓ | ImSundee |
| A6 C8 2020 | `MH2p_AS_AUG35_P2873` | ✓ wireless and by cable, all three layouts | not reported | brian06100227 |
| A6 C8 | `MH2p_ER_AUG35_P2873` | not reported | ✓, the picture smears at times ([#4](https://github.com/CrEaK/mh2p-cluster/issues/4)) | Lucain872 |
| A6 C8 2018, small display between analogue dials (no full virtual cockpit) | `MH2p_ER_AUG33_P2711` | not tested (Android phone only) | ✓ with the picture moved in `config_overrides.txt` (`gal_h264.panX=0.35`, `gal_h264.panY=0.32`); tested with a build from October, not with beta 5 | DANNYB |
| S6 C8, head-up display | `MH2p_ER_AUG35_P2873` | ✓ wireless, with the turn box and the head-up display arrow; beta 6: turn animation on the head-up display, CarPlay calls, call list and favourites in the cockpit | not reported | tester-02 |
| e-tron 55, 2020 (UK, right-hand drive) | `MH2p_ER_AUG35_P2711` | ✓ wireless | ✓ | ap-hyperbole |
| e-tron 2019 | `MH2p_AS_AUG35_P2711` | ✓ | not reported | holyglory0215 |
| e-tron 2019 (US), head-up display | `MH2p_US_AUG35_P2873` | ✓ wireless (Apple Maps), with directions on the head-up display | not reported | andy83-projects (this fork) |
| e-tron 2020 | not stated | ✓ wireless, cards sit a little towards the middle ([#8](https://github.com/CrEaK/mh2p-cluster/issues/8)) | not reported | CrociStrike030 |
| Q8 2019 | not stated | ✓ | not reported | Eazyeric911 |
| Q8 2019, head-up display | P2711 | ✓ wireless; beta 6: turn animation on the head-up display, CarPlay calls in the cockpit | not reported | Alex1907 |
| Q3 with Virtual Cockpit Plus | P2711 | ✓ with a test package that sets the cockpit size ([#6](https://github.com/CrEaK/mh2p-cluster/issues/6)) | not reported | RayaneAm |
| Q7 | P2711 | not reported | ✓ | Bhushan Ahire |

Known not to work: a unit where another patch replaced the MMI's start program, so the SD ModKit cannot set up its part that runs at every boot ([#9](https://github.com/CrEaK/mh2p-cluster/issues/9)).

The turn box, the head-up display arrow and the flag have run on fewer cars: the turn box and the flag on the development A6 (P2711), the head-up display arrow on Alex1907's Q8 (P2711), and box, arrow and flag together on tester-02's S6 (P2873).

The beta 6 parts have run on fewer cars still: CarPlay calls in the cockpit on the development A6 (P2711), Alex1907's Q8 (P2711) and tester-02's S6 (P2873), CarPlay beside the parking sensors on the development A6 only, the turn animation on that A6 and on the head-up displays of tester-02's S6 (P2873) and Alex1907's Q8 (P2711). Reports from other cars are very welcome.

**Your car is not in the list?** If it works, or does not, please open an [issue](https://github.com/CrEaK/mh2p-cluster/issues) with car, model year, MMI software version and phone, and it goes into this table. On other software versions than P2711 and P2873 CarPlay keeps working, but the cockpit keeps the Audi map: each version has to be checked against its own files first. If you want to help with yours, contact me through an issue.

## Install

Short version; the [guide](docs/carplay-cockpit/GUIDE-EN.md) has every step ([Deutsch](docs/carplay-cockpit/ANLEITUNG.md)).

1. Check the MMI software version under *Settings → System information → Version*. It must say `MH2p_…_P2711` or `MH2p_…_P2873`.
2. Download the zip of the latest [release](https://github.com/CrEaK/mh2p-cluster/releases) and unzip its **contents** onto an empty FAT32 SD card.
3. Ignition on, insert the card. The MMI restarts and installs. When it says it will restart normally and the screen goes black, pull the card out.
4. Connect the phone and start a route.
5. **Keep the card.** It holds the backups that are needed to uninstall.

Everything works without any setting: the map, and on P2711 and P2873 the turn box, the head-up display arrow, the flag, the turn animation, CarPlay calls in the cockpit and CarPlay beside the parking sensors. To turn a part off or change it, see Options.

To update, unzip the new version over the same card and insert it again.

## Options

Nothing has to be set. To change something, one file does it: copy `Mods/ClusterIntegration/settings.example.txt` on the card to `settings.txt`, remove the `#` in front of a line, set the value, and insert the card again. The file explains every value. The ones most people need:

| Line in `settings.txt` | What it does |
|---|---|
| `carplay_map=1` | The CarPlay map in the cockpit. On without the file; `0` turns it off. |
| `turn_box=0` | Turns off the phone's next turn in Audi's box next to the right dial (on by default on P2711 and P2873). |
| `turn_box_on_map=1` | Shows the box in every cockpit tab. By default it makes way while the cockpit shows the phone's map and stays in the other tabs. The menu row *Turn Box on Map* switches the same while driving and wins once it was used. |
| `hud_navigation=0` | Turns off arrow and distance on the head-up display (on by default on P2711 and P2873). |
| `destination_flag=0` | Turns off Audi's picture with the flag near the destination. |
| `carplay_phone=0` | Turns off CarPlay calls in the cockpit; the phone tab is Audi's again (on by default on P2711 and P2873). |
| `turn_animation=0` | Turns off the turn animation (on by default with the box or the head-up display arrow). A number from 20 to 5000 sets from how many metres before the turn it starts (300 by default). |
| `carplay_park_sensors=0` | Audi's parking rule again: CarPlay makes way for the sensor picture, Audi's main menu after the camera (on by default on P2711 and P2873). |
| `park_auto_camera=1` | The camera opens by itself when the parking sensors come on while driving slowly. |
| `map_turn_card=0`, `map_arrival_line=0` | Leave the cockpit map free of the iPhone's own turn card and arrival line, useful with the box. |
| `map_area_large=…`, `map_area_small=…` | Fit the picture when your cockpit hides part of the iPhone's cards. |

An update does not overwrite your `settings.txt`. The single files of earlier versions (`enable_carplay_altscreen.txt`, `altscreen_conf.txt`) keep working. Every setting and file: [docs/options.md](docs/options.md).

The turn box, the head-up display arrow and the flag put a small hook into Audi's navigation program. If the Audi navigation does not behave as before, set `turn_box=0`, `hud_navigation=0` and `destination_flag=0` and insert the card again: that takes the hook out, and the map stays.

## Remove

- **Only the CarPlay map:** `carplay_map=0` in `settings.txt`, insert the card again.
- **Only the turn box, the head-up display or the flag:** set `turn_box=0`, `hud_navigation=0` or `destination_flag=0` in `settings.txt`, insert the card again.
- **Only the CarPlay calls in the cockpit:** `carplay_phone=0` in `settings.txt`, insert the card again. Audi's phone classes then run unchanged.
- **Everything:** create an empty file `uninstall.txt` in `Mods/ClusterIntegration` and insert the card again. NavCompassIgnore stays; an `uninstall.txt` in `Mods/NavCompassIgnore` removes it too.

## Reporting a problem

Open an [issue](https://github.com/CrEaK/mh2p-cluster/issues) with:

- car, model year and MMI software version
- phone and iOS or Android version, CarPlay wireless or by cable
- what happens, ideally with a photo
- the folder `Logs` from the card. The car copies its logs to the card whenever the card is inserted, so after a problem while driving insert it once more. Look through the files first: `ClusterIntegration.log` contains data about your MMI.

For a problem with calls in the cockpit, put `carplay_phone_log=1` into `settings.txt`, insert the card, make the call again, and insert the card once more. `carplay-phone.log` then has what happened, with counts and lengths only, no names or numbers.

## Known limits

- Only P2711 and P2873 so far.
- The iPhone never reports its zoom back, the mod counts roller steps. If the zoom of a view is off, zoom once by hand and it is remembered again.
- Android Auto gets its layout once per connection, so one layout serves both cockpit views, and its cockpit map goes off while the MMI shows something else.
- Android Auto: the picture can smear on some cars ([#4](https://github.com/CrEaK/mh2p-cluster/issues/4)).
- If the CarPlay map does not come after connecting, reconnect, and please report it.
- Android Auto has had less testing than CarPlay. Once, on leaving Android Auto, the MMI stayed black until the cable was pulled; it did not happen again. Please report it if you see it.
- Android Auto gives no arrival time, so the turn box shows arrow and distance only.
- With CarPlay the turn box, the head-up display arrow and the turn animation need wireless CarPlay. By cable the cockpit map and the calls work, but CarPlay hands the mod no turns.
- The turn animation needs Audi's own navigation on the unit. On P2873 it has run on one car with a head-up display so far.
- CarPlay calls in the cockpit: by cable the recent calls and the favourites come only while Bluetooth is on on the iPhone (calls, signal and the phone symbol work without it); mute by cable has not been tried yet. No contact pictures, no holding or swapping calls (CarPlay offers neither in the cockpit), and a second incoming call during a call is not shown in the cockpit. iOS hands a car at most 12 recent calls and leaves out calls of other apps (WhatsApp, for one). FaceTime favourites and favourites with only a mail address are not listed.
- The turn box, the head-up display arrow and the flag need the hook in the navigation program and so work on P2711 and P2873 only. On the head-up display of other versions only the street name appears.

## How it works, and more

- [docs/how-it-works.md](docs/how-it-works.md): the parts and how they fit together
- [docs/options.md](docs/options.md): every file on the card and every setting
- [docs/audi-notes.md](docs/audi-notes.md): the detailed technical record of the Audi work, car by car and date by date
- [docs/development.md](docs/development.md): building and testing
- [docs/porsche.md](docs/porsche.md): the original project's README for Porsche PCM5

## Thanks

**fifthBro** made this possible. [fifthBro/mh2p-cluster](https://github.com/fifthBro/mh2p-cluster) is the original project: the bridge from Android Auto and CarPlay navigation to the instrument cluster on Porsche PCM5, with its Java integration, the Android Auto hook, the CarPlay turn hook, the cluster video daemon and the installer. This fork runs on that code and those programs every day; the Audi work only adds to it. fifthBro's [mh2p-ssh-access](https://github.com/fifthBro/mh2p-ssh-access) is what made developing in the car practical. Thank you.

Also:

- **jonny190** for the Audi e-tron port this fork started from: the installer for the Audi unit's trimmed tool set, the stand-in class, the splash and cluster entry tools and the test harness. https://github.com/jonny190/mh2p-cluster
- **Bhushan Ahire (bhushangahire)** for the Audi Q7 profile: `KombiMapGuard`, the decoder ring-start and single-daemon fixes, and the cluster entry that reaches the phone. https://github.com/bhushangahire/mh2p-cluster
- **LawPaul** for the MH2p SD ModKit, which installs all of this, and for NavCompassIgnore; both are included unchanged. https://lawpaul.github.io/MH2p_SD_ModKit_Site/
- **luka-dev** for mib2q-carplay-rgi: its protocol knowledge for CarPlay's map and calls, the QNX toolchain image, and its turn renderer `maneuver_render`, which draws the turn animation here (GPL-3.0-or-later, adapted for the MH2p in `src/maneuver_render/`, see its `NOTICE.txt`). https://github.com/luka-dev/mib2q-carplay-rgi/
- **OneB1t** (Android Auto and VNC to MIB2 rendering, https://github.com/OneB1t/VcMOSTRenderMqb), **adi961** (turn-by-turn to the virtual cockpit, https://github.com/adi961/mib2-android-auto-vc) and **litdreams10** (platform knowledge, Android Auto testing), credited by the original project.
- **domihirtl** for one zoom per cockpit view.
- **Yasar** for the dumps from a P2873 unit. Without them that software version would not be supported.
- **Alex1907** for testing the head-up display over many rounds, with photos and logs each time.
- **Treuce** and **tearfalls1987** for testing and field notes on P2873.
- Everyone who tested, sent logs, photos and dumps: brian06100227, pbalazaar, ap-hyperbole, Eazyeric911, Lucain872, RayaneAm, tester-02, ImSundee, holyglory0215, CrociStrike030 and others.

The Audi A6 C8 work in this fork (CarPlay map video, the hand-back to the Audi map, steering-wheel zoom, cockpit layouts, the turn box and the head-up display arrow, the turn animation, CarPlay calls in the cockpit, CarPlay beside the parking sensors) is by [CrEaK](https://github.com/CrEaK).

## Licence

Free and not for sale. The project is under [CC BY-NC-SA 4.0](LICENSE.md), like the original. Parts written for this fork are GPL-3.0-or-later where their file headers say so: `src/altscreen/`, `src/navhook/`, `src/carplay_phone/`, and Java classes under `lsd/` such as `nav/HudTurnFeed.java`, `nav/TurnAnimation.java`, the `nav/CarPlay…` phone classes and the Audi classes they change. `src/maneuver_render/` is luka-dev's renderer under GPL-3.0-or-later with our MH2p parts, see its `NOTICE.txt` and `COPYING`; its distance font is Barlow under the SIL Open Font License 1.1 (`mh2p/font/OFL.txt`, in the package `FONT-OFL.txt`).

*Not affiliated with Porsche, Volkswagen, Audi, Apple or Google.*
