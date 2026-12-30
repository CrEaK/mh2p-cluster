#!/bin/sh
# Builds carplay_wired.so (GPL-3.0-or-later, see carplay_wired.c) and copies it
# to the ModKit overlay, Update/carplay_wired/carplay_wired.so. Runs the host
# tests first (test.sh) and check.sh afterwards (what the library exports and
# needs, against the P2711 and P2873 dumps if DUMPS= points at them).
#
# Needs Docker and the QNX 6.5 ARMv7 toolchain image from
# https://github.com/luka-dev/qnx65-armv7-toolchain, built once as
#   docker build --platform linux/amd64 -t qnx65-armv7-toolchain:4.9 .
# (GCC 4.9; the binaries run on the MH2p's QNX 6.6).
set -e
cd "$(dirname "$0")"
./test.sh
docker run --rm --platform linux/amd64 -v "$PWD":/src -w /src qnx65-armv7-toolchain:4.9 sh -c '
  arm-unknown-nto-qnx6.5.0eabi-gcc -std=gnu99 -O2 -Wall -Wextra -Werror -fPIC -shared -fvisibility=hidden \
      -o carplay_wired.so carplay_wired.c cw_link.c -lc'
mkdir -p ../../modkit/Mods/ClusterIntegration/Update/carplay_wired
cp carplay_wired.so ../../modkit/Mods/ClusterIntegration/Update/carplay_wired/carplay_wired.so
rm -f carplay_wired.so
ls -l ../../modkit/Mods/ClusterIntegration/Update/carplay_wired/carplay_wired.so
./check.sh
