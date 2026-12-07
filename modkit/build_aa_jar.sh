#!/usr/bin/env bash
#
# build_aa_jar.sh — rebuild the Audi (Android-Auto-only) JAR with the classes
# this fork changes, compiled for the MH2p HMI JVM (Java 1.4 class files).
#
# The release JAR's classes are newer than the sources under lsd/ except for
# AndroidAuto2Subsystem, which was verified byte-for-byte equivalent to the
# shipped class (modulo compiler idioms) on 2026-10-17; only that class and
# the classes added by this fork are compiled here. Everything else is taken
# from the release-derived aa_only JAR unchanged.
#
# Needs: a JDK (javap, java) and the Eclipse compiler jar (ECJ 3.20, the last
# line that still targets 1.4 and runs on Java 17), downloaded once:
#   curl -L -o ~/.cache/ecj-3.20.0.jar \
#     https://repo1.maven.org/maven2/org/eclipse/jdt/ecj/3.20.0/ecj-3.20.0.jar
# and the unit's stock classes extracted to a folder (default ~/etron-stock/lsd),
# which stay outside the repository.
#
# Usage: modkit/build_aa_jar.sh [stock-classes-dir] [ecj.jar]
#        (AA_JAR=<path> selects the jar to rebuild in place; default: the
#        tracked jar under modkit/Mods/ClusterIntegration/Update/aa_only)
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
STOCK="${1:-$HOME/etron-stock/lsd}"
ECJ="${2:-$HOME/.cache/ecj-3.20.0.jar}"
AA_DIR="$HERE/Mods/ClusterIntegration/Update/aa_only"
STUB="$HERE/Mods/ClusterIntegration/Update/audi/ClusterIntegration_StorageMountHandler_stub.jar"
PKG=de/audi/app/terminalmode/smartphone/androidauto2
SOURCES=(
    "$REPO/lsd/$PKG/AndroidAuto2Subsystem.java"
    "$REPO/lsd/$PKG/nav/KombiMapGuard.java"
    "$REPO/lsd/$PKG/nav/CarPlayScreenBridge.java"
    "$REPO/lsd/$PKG/nav/CarPlayMapSetting.java"
    "$REPO/lsd/$PKG/nav/TurnBoxSetting.java"
    "$REPO/lsd/$PKG/nav/CarPlayMapSwitch.java"
    "$REPO/lsd/$PKG/nav/HudTurnFeed.java"
    "$REPO/lsd/$PKG/nav/TurnAnimation.java"
    "$REPO/lsd/$PKG/nav/FarDistanceAA.java"
    "$REPO/lsd/de/audi/app/terminalmode/smartphone/carplay/FarDistanceCarPlay.java"
    "$REPO/lsd/$PKG/nav/ParkWatch.java"
    "$REPO/lsd/$PKG/nav/ParkScreenPolicy.java"
    "$REPO/lsd/$PKG/nav/ParkAutoCameraPolicy.java"
    "$REPO/lsd/de/audi/app/terminalmode/interapp/HighPriorityResourceTracker\$6.java"
    "$REPO/lsd/$PKG/nav/CarPlayPhoneProbe.java"
    "$REPO/lsd/$PKG/nav/CarPlayPhoneGate.java"
    "$REPO/lsd/$PKG/nav/BapStatusDump.java"
    "$REPO/lsd/$PKG/nav/CarPlayHold.java"
    "$REPO/lsd/$PKG/nav/CarPlayCockpitView.java"
    "$REPO/lsd/$PKG/nav/CarPlayCallScreen.java"
    "$REPO/lsd/$PKG/nav/CarPlayCallFeeder.java"
    "$REPO/lsd/$PKG/nav/CarPlayCallEnder.java"
    "$REPO/lsd/$PKG/nav/CarPlayRecents.java"
    "$REPO/lsd/$PKG/nav/CarPlayCallList.java"
    "$REPO/lsd/$PKG/nav/CarPlayMute.java"
    "$REPO/lsd/$PKG/nav/CarPlayKombiCall.java"
    "$REPO/lsd/$PKG/nav/CarPlayKombiData.java"
    "$REPO/lsd/$PKG/nav/CarPlayCallAccepter.java"
    "$REPO/lsd/$PKG/nav/CarPlayLatestOp.java"
    "$REPO/lsd/$PKG/nav/CarPlayNetwork.java"
    "$REPO/lsd/$PKG/nav/CarPlayTelephonyWatch.java"
    "$REPO/lsd/$PKG/nav/CarPlayFavorites.java"
    "$REPO/lsd/de/audi/app/combi/bap/app/phone/facade/Phone1.java"
    "$REPO/lsd/de/audi/app/combi/bap/app/phone/facade/Phone2.java"
    "$REPO/lsd/de/audi/app/combi/bap/app/phone/facade/Phone3.java"
    "$REPO/lsd/de/audi/app/combi/bap/app/phone/facade/PhoneGlobal.java"
    "$REPO/lsd/de/audi/tghu/combitelephone/sm/Activator.java"
    "$REPO/lsd/de/audi/tghu/combitelephone/sm/CarPlayCombiContextSMM.java"
    "$REPO/lsd/de/audi/app/phone/revo/mfl/MflTelephoneKeyHandler.java"
    "$REPO/lsd/de/audi/app/phone/revo/callhandling/HangupSingleCallButtonListener.java"
    "$REPO/lsd/de/audi/app/phone/revo/callhandling/MicMuteStateChoiceListener.java"
    "$REPO/lsd/de/audi/app/phone/revo/callstack/TelRevoCallStackManager.java"
    "$REPO/lsd/de/audi/app/phone/revo/callstack/TelRevoCallStackModelHandler.java"
    "$REPO/lsd/de/audi/app/phone/revo/callstack/TelRevoCallHistoryModelHandler.java"
    "$REPO/lsd/de/audi/app/phone/manager/callhandling/DialHandler.java"
    "$REPO/lsd/de/audi/app/phone/common/bap/instance/BapCommandAcceptCall.java"
    "$REPO/lsd/de/audi/app/phone/common/bap/instance/BapCommandHangupCall.java"
    "$REPO/lsd/de/audi/app/phone/common/bap/global/BapCommandRingtoneMute.java"
    "$REPO/lsd/de/audi/app/phone/revo/favorite/presentation/FavoriteListHandler.java"
    "$REPO/lsd/de/audi/app/phone/revo/favorite/presentation/FavoritesAvailableChoiceHandler.java"
    "$REPO/lsd/$PKG/nav/EvDataFeed.java"
    "$REPO/lsd/de/audi/tghu/combinavi/hmi/Activator.java"
    "$REPO/lsd/de/audi/tghu/combinavi/hmi/CarPlayMapMenu.java"
    "$REPO/lsd/de/eso/hmiservice/display/DisplayManagerMIB2High.java"
    "$REPO/lsd/de/eso/hmiservice/display/ZoomScaleHider.java"
    "$REPO/lsd/de/audi/tghu/navi/app/map/osgi/wrapper/IMapClusterServiceWrapper.java"
    "$REPO/lsd/de/audi/tghu/navi/app/osgi/wrapper/CombiBAPServiceNaviListenerWrapper.java"
)

