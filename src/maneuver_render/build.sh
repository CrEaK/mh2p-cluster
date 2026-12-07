#!/bin/sh
# Builds maneuver_render and maneuver_demo for the Audi MH2p and copies them,
# with our own flag_atlas.rgba, turn_anim.sh (keeps the renderer running, see
# turn_animation in the installer) and the licence files, to the ModKit
# overlay, Update/maneuver_render/.
#
# Needs Docker and the QNX 6.5 ARMv7 toolchain image from
# https://github.com/luka-dev/qnx65-armv7-toolchain, built once as
#   docker build --platform linux/amd64 -t qnx65-armv7-toolchain:4.9 .
# (GCC 4.9; the binaries run on the MH2p's QNX 6.6). GPL-3.0-or-later.
set -e
cd "$(dirname "$0")"
docker run --rm --platform linux/amd64 -v "$PWD":/src -w /src qnx65-armv7-toolchain:4.9 make mh2p
python3 -I mh2p/make_flag.py out/flag_atlas.rgba
DEST=../../modkit/Mods/ClusterIntegration/Update/maneuver_render
mkdir -p "$DEST"
cp out/mh2p/maneuver_render out/mh2p/maneuver_demo out/flag_atlas.rgba "$DEST/"
cp mh2p/turn_anim.sh "$DEST/turn_anim.sh"
chmod 755 "$DEST/turn_anim.sh"
cp COPYING "$DEST/COPYING"
cp mh2p/font/OFL.txt "$DEST/FONT-OFL.txt"
cp NOTICE.txt "$DEST/NOTICE.txt"
ls -l "$DEST"
