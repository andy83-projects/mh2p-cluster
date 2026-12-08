#!/bin/ksh
# EvRoute (trial): Apple Maps EV routing over iAP2. GPL-3.0-or-later.
# See src/evroute/README.md and docs/ev-routing/PLAN.md.
#
# OFF unless switched on: only with  ev_routing=1  in Mods/ClusterIntegration/settings.txt.
# Switched on, this copies evroute.so, evroute.conf and the two contracts into the cluster folder;
# the dio_manager wrapper then preloads evroute.so (last, after the other hooks) and EvDataFeed
# starts, both only while evroute.conf is there. Switched off (or the key missing), any copy from
# an earlier run is removed, so CarPlay runs exactly as without it.
# Needs ClusterIntegration with the evroute lines in its dio_manager wrapper.
DST=/mnt/app/eso/bin/apps/cluster
FILES="evroute.so evroute.conf evroute_charging.json evroute_consumption.json"
SETTINGS="$MOD_PATH/../../ClusterIntegration/settings.txt"

[[ ! -e "/mnt/app" ]] && mount -t qnx6 /dev/mnanda0t177.1 /mnt/app
mount -uw /mnt/app

# ev_routing=1 in settings.txt (last occurrence wins, CR and blanks tolerated)
ON=$(awk -F= '{ gsub(/[ \t\r]/, "") } $1 == "ev_routing" { v = $2 } END { print v }' "$SETTINGS" 2>/dev/null)

if [[ "$ON" != "1" ]]; then
    removed=0
    for f in $FILES; do
        if [[ -f "$DST/$f" ]]; then rm -f "$DST/$f" && echo "removed: $DST/$f" && removed=1; fi
    done
    echo "ev routing: OFF (put ev_routing=1 into Mods/ClusterIntegration/settings.txt to switch it on)"
    [[ $removed == 1 ]] && echo "active after the next MMI start"
    exit 0
fi

if [[ ! -d "$DST" ]]; then
    echo "error: $DST missing (ClusterIntegration not installed), nothing done"
    exit 1
fi
if ! grep -q evroute /mnt/app/eso/bin/apps/dio_manager 2>/dev/null; then
    echo "warning: the installed dio_manager wrapper does not preload evroute yet; files are copied but stay inactive"
fi
for f in $FILES; do
    if [[ ! -f "$MOD_PATH/$f" ]]; then echo "error: $MOD_PATH/$f missing (evroute.so is built by src/evroute/build.sh)"; exit 1; fi
done
for f in $FILES; do
    cp -f "$MOD_PATH/$f" "$DST/$f" && chmod 644 "$DST/$f" && echo "install: $DST/$f ($(ls -l "$DST/$f" | awk '{print $5}') bytes)"
done
chmod 755 "$DST/evroute.so"
echo "ev routing: ON. evroute config:"
cat "$DST/evroute.conf"
echo "active after the next MMI start; result in Logs/evroute-runtime.log on the next card insert"
