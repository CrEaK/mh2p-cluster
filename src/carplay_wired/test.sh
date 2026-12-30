#!/bin/sh
# Host tests of carplay_wired: cw_link.c on its own, and the hook compiled
# natively and preloaded behind a stand-in for the hooks before it
# (test/fake_hook.c), in front of stand-ins for Cinemo's transport and for
# libesoiap2 (test/fake_nme.c, test/fake_eso.c): once measuring, once bridging,
# and all of it a second time with AddressSanitizer and UBSan.
# Needs Docker; any image with gcc will do, the toolchain image is there anyway
# (its own PATH puts the QNX assembler first, hence the plain PATH).
set -e
cd "$(dirname "$0")"
docker run --rm --platform linux/amd64 -v "$PWD":/src:ro -w /tmp qnx65-armv7-toolchain:4.9 sh -c '
  PATH=/usr/local/bin:/usr/bin:/bin; export PATH
  W="-std=gnu99 -O1 -Wall -Wextra"
  gcc $W -o tl /src/test/cw_link_test.c /src/cw_link.c && ./tl &&
  gcc $W -fPIC -shared -o libfakenme.so /src/test/fake_nme.c &&
  gcc $W -fPIC -shared -o libfakeeso.so /src/test/fake_eso.c &&
  gcc $W -fPIC -shared -o libhook.so /src/test/fake_hook.c -ldl &&
  gcc $W -Werror -DCW_TEST -fPIC -shared -fvisibility=hidden -o libcw.so /src/carplay_wired.c /src/cw_link.c -ldl -lpthread -lrt &&
  gcc $W -rdynamic -o t /src/test/test_main.c /src/cw_link.c -L. -lfakenme -lfakeeso -ldl &&
  rm -rf /tmp/cwtest && mkdir -p /tmp/cwtest/cluster &&
  LD_LIBRARY_PATH=. LD_PRELOAD=./libhook.so:./libcw.so ./t measure &&
  cp /tmp/cwtest/carplay_wired.log /tmp/measure.log && rm -rf /tmp/cwtest && mkdir -p /tmp/cwtest/cluster &&
  : > /tmp/cwtest/cluster/carplay_wired_active &&
  CW_SHOW=1 LD_LIBRARY_PATH=. LD_PRELOAD=./libhook.so:./libcw.so ./t bridge &&
  echo "--- log of the bridge run:" && head -60 /tmp/cwtest/carplay_wired.log | cut -c1-260 &&
  echo "--- the same once more with AddressSanitizer and UBSan:" &&
  S="$W -g -fsanitize=address,undefined -fno-omit-frame-pointer" && A=$(gcc -print-file-name=libasan.so) &&
  ASAN_OPTIONS=detect_leaks=0 && export ASAN_OPTIONS &&
  gcc $S -o tls /src/test/cw_link_test.c /src/cw_link.c && ./tls &&
  gcc $S -DCW_TEST -fPIC -shared -fvisibility=hidden -o libcw.so /src/carplay_wired.c /src/cw_link.c -ldl -lpthread -lrt &&
  gcc $S -rdynamic -o ts /src/test/test_main.c /src/cw_link.c -L. -lfakenme -lfakeeso -ldl &&
  rm -rf /tmp/cwtest && mkdir -p /tmp/cwtest/cluster &&
  { LD_LIBRARY_PATH=. LD_PRELOAD=$A:./libhook.so:./libcw.so ./ts measure 2>/tmp/san.txt; r=$?; grep -v "Unable to get registers" /tmp/san.txt; [ $r = 0 ]; } &&
  rm -rf /tmp/cwtest && mkdir -p /tmp/cwtest/cluster && : > /tmp/cwtest/cluster/carplay_wired_active &&
  { LD_LIBRARY_PATH=. LD_PRELOAD=$A:./libhook.so:./libcw.so ./ts bridge 2>/tmp/san.txt; r=$?; grep -v "Unable to get registers" /tmp/san.txt; [ $r = 0 ]; }'
