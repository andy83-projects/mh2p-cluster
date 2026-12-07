#!/bin/ksh
# EvRoute (our fork): installs evroute.so + its config for Apple Maps EV routing over iAP2.
# GPL-3.0-or-later. See src/evroute/README.md and docs/ev-routing/PLAN.md.
# Needs ClusterIntegration (beta 5 or our fork) with our dio_manager wrapper, which preloads
# evroute.so only when both evroute.so and evroute.conf are present.
# Removal: put uninstall.txt in Mods/EvRoute/ and insert the card again.
DST=/mnt/app/eso/bin/apps/cluster
FILES="evroute.so evroute.conf evroute_charging.json evroute_consumption.json"

[[ ! -e "/mnt/app" ]] && mount -t qnx6 /dev/mnanda0t177.1 /mnt/app
mount -uw /mnt/app

if [[ ! -d "$DST" ]]; then
    echo "error: $DST missing (ClusterIntegration not installed), nothing done"
    exit 1
fi
if ! grep -q evroute /mnt/app/eso/bin/apps/dio_manager 2>/dev/null; then
    echo "warning: the installed dio_manager wrapper does not know evroute yet (use our fork's ClusterIntegration on the same card); files are copied but stay inactive"
fi
for f in $FILES; do
    if [[ ! -f "$MOD_PATH/$f" ]]; then echo "error: $MOD_PATH/$f missing"; exit 1; fi
done
for f in $FILES; do
    cp -f "$MOD_PATH/$f" "$DST/$f" && chmod 644 "$DST/$f" && echo "install: $DST/$f ($(ls -l "$DST/$f" | awk '{print $5}') bytes)"
done
chmod 755 "$DST/evroute.so"
echo "evroute config:"
cat "$DST/evroute.conf"
echo "active after the next MMI start; result in Logs/evroute-runtime.log on the next card insert"
