#!/bin/sh
# Host unit tests for evroute_core (no car, no QNX toolchain needed).
set -e
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/test_evroute_core.$$"
cc -std=c99 -Wall -Wextra -Werror -fsanitize=address,undefined -g -o "$out" test_evroute_core.c evroute_core.c
"$out"
rm -f "$out"
