#!/usr/bin/env bash
#
# build_navcompass.sh — LawPaul's NaviCompass.jar with the two CarPlay
# AppState classes replaced by the ones in src/ (only navigation is hidden
# from the head unit, phone and speech pass). His Android Auto class
# AndroidAuto2NavHandler stays byte for byte.
#
# The jar goes to Mods/NavCompassIgnore/Update/NaviCompass.jar on the card,
# so it replaces his jar on the unit. It has to be that jar: lsd.sh puts the
# jars on the boot class path in the order find lists them, so a second copy
# of the classes in another jar would win on one unit and lose on the next.
#
# Usage: modkit/navcompass/build_navcompass.sh <LawPaul's NaviCompass.jar> <out.jar> [ecj.jar]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[[ $# -ge 2 ]] || { echo "usage: $0 <NaviCompass.jar> <out.jar> [ecj.jar]" >&2; exit 2; }
ECJ="${3:-$HOME/.cache/ecj-3.20.0.jar}"
WORK="$(mktemp -d)"; trap 'rm -r "$WORK"' EXIT
# the classes need nothing but java.lang; the JDK only serves as the class library
java -jar "$ECJ" -source 1.4 -target 1.4 -g:none -nowarn --system "$(java -XshowSettings:properties -version 2>&1 | sed -n 's/^ *java.home = //p')" \
    -d "$WORK/out" "$HERE/src" 2>"$WORK/ecj.log" || { cat "$WORK/ecj.log" >&2; exit 1; }
python3 -I - "$1" "$WORK/out" "$2" <<'PY'
import hashlib, os, sys, zipfile
src, out, dst = sys.argv[1:4]
want = "90f63c66430872281d7544ac7c1ce0db803a544bd3208894c2124a7088fb8c84"
if hashlib.sha256(open(src, "rb").read()).hexdigest() != want:
    sys.exit("error: not the NaviCompass.jar this was made for")
names = ["org/dsi/ifc/carplay/AppState.class", "org/dsi/ifc/carplay2/AppState.class"]
new = {n: open(os.path.join(out, n), "rb").read() for n in names}
for n, d in new.items():
    if d[4:8] != b"\x00\x00\x00\x30":
        sys.exit(f"error: {n} is not class-file version 48")
    if b"StringBuilder" in d:
        sys.exit(f"error: {n} uses StringBuilder")
with zipfile.ZipFile(src) as zin, zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as zout:
    for i in zin.infolist():
        if i.filename in new:
            zi = zipfile.ZipInfo(i.filename, (1980, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED
            zout.writestr(zi, new.pop(i.filename))
        else:
            zout.writestr(i, zin.read(i.filename))
if new:
    sys.exit(f"error: not in the jar: {sorted(new)}")
print("built:", dst)
PY
