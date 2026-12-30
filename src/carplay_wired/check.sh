#!/bin/sh
# check.sh: what carplay_wired.so exports and needs, read with the toolchain's
# binutils, and, with DUMPS=<folder holding lauf2/ and p2873/> (unit dumps,
# kept outside this repository), against the units' own files:
#   - the three libesoiap2 functions it takes over are exported by libesoiap2.so
#     and called by dio_manager's hooks through it (P2711 and P2873)
#   - Cinemo's NmeTransport::Send/Recv: defined in libNmeBaseClasses.so, called
#     through the PLT of cinemo/libNmeVfs.so, no DT_SYMBOLIC, and both start as
#     the hook's notes say. The libraries come from CINEMO_P2711=<folder> and
#     CINEMO_P2873=<folder> (each holding libNmeSDK.so, libNmeBaseClasses.so
#     and cinemo/); without them it says "NOT CHECKED", never "ok".
# Reads only. Exit 1 if something that could be checked is wrong.
set -e
cd "$(dirname "$0")"
SO=../../modkit/Mods/ClusterIntegration/Update/carplay_wired/carplay_wired.so
[ -f "$SO" ] || { echo "no $SO, run build.sh"; exit 1; }
MOUNT=""
[ -n "$DUMPS" ] && [ -d "$DUMPS" ] && MOUNT="-v $DUMPS:/d:ro"
[ -n "$CINEMO_P2711" ] && [ -d "$CINEMO_P2711" ] && MOUNT="$MOUNT -v $CINEMO_P2711:/c/P2711:ro"
[ -n "$CINEMO_P2873" ] && [ -d "$CINEMO_P2873" ] && MOUNT="$MOUNT -v $CINEMO_P2873:/c/P2873:ro"
docker run --rm --platform linux/amd64 -v "$PWD/$SO":/w/carplay_wired.so:ro $MOUNT qnx65-armv7-toolchain:4.9 sh -c '
  P=/opt/qnx650/host/linux/x86/usr/bin
  R=$(ls $P/arm-unknown-nto-qnx6.5.0eabi-readelf* | head -1); NM=$(ls $P/arm-unknown-nto-qnx6.5.0eabi-nm* | head -1)
  OD=$(ls $P/arm-unknown-nto-qnx6.5.0eabi-objdump* | head -1)
  bad=0
  echo "--- carplay_wired.so"
  $R -h /w/carplay_wired.so | grep -E "Type|Machine"
  $R -d /w/carplay_wired.so | grep -E "NEEDED|TEXTREL" || true
  if $R -d /w/carplay_wired.so | grep -q TEXTREL; then echo "WRONG: text relocations"; bad=1; fi
  EXP=$($NM -D --defined-only /w/carplay_wired.so | grep " T " | awk "{print \$3}" | grep -v "^_init\$\|^_fini\$\|^_btext\$" | sort | tr "\n" " ")
  echo "exports: $EXP"
  WANT="_ZN12NmeTransport4RecvER8NmeArrayIhE _ZN12NmeTransport4SendEPKhjPj _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE _ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE "
  if [ "$EXP" = "$WANT" ]; then echo "exports: exactly the five functions, ok"; else echo "WRONG: exports differ from the five functions"; bad=1; fi
  NEED=$($NM -D --undefined-only /w/carplay_wired.so | grep -v " w " | awk "{print \$2}" | sort | tr "\n" " ")
  echo "needs: $NEED"
  for s in $NEED; do case $s in __aeabi_*|__gnu_*|_Unwind*) echo "WRONG: needs $s (compiler helper the unit libc may not export)"; bad=1;; esac; done
  if [ ! -d /d ]; then echo "--- no DUMPS= given: nothing compared with a unit"; exit $bad; fi
  for u in lauf2:P2711 p2873:P2873; do
    d=/d/${u%%:*}/Dump; n=${u##*:}
    echo "--- $n ($d)"
    L=$d/lib/libesoiap2.so
    if [ ! -f $L ]; then echo "skipped: no $L"; continue; fi
    for s in _ZN4iap219CIAP2ControlSession13deployMessageERKNS_30CIAP2ControlSessionMessageViewE _ZN4iap29CIAP2Link13sendToSessionERKNS_15CIAP2PacketViewE _ZN4iap230CIAP2ControlSessionModuleIdent7processERKNS_30CIAP2ControlSessionMessageViewE; do
      if $NM -D --defined-only $L | grep -q " T $s\$"; then
        # bound by name when the library is loaded, so a preloaded definition takes it over: a call through the
        # PLT (JUMP_SLOT) or, for a virtual function, the vtable slot (ABS32 against the symbol)
        if $R -rW $L | grep -q "JUMP_SLOT.* $s\$"; then echo "ok: libesoiap2.so exports it and calls it through its PLT: $s"
        elif $R -rW $L | grep -q "R_ARM_ABS32.* $s\$"; then echo "ok: libesoiap2.so exports it and binds its vtable slot by name: $s"
        else echo "WRONG: exported, but neither a PLT call nor a vtable slot bound by name in libesoiap2.so: $s"; bad=1; fi
      else echo "WRONG: libesoiap2.so does not export $s"; bad=1; fi
    done
    # Cinemo: NmeTransport::Send/Recv must be defined in a library that is loaded with dio_manager
    # (libNmeBaseClasses.so, needed by libNmeSDK.so), and called by name from another one (JUMP_SLOT),
    # which must not bind its own symbols first (DT_SYMBOLIC). Where the files are: CINEMO_P2711= /
    # CINEMO_P2873= (a folder holding libNmeSDK.so, libNmeBaseClasses.so and cinemo/), else the dump.
    c=/c/$n
    [ -d $c ] || c=$d
    if [ ! -f $c/libNmeBaseClasses.so ] || [ ! -f $c/cinemo/libNmeVfs.so ] || [ ! -f $c/libNmeSDK.so ]; then
      echo "NOT CHECKED: no Cinemo libraries for $n (CINEMO_$n= not given, none in the dump): whether NmeTransport::Send/Recv exist and are called through a PLT there is open"
    else
      for s in _ZN12NmeTransport4SendEPKhjPj _ZN12NmeTransport4RecvER8NmeArrayIhE; do
        if $NM -D --defined-only $c/libNmeBaseClasses.so | grep -q " T $s\$"; then echo "ok: libNmeBaseClasses.so defines $s"; else echo "WRONG: libNmeBaseClasses.so does not define $s"; bad=1; fi
        if $R -rW $c/cinemo/libNmeVfs.so | grep -q "JUMP_SLOT.* $s\$"; then echo "ok: cinemo/libNmeVfs.so calls it through its PLT"; else echo "WRONG: no PLT call of $s in cinemo/libNmeVfs.so"; bad=1; fi
        for o in $c/libNmeSDK.so $c/cinemo/*.so; do
          [ $o = $c/cinemo/libNmeVfs.so ] && continue
          $R -rW $o 2>/dev/null | grep -q " $s\$" && echo "note: $(basename $o) refers to $s as well"
        done
      done
      if $R -d $c/cinemo/libNmeVfs.so | grep -q "(SYMBOLIC)"; then echo "WRONG: cinemo/libNmeVfs.so binds its own symbols first (DT_SYMBOLIC)"; bad=1; else echo "ok: cinemo/libNmeVfs.so has no DT_SYMBOLIC"; fi
      if $R -d $c/libNmeSDK.so | grep -q "NEEDED.*libNmeBaseClasses.so"; then echo "ok: libNmeSDK.so needs libNmeBaseClasses.so (loaded when dio_manager starts)"; else echo "WRONG: libNmeSDK.so does not need libNmeBaseClasses.so"; bad=1; fi
      # the first instructions of both, as read on 2026-12-28: Send calls the callback of the transport at this+16 with
      # the context at this+4; Recv reads {data, length} from the array and calls the one at this+12
      A=$($NM -D --defined-only $c/libNmeBaseClasses.so | grep " T _ZN12NmeTransport4SendEPKhjPj\$" | cut -c1-8)
      if $OD -d --start-address=0x$A --stop-address=$(printf "0x%x" $((0x$A + 24))) $c/libNmeBaseClasses.so | grep -q "ldr.r3, \[r0, #16\]"; then echo "ok: Send reads its callback at this+16, as noted in the hook"; else echo "WRONG: Send does not start as read (callback at this+16)"; bad=1; fi
      A=$($NM -D --defined-only $c/libNmeBaseClasses.so | grep " T _ZN12NmeTransport4RecvER8NmeArrayIhE\$" | cut -c1-8)
      if $OD -d --start-address=0x$A --stop-address=$(printf "0x%x" $((0x$A + 24))) $c/libNmeBaseClasses.so | grep -q "ldm.r1, {r1, r2}"; then echo "ok: Recv reads {data, length} from the array, as the hook assumes"; else echo "WRONG: Recv does not read {data, length} from the array as read"; bad=1; fi
      $NM -D --defined-only $c/libNmeSDK.so | grep -q " T ICinemoIAP_SendIAP2\$" && echo "note: libNmeSDK.so has ICinemoIAP_SendIAP2 (the way of Cinemo itself to send a raw message; not used)"
    fi
    D=$d/apps/dio_manager.real; [ -f $D ] || D=$d/apps/dio_manager
    if [ -f "$D" ]; then
      $R -d $D | grep -q "libNmeSDK.so" && echo "ok: dio_manager needs libNmeSDK.so (Cinemo)"
      $NM -D --undefined-only $D | grep -q " CinemoCreateIAP\$" && echo "ok: dio_manager calls CinemoCreateIAP"
    fi
  done
  exit $bad'
