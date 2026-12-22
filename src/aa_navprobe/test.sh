#!/bin/sh
# Builds and runs the aa_navprobe host test (Mac or Linux): a fake receiver,
# built messages, the log checked. Warnings are errors; AddressSanitizer and
# UBSan where the compiler has them.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/aa_navprobe_test.$$"
mkdir -p "$OUT"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
DEF="-DNAVPROBE_TEST -DLOG_PATH=\"$OUT/aa_navprobe.log\" -DVERSION_FILE=\"aa_navprobe_version\" -DUICONFIG_FILE=\"aa_navprobe_uiconfig\" -DETA_FILE=\"aa_eta\""
cc -std=gnu99 -Wall -Wextra -Werror -O1 -g $SAN $DEF -o "$OUT/t" aa_navprobe.c test.c 2>/dev/null ||
    cc -std=gnu99 -Wall -Wextra -Werror -O1 -g $DEF -o "$OUT/t" aa_navprobe.c test.c
set +e
(cd "$OUT" && ./t)
RC=$?
rm -rf "$OUT"
exit $RC