[[ -d "$STOCK/de/audi/tghu" ]] || { echo "error: stock classes not found under $STOCK" >&2; exit 1; }
[[ -f "$ECJ" ]] || { echo "error: ECJ jar not found: $ECJ" >&2; exit 1; }
command -v javap >/dev/null || { echo "error: javap not found (a JDK is required)" >&2; exit 1; }
AA_JAR="${AA_JAR:-$AA_DIR/ClusterIntegration_Navigation.jar}"
[[ -n "$AA_JAR" && -f "$AA_JAR" ]] || { echo "error: no aa_only jar in $AA_DIR" >&2; exit 1; }

WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/release" "$WORK/out"
( cd "$WORK/release" && unzip -q "$AA_JAR" )

# Compile against: the unit's stock classes, the release classes, the stub.
java -jar "$ECJ" -1.4 -source 1.4 -target 1.4 -g:lines,source -nowarn \
    -cp "$STOCK:$WORK/release:$STUB" -d "$WORK/out" "${SOURCES[@]}"

# Every produced class must be a 1.4 class file without post-1.4 constructs.
while IFS= read -r cls; do
    v="$(javap -v "$cls" | grep -m1 'major version' | awk '{print $3}')"
    [[ "$v" == 48 ]] || { echo "error: $cls has class-file version $v, expected 48" >&2; exit 1; }
    if javap -c -p "$cls" | grep -qE 'StringBuilder|invokedynamic'; then
        echo "error: $cls uses post-1.4 constructs" >&2; exit 1
    fi
done < <(find "$WORK/out" -name '*.class')
# Every java.*/javax.* reference must exist in the unit's own class library (IBM J9
# Foundation 1.1, under $STOCK/java): String.split, for one, is missing there.
python3 -I "$HERE/check_device_jcl.py" "$STOCK" "$WORK/out"
# Whatever the unit's other classes call in a class shadowed here must exist in our build.
python3 -I "$HERE/check_shadow_links.py" "$STOCK" "$WORK/out"

# The parking rule ships in a jar of its own, which the installer adds only
# with carplay_park_sensors=1 (Audi P2711/P2873): without it Audi's
# HighPriorityResourceTracker$6 stays untouched. ParkWatch (log) stays in
# the main jar; the automatic camera (ParkAutoCameraPolicy) goes with the
# rule, so the small jar can be swapped on its own.
PARK_JAR="$HERE/Mods/ClusterIntegration/Update/audi/ClusterIntegration_ParkSensors.jar"
mkdir -p "$WORK/park"
( cd "$WORK/out" && find de/audi/app/terminalmode/interapp "$PKG/nav" \
      \( -path 'de/audi/app/terminalmode/interapp/*' -o -name 'ParkScreenPolicy*.class' -o -name 'ParkAutoCameraPolicy*.class' \) -name '*.class' -print ) |
