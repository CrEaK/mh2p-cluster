#!/bin/sh
# Builds aa_nav.so (GPL-3.0-or-later, see aa_nav.c) and copies it to
# the ModKit overlay, Update/aa_nav/aa_nav.so. Runs the host test
# first (test.sh).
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
      -o aa_nav.so aa_nav.c -lc &&
  arm-unknown-nto-qnx6.5.0eabi-readelf -W -D -s aa_nav.so | awk "/ GLOBAL / && !/ UND /"; arm-unknown-nto-qnx6.5.0eabi-readelf -d aa_nav.so | awk "/NEEDED/"'
mkdir -p ../../modkit/Mods/ClusterIntegration/Update/aa_nav
cp aa_nav.so ../../modkit/Mods/ClusterIntegration/Update/aa_nav/aa_nav.so
rm -f aa_nav.so
ls -l ../../modkit/Mods/ClusterIntegration/Update/aa_nav/aa_nav.so
