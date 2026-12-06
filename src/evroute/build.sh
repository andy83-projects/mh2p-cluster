#!/bin/sh
# Builds evroute.so (GPL-3.0-or-later) for the MH2p and copies it into the ModKit overlay.
# Same toolchain image as src/altscreen/build.sh (luka-dev/qnx65-armv7-toolchain, tagged
# qnx65-armv7-toolchain:4.9). Runs the host unit tests first.
set -e
cd "$(dirname "$0")"
./test.sh
docker run --rm --platform linux/amd64 -v "$PWD":/src -w /src qnx65-armv7-toolchain:4.9 sh -c '
  arm-unknown-nto-qnx6.5.0eabi-gcc -std=gnu99 -O2 -Wall -Wextra -fPIC -shared -o evroute.so evroute.c evroute_core.c -lc'
mkdir -p ../../modkit/Mods/ClusterIntegration/Update/evroute
cp evroute.so ../../modkit/Mods/ClusterIntegration/Update/evroute/evroute.so
rm -f evroute.so
ls -l ../../modkit/Mods/ClusterIntegration/Update/evroute/evroute.so