while IFS= read -r cls; do
    mkdir -p "$WORK/park/$(dirname "$cls")"
    mv "$WORK/out/$cls" "$WORK/park/$cls"
done
python3 - "$WORK/park" "$PARK_JAR" <<'PY'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
names = sorted(os.path.relpath(os.path.join(r, f), src).replace(os.sep, "/")
               for r, _, fs in os.walk(src) for f in fs)
if not names:
    sys.exit("error: no parking classes compiled")
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
    for n in names:
        zi = zipfile.ZipInfo(n, (1980, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, open(os.path.join(src, n), "rb").read())
print(f"  parking jar: {len(names)} classes -> {os.path.basename(dst)}")
PY

# CarPlay calls in the cockpit ship in a jar of their own as well, which the
# installer adds only with carplay_phone=1 (Audi P2711/P2873, on there by
# default): Audi's phone classes shadowed here (BAP phone facades, call list,
# phone key, dialling, the cockpit's phone tab) were checked against those two
# only. Without the jar Audi's phone runs unchanged and AndroidAuto2Subsystem
# starts nothing of it (NoClassDefFoundError, caught).
PHONE_JAR="$HERE/Mods/ClusterIntegration/Update/audi/ClusterIntegration_Phone.jar"
PHONE_NAV='CarPlayPhoneProbe|CarPlayPhoneGate|BapStatusDump|CarPlayHold|CarPlayCockpitView|CarPlayCallScreen|CarPlayCallFeeder|CarPlayCallEnder|CarPlayRecents|CarPlayCallList|CarPlayMute|CarPlayKombiCall|CarPlayKombiData|CarPlayCallAccepter|CarPlayLatestOp|CarPlayNetwork|CarPlayTelephonyWatch|CarPlayFavorites'
mkdir -p "$WORK/phone"
( cd "$WORK/out" && find de -name '*.class' -print ) |
while IFS= read -r cls; do
    case "$cls" in
        de/audi/app/phone/*|de/audi/app/combi/bap/app/phone/*|de/audi/tghu/combitelephone/*) ;;
        "$PKG"/nav/*)
            base="${cls##*/}"; base="${base%.class}"; base="${base%%\$*}"
            [[ "$base" =~ ^($PHONE_NAV)$ ]] || continue ;;
        *) continue ;;
    esac
    mkdir -p "$WORK/phone/$(dirname "$cls")"
    mv "$WORK/out/$cls" "$WORK/phone/$cls"
done
python3 - "$WORK/phone" "$PHONE_JAR" <<'PY'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
names = sorted(os.path.relpath(os.path.join(r, f), src).replace(os.sep, "/")
               for r, _, fs in os.walk(src) for f in fs)
if not names:
    sys.exit("error: no phone classes compiled")
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
    for n in names:
        zi = zipfile.ZipInfo(n, (1980, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, open(os.path.join(src, n), "rb").read())
print(f"  phone jar: {len(names)} classes -> {os.path.basename(dst)}")
PY

# Replace/add the compiled classes in a copy of the release-derived jar. The
# jar is rebuilt in place, so classes that now live in the parking or the
# phone jar are taken out of it (an older build may still hold them).
python3 - "$AA_JAR" "$WORK/out" "$WORK/new.jar" "$WORK/park" "$WORK/phone" <<'PY'
import os, sys, zipfile
src, out, dst = sys.argv[1], sys.argv[2], sys.argv[3]
def tree(d):
    return {os.path.relpath(os.path.join(r, f), d).replace(os.sep, "/"): os.path.join(r, f)
            for r, _, fs in os.walk(d) for f in fs}
new = dict((n, open(p, "rb").read()) for n, p in tree(out).items())
elsewhere = set(tree(sys.argv[4])) | set(tree(sys.argv[5]))
replaced = added = dropped = 0
with zipfile.ZipFile(src) as zin, zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as zout:
    for info in zin.infolist():
        if info.filename in elsewhere:
            dropped += 1
        elif info.filename in new:
            zout.writestr(info.filename, new.pop(info.filename)); replaced += 1
        else:
            zout.writestr(info, zin.read(info.filename))
    for name in sorted(new):
        zi = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED
        zout.writestr(zi, new[name]); added += 1
print(f"  classes replaced: {replaced}, added: {added}, moved to the parking/phone jar: {dropped}")
PY
cp "$WORK/new.jar" "$AA_JAR"
echo "built: $AA_JAR"
