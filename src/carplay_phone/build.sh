#!/bin/sh
# Builds carplay_phone.so (GPL-3.0-or-later, see carplay_phone.c) and copies it to
# the ModKit overlay, Update/carplay_phone/carplay_phone.so. Runs the host tests
# of the pure part first (test.sh).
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
      -o carplay_phone.so carplay_phone.c cp_lists.c -lc'
mkdir -p ../../modkit/Mods/ClusterIntegration/Update/carplay_phone
cp carplay_phone.so ../../modkit/Mods/ClusterIntegration/Update/carplay_phone/carplay_phone.so
rm -f carplay_phone.so
ls -l ../../modkit/Mods/ClusterIntegration/Update/carplay_phone/carplay_phone.so
