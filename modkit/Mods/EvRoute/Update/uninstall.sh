#!/bin/ksh
# EvRoute removal: deletes only the files install.sh added. Without them the dio_manager
# wrapper does not preload evroute.so, so CarPlay runs exactly as before.
DST=/mnt/app/eso/bin/apps/cluster
[[ ! -e "/mnt/app" ]] && mount -t qnx6 /dev/mnanda0t177.1 /mnt/app
mount -uw /mnt/app
for f in evroute.so evroute.conf evroute_charging.json evroute_consumption.json; do
    if [[ -f "$DST/$f" ]]; then rm -f "$DST/$f" && echo "removed: $DST/$f"; fi
done
echo "EvRoute removed; active after the next MMI start"
