#!/bin/sh
# Builds and runs the cp_lists tests on the host (Mac or Linux), with warnings as
# errors and AddressSanitizer / UBSan where the compiler has them.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/cp_lists_test.$$"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
cc -std=c99 -Wall -Wextra -Werror -O1 -g $SAN -o "$OUT" cp_lists.c test/cp_lists_test.c 2>/dev/null ||
    cc -std=c99 -Wall -Wextra -Werror -O1 -g -o "$OUT" cp_lists.c test/cp_lists_test.c
"$OUT"
RC=$?
rm -rf "$OUT" "$OUT.dSYM"
exit $RC
