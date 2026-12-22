#!/bin/sh
# Builds and runs the aa_nav host test (Mac or Linux); warnings are errors,
# AddressSanitizer and UBSan where the compiler has them.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/aa_nav_test.$$"
mkdir -p "$OUT"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
DEF="-DAANAV_TEST -DDIR_CLUSTER=\"./\" -DDIR_TMP=\"./\""
cc -std=gnu99 -Wall -Wextra -Werror -O1 -g $SAN $DEF -o "$OUT/t" aa_nav.c test.c 2>/dev/null ||
    cc -std=gnu99 -Wall -Wextra -Werror -O1 -g $DEF -o "$OUT/t" aa_nav.c test.c
set +e
(cd "$OUT" && ./t)
RC=$?
rm -rf "$OUT"
exit $RC
