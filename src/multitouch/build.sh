#!/bin/sh
# Builds multitouch.so (GPL-3.0-or-later, see multitouch.c) into
# modkit/Mods/ClusterIntegration/Update/multitouch/multitouch.so. Runs the host
# tests first (test.sh).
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
      -o multitouch.so multitouch.c mt_core.c -lc'
mkdir -p ../../modkit/Mods/ClusterIntegration/Update/multitouch
cp multitouch.so ../../modkit/Mods/ClusterIntegration/Update/multitouch/multitouch.so
rm -f multitouch.so
ls -l ../../modkit/Mods/ClusterIntegration/Update/multitouch/multitouch.so
