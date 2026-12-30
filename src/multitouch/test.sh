#!/bin/sh
# Host test of multitouch.c and mt_core.c: the hook compiled natively and run
# against a stand-in for libairplay's two functions (test/fake.c). Needs
# Docker; any image with gcc will do, the toolchain image is there anyway (its
# own PATH puts the QNX assembler first, hence the plain PATH).
set -e
cd "$(dirname "$0")"
docker run --rm --platform linux/amd64 -v "$PWD":/src:ro -w /tmp qnx65-armv7-toolchain:4.9 sh -c '
  PATH=/usr/local/bin:/usr/bin:/bin; export PATH
  gcc -std=gnu99 -O1 -Wall -Wextra -fPIC -shared -o libfake.so /src/test/fake.c &&
  gcc -std=gnu99 -O1 -Wall -Wextra -Wno-unused-function -rdynamic -o t /src/test/test_main.c \
      -L. -lfake -ldl -lpthread -lrt &&
  LD_LIBRARY_PATH=. ./t && echo "--- log of the run:" && tail -12 /tmp/multitouch.log'
