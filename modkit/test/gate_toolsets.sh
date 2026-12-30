#!/usr/bin/env bash
# gate_test4.sh SCRATCH REPO TOOLSET : installer behaviour on a simulated Audi unit
set -u
SCR="$1"; REPO="$2"; TS="$3"; export PATH="$SCR/stubs:$PATH"
M="$SCR/mkshwrap_$TS/mksh"
SYMS_SO=$SCR/zip34/Mods/ClusterIntegration/Update/gal_cluster.so
AA=de/audi/app/terminalmode/smartphone/androidauto2/AndroidAuto2Subsystem
SM=de/audi/app/car/adi/legacy/sportchrono/StorageMountHandler
CP=de/audi/app/terminalmode/smartphone/carplay/CarPlayDSIManager
res() { printf '%-60s %s\n' "$1" "$2"; }
mkjar() { # out.jar big? classes...   (central directory at the end, > 8 MB when big)
  local out="$1" big="$2"; shift 2; rm -rf "$SCR/jarsrc"; mkdir -p "$SCR/jarsrc"
  (cd "$SCR/jarsrc"; for c in "$@"; do mkdir -p "$(dirname "$c")"; head -c 300 /dev/urandom > "$c"; done
   [[ "$big" == 1 ]] && head -c 10485760 /dev/urandom > pad.bin
   rm -f "$out"; zip -q -0 -r "$out" . )
}
setup() { # $1 release  $2 lsd.jar: none|aa|aa+sm  $3 jxe: none|aa|aa+sm  $4 markers
  rm -rf /mnt/app /fs /ifs; mkdir -p /mnt/app/armle/usr/bin /mnt/app/armle/bin /mnt/app/eso/hmi/lsd/jars /mnt/app/eso/bin/apps /mnt/app/eso/lib /ifs
  ln -sf /usr/bin/wc /mnt/app/armle/usr/bin/wc      # the unit keeps wc here, off the ModKit PATH
  printf 'GALBIN\n' > /mnt/app/eso/bin/apps/gal; printf 'DIOBIN\n' > /mnt/app/eso/bin/apps/dio_manager; chmod 755 /mnt/app/eso/bin/apps/*
  printf '#!/bin/sh\nprintf "%%060d%%s\\n" 0 "'"$1"'"\n' > /mnt/app/armle/usr/bin/pc; chmod 755 /mnt/app/armle/usr/bin/pc
  # five small plugin jars like the unit's, none with the classes
  for j in AppDevelopment diag xEventRecorder xTcpKeyPanel xTcpLog; do mkjar /mnt/app/eso/hmi/lsd/jars/$j.jar 0 de/audi/plugins/$j/Plugin.class; done
  case "$2" in aa) mkjar /mnt/app/eso/hmi/lsd/lsd.jar 1 $AA.class $CP.class ;; aa+sm) mkjar /mnt/app/eso/hmi/lsd/lsd.jar 1 $AA.class $CP.class $SM.class ;; esac
  case "$3" in aa) { head -c 4000 /dev/urandom; printf '%s' "$AA"; head -c 4000 /dev/urandom; } > /ifs/lsd.jxe ;;
               aa+sm) { head -c 4000 /dev/urandom; printf '%s' "$AA"; head -c 100 /dev/urandom; printf '%s' "$SM"; head -c 4000 /dev/urandom; } > /ifs/lsd.jxe ;; esac
  { head -c 200 /dev/urandom; readelf --dyn-syms -W $SYMS_SO | awk '$7!="UND" && $4=="FUNC" && $5=="GLOBAL" {print $8}' | grep '^_ZN' | grep -v sendChannelOpenResp; head -c 200 /dev/urandom; } > /mnt/app/eso/lib/libautoreceiver.so
  rm -rf "$SCR/fakesd"; mkdir -p "$SCR/fakesd/Mods/ClusterIntegration"; cp -r "$REPO/modkit/Mods/ClusterIntegration/Update" "$SCR/fakesd/Mods/ClusterIntegration/"
  cp "$SCR/zip34/Mods/ClusterIntegration/Update/ClusterIntegration_v0034_beta2_candidate_90d0b76.jar" "$SCR/fakesd/Mods/ClusterIntegration/Update/"
  for f in cluster gal_cluster.so dio_cluster.so; do printf 'payload %s\n' "$f" > "$SCR/fakesd/Mods/ClusterIntegration/Update/$f"; done
  printf 'payload aa cluster\n' > "$SCR/fakesd/Mods/ClusterIntegration/Update/aa_only/cluster"
  cp $SCR/zip34/Mods/ClusterIntegration/Update/cluster_config.json "$SCR/fakesd/Mods/ClusterIntegration/Update/"
  # keep the restricted PATH: the unit's /usr/bin is QNX, the harness box's is not
  sed -i 's|^export PATH=.*|export PATH="$PATH:/mnt/app/armle/usr/bin:/mnt/app/armle/bin"|' "$SCR/fakesd/Mods/ClusterIntegration/Update/install.sh" "$SCR/fakesd/Mods/ClusterIntegration/Update/uninstall.sh"
  for m in $4; do touch "$SCR/fakesd/Mods/ClusterIntegration/$m"; done
  export MOD_PATH="$SCR/fakesd/Mods/ClusterIntegration/Update"
}
STUB=/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_StorageMountHandler_stub.jar
run() { "$M" "$MOD_PATH/install.sh" 2>&1; }
# The box, the head-up display and the flag are on by default on Audi P2711 and
# P2873. frun keeps the tests of the single files meaningful: it writes a
# settings.txt that says 0 for every switch whose file is not on the card
# (nav_box_tabs.txt stands for turn_box_on_map=0), then runs the installer.
frun() {
  local d="$SCR/fakesd/Mods/ClusterIntegration"
  { [[ -e "$d/nav_box.txt" ]] || echo turn_box=0
    [[ -e "$d/hud_arrows.txt" ]] || echo hud_navigation=0
    [[ -e "$d/nav_flag.txt" ]] || echo destination_flag=0
    if [[ -e "$d/nav_box_tabs.txt" ]]; then echo turn_box_on_map=0; else echo turn_box_on_map=1; fi
  } > "$d/settings.txt"
  run
}
echo "##### toolset $TS"
echo "=== A: Audi, lsd.jar has AA but not SM, jxe has AA only"
setup MH2p_ER_AUG35_P2873 aa aa "diag.txt"; out=$(run); rc=$?
echo "$out" | grep -E 'tools missing|file compare|binary search|stock AA|hmi class|stand-in|hook symbols|backup verified|hmi reference|ERROR' | sed 's/^/    | /'
[[ $rc == 0 ]] && res "A install exit 0" PASS || res "A install exit 0" "FAIL ($rc)"
echo "$out" | grep -q 'tools missing:.* wc' && res "A wc found via armle PATH" FAIL || res "A wc found via armle PATH" PASS
if echo "$out" | grep -q 'binary search:     none'; then
  [[ -f $STUB ]] && res "A stub installed by default when unknown" PASS || res "A stub installed by default when unknown" FAIL
  echo "$out" | grep -q 'hook symbols:      skipped' && res "A symbols skipped (no binary search)" PASS || res "A symbols skipped" FAIL
else
  echo "$out" | grep -q 'stock AA class:    AndroidAuto2Subsystem found in: lsd/lsd.jar' && res "A control class found in lsd.jar tail" PASS || res "A control class found in lsd.jar tail" FAIL
  echo "$out" | grep -q 'StorageMountHandler NOT found' && [[ -f $STUB ]] && res "A SM not found -> stub installed" PASS || res "A SM not found -> stub installed" FAIL
  echo "$out" | grep -q 'hook symbols:      13/14' && res "A symbols 13/14 via self-tested search" PASS || res "A symbols 13/14" FAIL
  echo "$out" | grep -q 'hmi reference:     the shadowed classes are in /mnt/app/eso/hmi/lsd/lsd.jar' && res "A lsd.jar named for signature check" PASS || res "A lsd.jar named" FAIL
fi
grep -q "add $STUB" "$MOD_PATH/Backup/manifest.txt" && res "A stub recorded as add in manifest" PASS || res "A stub recorded" FAIL
[[ -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Navigation.jar && ! -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_v0034_beta2_candidate_90d0b76.jar ]] && res "A aa_only jar installed, full jar not" PASS || res "A aa_only jar" FAIL
[[ ! -f /tmp/cluster_lsdtail.* ]] 2>/dev/null; ls /tmp/cluster_lsdtail.* >/dev/null 2>&1 && res "A tail temp file removed" FAIL || res "A tail temp file removed" PASS
echo "=== A1: update from beta 5, the Audi JAR under its old name"
OLDJ=/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_v0034_beta2_candidate_90d0b76_aa.jar
printf 'beta 5 aa jar\n' > $OLDJ; out=$(run)
[[ ! -f $OLDJ && -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Navigation.jar ]] && echo "$out" | grep -q "remove old jar:    $OLDJ" && ls "$MOD_PATH"/Backup/ClusterIntegration_v0034_beta2_candidate_90d0b76_aa.jar.backup.* >/dev/null 2>&1 && res "A1 old Audi JAR name removed with a backup, new name installed" PASS || { res "A1 old Audi JAR name" FAIL; echo "$out" | grep -E 'old jar|Navigation'; }
rm -f "$MOD_PATH"/Backup/ClusterIntegration_v0034_beta2_candidate_90d0b76_aa.jar.backup.*   # A2 counts jar backups
echo "=== A2: re-run is idempotent (no stub churn)"
sleep 1; out=$(run)
echo "$out" | grep -q "skip identical:    $STUB" && res "A2 stub skip identical on re-run" PASS || res "A2 stub skip identical" FAIL
churn=$(ls "$MOD_PATH/Backup" | grep -E '^(ClusterIntegration_.*\.jar|cluster|gal_cluster\.so|dio_cluster\.so)\.backup\.' | wc -l)
[[ $churn -eq 0 ]] && res "A2 unchanged files not re-backed-up on re-run" PASS || res "A2 unchanged files re-backed-up ($churn)" FAIL
echo "$out" | grep -c 'skip identical' | awk '{ if ($1 >= 4) print "PASS"; else print "FAIL" }' | sed 's/^/A2 skip identical lines on re-run                             /'
echo "=== B: no_stub.txt removes an installed stub"
touch "$SCR/fakesd/Mods/ClusterIntegration/no_stub.txt"; out=$(run)
echo "$out" | grep -q 'stand-in class:    OFF' && [[ ! -f $STUB ]] && res "B no_stub.txt -> stub removed" PASS || res "B no_stub.txt" FAIL
echo "$out" | grep -q "remove stand-in:   $STUB" && res "B removal logged" PASS || res "B removal logged" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/no_stub.txt"
echo "=== C: uninstall removes everything incl. stub"
run >/dev/null; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
[[ ! -f $STUB && ! -f /mnt/app/eso/bin/apps/gal.real && "$(cat /mnt/app/eso/bin/apps/gal)" == "GALBIN" && -z "$(ls /mnt/app/eso/hmi/lsd/jars | grep ClusterIntegration)" ]] && res "C uninstall clean" PASS || res "C uninstall clean" FAIL
echo "=== D: lsd.jar provides SM -> stub not needed (and removed if present)"
setup MH2p_ER_AUG35_P2873 aa+sm aa+sm ""; touch $STUB; out=$(run)
if echo "$out" | grep -q 'binary search:     none'; then
  [[ -f $STUB ]] && res "D (no search) stub kept by default" PASS || res "D (no search) stub kept" FAIL
else
  echo "$out" | grep -q 'stand-in class:    not needed' && [[ ! -f $STUB ]] && res "D SM found -> stub not installed, stale one removed" PASS || res "D SM found" FAIL
fi
echo "=== E: jxe only (no lsd.jar), grep toolsets search it"
setup MH2p_ER_AUG35_P2873 none aa+sm ""; out=$(run)
echo "$out" | grep -E 'binary search|stock AA|hmi class|stand-in' | sed 's/^/    | /'
if echo "$out" | grep -q 'binary search:     grep'; then
  echo "$out" | grep -q 'found in: /ifs/lsd.jxe' && res "E classes found in jxe" PASS || res "E classes found in jxe" FAIL
else
  echo "$out" | grep -q 'stand-in class:    ON' && res "E no grep -> stub on (unknown)" PASS || res "E stub on" FAIL
fi
echo "=== F: control class invisible -> SM negative treated as unknown"
setup MH2p_ER_AUG35_P2873 none none ""; out=$(run)
echo "$out" | grep -q 'stand-in class:    ON (presence of StorageMountHandler could not be checked' && res "F unknown -> default stub" PASS || res "F unknown -> default stub" FAIL
echo "=== G: Porsche never gets the stub"
setup MH2p_US_PO416_P2870 aa aa ""; out=$(run)
[[ ! -f $STUB ]] && ! echo "$out" | grep -q 'stand-in class:' && res "G Porsche: no stub line, no stub" PASS || res "G Porsche no stub" FAIL
! echo "$out" | grep -q 'audi default' && [[ ! -f /mnt/app/eso/bin/apps/cluster/gal_env ]] && grep -q '"gal_h264": { "codecRes": 720,  "mode": "letter"' /mnt/app/eso/bin/apps/cluster/cluster_config.json && res "G Porsche: no Audi defaults (gal_h264 as shipped, no gal_env)" PASS || res "G Porsche: no Audi defaults" FAIL
echo "$out" | grep -q 'WARNING: StorageMountHandler not found in this Porsche' && res "G Porsche warning when SM missing (search worked)" PASS || res "G Porsche warning (or skipped)" "n/a"
echo "=== H: backup verification path"
setup MH2p_ER_AUG35_P2873 aa aa ""; run >/dev/null; printf 'changed\n' > "$MOD_PATH/aa_only/cluster"; out=$(run)
echo "$out" | grep -E 'file compare|backup verified|backup target.*cluster ' | sed 's/^/    | /'
echo "$out" | grep -q 'backup target:     /mnt/app/eso/bin/apps/cluster/cluster ->' && res "H changed file backed up and replaced" PASS || res "H changed file replaced" FAIL
if echo "$out" | grep -q 'file compare:      wc'; then echo "$out" | grep -q 'backup verified:   by size, line and word counts' && res "H wc fingerprint verification reported" PASS || res "H wc fingerprint reported" FAIL; elif echo "$out" | grep -q 'file compare:      size only'; then echo "$out" | grep -q 'backup verified:   by size only' && res "H size-only verification reported" PASS || res "H size-only reported" FAIL; else res "H content comparator used" PASS; fi
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc"
echo "=== I: block.key overrides and gal_env.txt"
setup MH2p_ER_AUG35_P2873 aa aa ""
printf 'gal_h264.mode="stretch"\r\ngal_h264.codecRes=1080\r\ngal_h264.zoomY=1.5\r\nmirror.panX=0.25\r\nforceRHD=true\r\nconfig.bad=1\r\ngal_h264.nested={1}\r\n' > "$SCR/fakesd/Mods/ClusterIntegration/config_overrides.txt"
printf '# insets\r\nGAL_CLUSTER_INSET_TOP=180\r\nGAL_CLUSTER_INSET_BOTTOM=180  # band\r\nGAL_CLUSTER_LOG=1\r\nPATH=/evil\r\nGAL_CLUSTER_X=a b\r\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"
out=$(run); echo "$out" | grep -E 'config override|gal env' | sed 's/^/    | /'
python3 - /mnt/app/eso/bin/apps/cluster/cluster_config.json <<'PY'
import json,sys
c=json.load(open(sys.argv[1]))
g=c["config"]["gal_h264"]; m=c["config"]["mirror"]
def res(n,ok): print(("PASS " if ok else "FAIL ")+n)
res("I gal_h264.mode stretch", g["mode"]=="stretch")
res("I gal_h264.codecRes 1080", g["codecRes"]==1080)
res("I gal_h264.zoomY 1.5", g["zoomY"]==1.5)
res("I mirror.panX 0.25, other mirror keys intact", m["panX"]==0.25 and m["mode"]=="fill" and m["zoomX"]==1.0)
res("I forceRHD still works", c["config"]["forceRHD"] is True)
res("I Porsche entries of carConfig renamed on Audi, contents kept", sorted(c["carConfig"])==["porsche_4_1","porsche_5_3","porsche_6_2","porsche_6_8"] and all(v["gal_h264"]["mode"]=="letter" for v in c["carConfig"].values()))
PY
echo "$out" | grep -q "config override:   WARN 'config.bad'" && res "I unknown block.key ignored" PASS || res "I unknown block.key ignored" FAIL
echo "$out" | grep -q "WARN 'gal_h264.nested' value" && res "I non-scalar value rejected" PASS || res "I non-scalar value rejected" FAIL
GE=/mnt/app/eso/bin/apps/cluster/gal_env
[[ "$(cat $GE)" == $'GAL_CLUSTER_INSET_TOP=180\nGAL_CLUSTER_INSET_BOTTOM=180\nGAL_CLUSTER_LOG=1\nGAL_CLUSTER_RES=1080' ]] && res "I gal_env holds only valid lines (CR/comments/PATH/spaces dropped) plus the Audi default" PASS || { res "I gal_env content" FAIL; cat $GE; }
echo "$out" | grep -q 'audi default:      GAL_CLUSTER_RES=1080 (gal env)' && res "I Audi default GAL_CLUSTER_RES logged" PASS || res "I Audi default GAL_CLUSTER_RES logged" FAIL
echo "$out" | grep -q 'audi default:      gal_h264.panY = 0.0' && res "I Audi gal_h264 defaults logged (overrides applied after them)" PASS || res "I Audi gal_h264 defaults logged" FAIL
grep -q "add $GE" "$MOD_PATH/Backup/manifest.txt" && res "I gal_env recorded as add" PASS || res "I gal_env recorded as add" FAIL
printf '#!/bin/sh\necho "TOP=$GAL_CLUSTER_INSET_TOP LOG=$GAL_CLUSTER_LOG MERGE=${GAL_CLUSTER_MERGE:-unset}"\n' > /mnt/app/eso/bin/apps/gal.real; chmod 755 /mnt/app/eso/bin/apps/gal.real
mksh /mnt/app/eso/bin/apps/gal 2>/dev/null | grep -q 'TOP=180 LOG=1 MERGE=unset' && res "I wrapper exports gal_env (live mode)" PASS || res "I wrapper exports gal_env" FAIL
grep -q 'gal env: GAL_CLUSTER_LOG=1' /tmp/gal_preload.log && res "I wrapper logs the env lines" PASS || res "I wrapper logs env" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"; out=$(run)
[[ "$(cat $GE 2>/dev/null)" == 'GAL_CLUSTER_RES=1080' ]] && ! echo "$out" | grep -q 'remove gal env:' && res "I gal_env holds only the Audi default when gal_env.txt is gone" PASS || { res "I gal_env without gal_env.txt" FAIL; cat $GE; }
printf 'GAL_CLUSTER_RES=720\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"; out=$(run)
[[ "$(cat $GE)" == 'GAL_CLUSTER_RES=720' ]] && ! echo "$out" | grep -q 'audi default:      GAL_CLUSTER_RES' && res "I GAL_CLUSTER_RES from gal_env.txt wins over the Audi default" PASS || { res "I GAL_CLUSTER_RES from gal_env.txt wins" FAIL; cat $GE; }
printf 'GAL_CLUSTER_LOG=1\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"; run >/dev/null; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $GE && ! -d /mnt/app/eso/bin/apps/cluster ]] && res "I uninstall removes gal_env via manifest" PASS || res "I uninstall removes gal_env" FAIL
printf 'on\n' > "$SCR/fakesd/Mods/ClusterIntegration/daemon_log.txt"; out=$(run)
DV=/mnt/app/eso/bin/apps/cluster/daemon_verbose
[[ -f $DV ]] && echo "$out" | grep -q 'daemon log:        ON' && res "I daemon_log.txt installs the daemon_verbose marker" PASS || res "I daemon_log.txt marker" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/daemon_log.txt"; out=$(run)
[[ ! -f $DV ]] && echo "$out" | grep -q 'daemon log:        OFF' && res "I daemon_verbose removed when daemon_log.txt is gone" PASS || res "I daemon_verbose removed" FAIL
DS=/mnt/app/eso/bin/apps/cluster/daemon_size
echo "$out" | grep -q 'cockpit size:      detected by the daemon (cockpit_size=1920x722 in settings.txt' && [[ ! -f $DS ]] && res "I no cockpit_size.txt: daemon detects the size" PASS || res "I no cockpit_size.txt" FAIL
printf '1920x722\r\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1920 yres=722' ]] && echo "$out" | grep -q 'cockpit size:      xres=1920 yres=722 (cockpit_size.txt' && res "I cockpit_size.txt installs daemon_size (CR dropped)" PASS || { res "I cockpit_size.txt installs daemon_size" FAIL; cat $DS; }
grep -q "add $DS" "$MOD_PATH/Backup/manifest.txt" && res "I daemon_size recorded as add" PASS || res "I daemon_size recorded as add" FAIL
out=$(run); echo "$out" | grep -q "skip identical:    $DS" && res "I unchanged cockpit size is not rewritten" PASS || res "I unchanged cockpit size" FAIL
printf '# Q3\n  1280 X 640   # first valid line wins\n1540x720\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1280 yres=640' ]] && res "I cockpit size: comments and blanks dropped, first valid line wins" PASS || { res "I cockpit size comments" FAIL; cat $DS; }
printf 'xres=1920 yres=722; rm -rf /\n32x722\n1920x5000\n1920\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ ! -f $DS ]] && echo "$out" | grep -q 'cockpit size:      WARN cockpit_size.txt has no line like 1920x722' && echo "$out" | grep -q "cockpit size:      detected by the daemon (removed $DS)" && res "I invalid cockpit_size.txt is ignored and daemon_size removed" PASS || { res "I invalid cockpit_size.txt" FAIL; cat $DS; }
printf '1920x722\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; run >/dev/null; rm -f "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ ! -f $DS ]] && echo "$out" | grep -q "cockpit size:      detected by the daemon (removed $DS)" && res "I daemon_size removed when cockpit_size.txt is gone" PASS || res "I daemon_size removed" FAIL
printf '1920x722\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; run >/dev/null; rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $DS ]] && res "I uninstall removes daemon_size without a manifest" PASS || res "I uninstall removes daemon_size" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"
# Audi Q3 (software MH2p_.._AU_P....): the daemon would take the MMI screen, so
# the installer sets 1920x722 unless the card says otherwise
fakerel() { printf '#!/bin/sh\nprintf "%%060d%%s\\n" 0 "'"$1"'"\n' > /mnt/app/armle/usr/bin/pc; chmod 755 /mnt/app/armle/usr/bin/pc; }
fakerel MH2p_ER_AU_P2711; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1920 yres=722' ]] && echo "$out" | grep -q 'cockpit size:      xres=1920 yres=722 (Audi Q3 by its software MH2p_ER_AU_P2711, cockpit_size=auto' && res "I Audi Q3 without a size on the card gets 1920x722" PASS || { res "I Audi Q3 default size" FAIL; cat $DS; echo "$out" | grep 'cockpit size'; }
out=$(run); echo "$out" | grep -q "skip identical:    $DS" && res "I Audi Q3 default size is not rewritten" PASS || res "I Audi Q3 default size rewritten" FAIL
printf 'cockpit_size=auto\n' > "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"; out=$(run)
[[ ! -f $DS ]] && echo "$out" | grep -q "cockpit size:      detected by the daemon (removed $DS)" && res "I Audi Q3 with cockpit_size=auto keeps the daemon's detection" PASS || { res "I Audi Q3 cockpit_size=auto" FAIL; cat $DS; echo "$out" | grep 'cockpit size'; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"; printf '1280x640\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1280 yres=640' ]] && echo "$out" | grep -q 'cockpit size:      xres=1280 yres=640 (cockpit_size.txt' && res "I Audi Q3: a size on the card wins over the default" PASS || { res "I Audi Q3 size on the card" FAIL; cat $DS; }
printf 'nonsense\n' > "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1920 yres=722' ]] && echo "$out" | grep -q 'cockpit size:      WARN cockpit_size.txt has no line like 1920x722' && res "I Audi Q3: an invalid cockpit_size.txt falls back to 1920x722" PASS || { res "I Audi Q3 invalid cockpit_size.txt" FAIL; cat $DS; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/cockpit_size.txt"; fakerel MH2p_US_AU_P2873; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1920 yres=722' ]] && res "I Audi Q3 of another region (US, P2873) gets 1920x722" PASS || { res "I Audi Q3 US" FAIL; echo "$out" | grep 'cockpit size'; }
fakerel MH2p_ER_AUG35_P2873; out=$(run)
[[ ! -f $DS ]] && echo "$out" | grep -q "cockpit size:      detected by the daemon (removed $DS)" && res "I other Audi (AUG35): no default size, daemon detects" PASS || { res "I AUG35 no default size" FAIL; cat $DS; echo "$out" | grep 'cockpit size'; }
# the runs above had no settings.txt, so box and head-up display were on by
# default; switch them off again for the single-file tests below
frun >/dev/null
HF=/mnt/app/eso/bin/apps/cluster/hud_feed
out=$(frun)
echo "$out" | grep -q 'hud arrows:        OFF (trial; hud_navigation=1 in settings.txt' && [[ ! -f $HF ]] && res "I no hud_arrows.txt: head-up trial off" PASS || res "I no hud_arrows.txt" FAIL
: > "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; out=$(frun)
[[ "$(cat $HF 2>/dev/null)" == 1 ]] && echo "$out" | grep -q 'hud arrows:        ON, level 1' && res "I empty hud_arrows.txt installs hud_feed with level 1" PASS || { res "I hud_arrows.txt installs hud_feed" FAIL; cat $HF; }
grep -q "add $HF" "$MOD_PATH/Backup/manifest.txt" && res "I hud_feed recorded as add" PASS || res "I hud_feed recorded as add" FAIL
out=$(frun); echo "$out" | grep -q "skip identical:    $HF" && res "I unchanged hud level is not rewritten" PASS || res "I unchanged hud level" FAIL
printf '2\r\nside streets too\n' > "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; out=$(frun)
[[ "$(cat $HF 2>/dev/null)" == 2 ]] && echo "$out" | grep -q 'hud arrows:        ON, level 2' && res "I hud_arrows.txt starting with 2 sets level 2 (CR ignored)" PASS || { res "I hud level 2" FAIL; cat $HF; }
printf 'yes; rm -rf /\n' > "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; out=$(frun)
[[ "$(cat $HF 2>/dev/null)" == 1 ]] && res "I any other hud_arrows.txt content means level 1" PASS || { res "I hud level from other content" FAIL; cat $HF; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; out=$(frun)
[[ ! -f $HF ]] && echo "$out" | grep -q "hud arrows:        OFF (removed $HF)" && res "I hud_feed removed when hud_arrows.txt is gone" PASS || res "I hud_feed removed" FAIL
: > "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; frun >/dev/null; rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $HF ]] && res "I uninstall removes hud_feed without a manifest" PASS || res "I uninstall removes hud_feed" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt" "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" /tmp/gal_preload.log
echo "=== J: review fixes (stub kept without audi/, weak comparator + mtime)"
setup MH2p_ER_AUG35_P2873 aa aa ""; run >/dev/null; [[ -f $STUB ]] || res "J precondition stub installed" FAIL
rm -rf "$MOD_PATH/audi"; out=$(run)
[[ -f $STUB ]] && echo "$out" | grep -q 'stand-in class:    kept' && res "J stub kept when the card has no audi/ folder" PASS || res "J stub kept without audi/" FAIL
setup MH2p_ER_AUG35_P2873 aa aa ""; run >/dev/null
# same-size edit on the card (2000 -> 3000): must be installed
sed -i 's/"heartbeatInterval": 2000/"heartbeatInterval": 3000/' "$MOD_PATH/cluster_config.json"; out=$(run)
grep -q '"heartbeatInterval": 3000' /mnt/app/eso/bin/apps/cluster/cluster_config.json && echo "$out" | grep -q 'backup target:     /mnt/app/eso/bin/apps/cluster/cluster_config.json' && res "J same-size config edit installed (not skipped)" PASS || res "J same-size config edit installed" FAIL
# same-size, same-counts binary with a new mtime: must be installed
printf 'payload cluster\n' > "$MOD_PATH/aa_only/cluster"; run >/dev/null; printf 'payloae cluster\n' > "$MOD_PATH/aa_only/cluster"; out=$(run)
[[ "$(cat /mnt/app/eso/bin/apps/cluster/cluster)" == "payloae cluster" ]] && res "J same-size same-counts binary installed" PASS || { res "J same-size binary installed" FAIL; echo "$out" | grep cluster/cluster; }
# unchanged file: still skipped on the next run
out=$(run); echo "$out" | grep -q 'skip identical:    /mnt/app/eso/bin/apps/cluster/cluster$' && res "J unchanged file still skipped" PASS || res "J unchanged file still skipped" FAIL
# backup verification still passes with cp -p copies
printf 'payloaf cluster\n' > "$MOD_PATH/aa_only/cluster"; out=$(run); echo "$out" | grep -q 'ERROR: backup verify' && res "J backup verify ok with mtime rule" FAIL || res "J backup verify ok with mtime rule" PASS
echo "=== K: signature check ignores the mod's own jars"
rm -rf "$SCR/refk" && mkdir -p "$SCR/refk/Update/audi" && cp "$REPO/modkit/Mods/ClusterIntegration/Update/audi/ClusterIntegration_StorageMountHandler_stub.jar" "$SCR/refk/Update/audi/" && mkjar "$SCR/refk/lsd.jar" 0 $AA.class
out=$(JAVA_TOOL_OPTIONS= bash "$REPO/modkit/check_hmi_signatures.sh" "$SCR/zip34/Mods/ClusterIntegration/Update/ClusterIntegration_v0034_beta2_candidate_90d0b76.jar" "$SCR/refk" 2>&1)
echo "$out" | grep -q '^ABSENT' && res "K stub jar on the card is not counted as stock" PASS || { res "K stub jar not counted" FAIL; echo "$out" | head -3; }
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" "$SCR/refk" /tmp/gal_preload.log
echo "=== L: fresh Audi install without the stand-in jar aborts; jxe-only hit treated as unknown; UNKNOWN verdict"
setup MH2p_ER_AUG35_P2873 aa aa ""; rm -rf "$MOD_PATH/audi"; out=$(run); rc=$?
[[ $rc == 4 && ! -f /mnt/app/eso/bin/apps/gal.real && -z "$(ls /mnt/app/eso/hmi/lsd/jars | grep ClusterIntegration)" ]] && echo "$out" | grep -q 'no stand-in is installed on this unit. Aborting' && res "L abort before any change without stand-in source" PASS || res "L abort without stand-in source" "FAIL (rc=$rc)"
setup MH2p_ER_AUG35_P2873 aa aa+sm ""; out=$(run)
if echo "$out" | grep -q 'binary search:     grep'; then
  echo "$out" | grep -q 'only /ifs/lsd.jxe matched' && [[ -f $STUB ]] && res "L jxe-only hit with lsd.jar lacking the class -> unknown, stub kept" PASS || { res "L jxe-only hit -> unknown" FAIL; echo "$out" | grep -E 'hmi class|stand-in'; }
else
  res "L jxe-only hit -> unknown" "n/a (no grep search on this toolset)"
fi
rm -rf "$SCR/refl" && mkdir -p "$SCR/refl" && mkjar "$SCR/refl/plugin.jar" 0 de/audi/plugins/x/P.class
out=$(JAVA_TOOL_OPTIONS= bash "$REPO/modkit/check_hmi_signatures.sh" "$SCR/zip34/Mods/ClusterIntegration/Update/ClusterIntegration_v0034_beta2_candidate_90d0b76.jar" "$SCR/refl" 2>&1)
echo "$out" | grep -q '^UNKNOWN' && res "L signature check: UNKNOWN without the stock classes" PASS || { res "L UNKNOWN verdict" FAIL; echo "$out" | head -3; }
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" "$SCR/refl" /tmp/gal_preload.log
echo "=== M: reinstall.sh runs the installer from its own folder"
setup MH2p_ER_AUG35_P2873 aa aa ""; unset MOD_PATH; out=$(cd / && "$M" "$SCR/fakesd/Mods/ClusterIntegration/Update/reinstall.sh" 2>&1); rc=$?
[[ $rc == 0 && -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Navigation.jar ]] && echo "$out" | grep -q 'Backups:' && res "M reinstall.sh installs without MOD_PATH" PASS || res "M reinstall.sh" "FAIL (rc=$rc)"
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" /tmp/gal_preload.log
echo "=== N: FAT-like backup timestamps must not fail verification"
setup MH2p_ER_AUG35_P2873 aa aa ""; printf 'GAL_CLUSTER_LOG=1\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"; run >/dev/null
sed -i 's/"heartbeatInterval": 2000/"heartbeatInterval": 2500/' "$MOD_PATH/cluster_config.json"
printf 'GAL_CLUSTER_LOG=1\nGAL_CLUSTER_INSET_LEFT=480\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"
out=$(run)
echo "$out" | grep -q 'ERROR: backup verify failed' && { res "N no backup verify errors with FAT-like times" FAIL; echo "$out" | grep ERROR; } || res "N no backup verify errors with FAT-like times" PASS
grep -q '"heartbeatInterval": 2500' /mnt/app/eso/bin/apps/cluster/cluster_config.json && res "N changed config installed" PASS || res "N changed config installed" FAIL
grep -q 'GAL_CLUSTER_INSET_LEFT=480' /mnt/app/eso/bin/apps/cluster/gal_env && res "N changed gal_env installed" PASS || res "N changed gal_env installed" FAIL
out=$(run); echo "$out" | grep -q 'skip identical:    /mnt/app/eso/bin/apps/cluster/gal_env' && res "N unchanged gal_env skipped by content" PASS || res "N unchanged gal_env skipped" FAIL
ls "$MOD_PATH/Backup" | grep -q 'cluster_config.json.backup' && res "N backup of the replaced config exists" PASS || res "N backup exists" FAIL
echo "=== P: a same-length edit of a staged text file is a change"
setup MH2p_ER_AUG35_P2711 aa aa "enable_carplay_altscreen.txt"
printf 'GAL_CLUSTER_INSET_LEFT=480\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"
printf 'large=500,155,940,360\n' > "$SCR/fakesd/Mods/ClusterIntegration/altscreen_conf.txt"
run >/dev/null
printf 'GAL_CLUSTER_INSET_LEFT=490\n' > "$SCR/fakesd/Mods/ClusterIntegration/gal_env.txt"
printf 'large=500,155,940,390\r\n' > "$SCR/fakesd/Mods/ClusterIntegration/altscreen_conf.txt"
out=$(run)
grep -q 'GAL_CLUSTER_INSET_LEFT=490' /mnt/app/eso/bin/apps/cluster/gal_env && res "P gal_env: 480 -> 490 installed" PASS || res "P gal_env: 480 -> 490 installed" FAIL
[[ "$(cat /mnt/app/eso/bin/apps/cluster/altscreen.conf 2>/dev/null)" == 'large=500,155,940,390' ]] && res "P altscreen.conf: 360 -> 390 installed" PASS || res "P altscreen.conf: 360 -> 390 installed" FAIL
out=$(run)
echo "$out" | grep -q 'skip identical:    /mnt/app/eso/bin/apps/cluster/gal_env' && echo "$out" | grep -q 'skip identical:    /mnt/app/eso/bin/apps/cluster/altscreen.conf' && res "P unchanged files skipped on the next run" PASS || res "P unchanged files skipped on the next run" FAIL
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" /tmp/gal_preload.log
echo "=== Q: navigation box (nav_box.txt): dog.so and one more dependency in the navigation's libwatchdog.so"
NV=/mnt/app/navigation; AC=/mnt/app/eso/bin/apps/cluster; NB="$SCR/fakesd/Mods/ClusterIntegration/nav_box.txt"
PY="$(command -v python3)"; RABS="$(cd "$REPO" && pwd)"
navsetup() { # $1 release  $2 spare slots  $3 size of the navigation program
  setup "$1" aa aa ""; mkdir -p $NV; "$PY" "$RABS/modkit/test/fake_watchdog.py" $NV/libwatchdog.so "$2"; chmod 755 $NV/libwatchdog.so
  "$PY" -c 'import sys; open(sys.argv[1], "wb").truncate(int(sys.argv[2]))' $NV/navStartup "$3"; cp $NV/libwatchdog.so "$SCR/wd.orig"
}
standin() { printf '#!/bin/sh\nexec %s %s/src/navhook/add_needed.py "$@"\n' "$PY" "$RABS" > "$MOD_PATH/navhook/addneeded"; }
broken() { printf '#!/bin/sh\nexit 126\n' > "$MOD_PATH/navhook/addneeded"; }
needs() { "$PY" "$RABS/src/navhook/add_needed.py" check $NV/libwatchdog.so dog.so >/dev/null 2>&1; }
noswitch() { [[ ! -f $AC/komo_feed && ! -f $AC/komo_show && ! -f $AC/komo_hook ]]; }
navsetup MH2p_ER_AUG35_P2711 4 47516812; out=$(frun)
echo "$out" | grep -q 'nav box:           OFF (trial, Audi P2711 and P2873; turn_box=1 in settings.txt' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && noswitch && res "Q no nav_box.txt: off, navigation untouched" PASS || res "Q no nav_box.txt" FAIL
touch "$NB"; out=$(frun)
echo "$out" | grep -q 'nav box:           skipped (the helper navhook/addneeded does not run on this unit; nothing changed)' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && noswitch && res "Q the unit's helper does not run here: skipped, nothing changed" PASS || { res "Q helper does not run" FAIL; echo "$out" | grep 'nav box'; }
standin; out=$(frun)
echo "$out" | grep -q 'nav box:           ON (trial' && needs && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && res "Q installed: dog.so in place and named by libwatchdog.so" PASS || { res "Q installed" FAIL; echo "$out" | grep -E 'nav box|ERROR'; }
cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && cmp -s "$MOD_PATH/Backup/libwatchdog.so.original" "$SCR/wd.orig" && res "Q original kept next to the library and on the card" PASS || res "Q original kept" FAIL
[[ -f $AC/komo_feed && -f $AC/komo_show && -f $AC/komo_hook ]] && res "Q the three switches are set" PASS || res "Q switches set" FAIL
grep -q "replace $NV/libwatchdog.so backup=$MOD_PATH/Backup/libwatchdog.so.original" "$MOD_PATH/Backup/manifest.txt" && grep -q "add $NV/dog.so" "$MOD_PATH/Backup/manifest.txt" && grep -q "add $AC/komo_hook" "$MOD_PATH/Backup/manifest.txt" && res "Q recorded in the manifest" PASS || res "Q manifest" FAIL
[[ "$(ls -l $NV/libwatchdog.so | awk '{print $5}')" == "$(ls -l "$SCR/wd.orig" | awk '{print $5}')" && -x $NV/libwatchdog.so && -x $NV/dog.so ]] && res "Q same size, both readable and executable" PASS || res "Q size and mode" FAIL
ls /tmp/cluster_addneeded.* /tmp/cluster_watchdog.* $NV/*.new >/dev/null 2>&1 && res "Q no work files left" FAIL || res "Q no work files left" PASS
cp $NV/libwatchdog.so "$SCR/wd.patched"; out=$(frun)
echo "$out" | grep -q 'nav box:           libwatchdog.so names dog.so already' && echo "$out" | grep -q "skip identical:    $NV/dog.so" && cmp -s $NV/libwatchdog.so "$SCR/wd.patched" && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && res "Q second run changes nothing" PASS || { res "Q second run" FAIL; echo "$out" | grep -E 'nav box|dog.so'; }
rm -f "$NB"; out=$(frun)
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && noswitch && echo "$out" | grep -q "restore original:  $NV/libwatchdog.so" && res "Q without nav_box.txt: original bytes back, dog.so and switches gone" PASS || { res "Q removed with the file" FAIL; echo "$out" | grep -E 'nav box|restore|dog.so'; }
touch "$NB"; frun >/dev/null; needs || res "Q precondition: installed again" FAIL
rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && noswitch && res "Q uninstall: original bytes back, dog.so and switches gone (no manifest)" PASS || res "Q uninstall" FAIL
frun >/dev/null; needs || res "Q precondition: installed a third time" FAIL
# issue 15: without the helper no copy is put back on the strength of its size (the changed library has the original's size)
broken; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
needs && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && noswitch && echo "$out" | grep -q "nav box:           WARN could not take dog.so out of $NV/libwatchdog.so (the helper navhook/addneeded does not run, and no copy is put back unchecked)" && ! echo "$out" | grep -q 'restore original:  .*libwatchdog' && res "Q uninstall without a working helper: no copy goes back unchecked, dog.so and the kept original stay" PASS || { res "Q uninstall without helper" FAIL; echo "$out" | grep -E 'nav box|restore'; }
[[ $rc == 5 && "$(echo "$out" | awk 'NF { l = $0 } END { print l }')" == "Done, with errors." ]] && echo "$out" | grep -q 'ERROR: uninstall incomplete, the navigation hook is still on the unit' && res "Q the hook that stayed is named at the end of the uninstall, exit 5" PASS || { res "Q hook named at the end (rc=$rc)" FAIL; echo "$out" | tail -4; }
standin; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 ]] && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && res "Q the next uninstall with the helper takes it out: original bytes back, exit 0" PASS || { res "Q next uninstall with the helper (rc=$rc)" FAIL; echo "$out" | grep -E 'nav box|restore'; }
# the helper runs but cannot take the dependency out: a kept copy goes back only when it is this library's original
noremove() { printf '#!/bin/sh\n[ "$1" = remove ] && exit 2\nexec %s %s/src/navhook/add_needed.py "$@"\n' "$PY" "$RABS" > "$MOD_PATH/navhook/addneeded"; }
standin; : > "$NB"; frun >/dev/null; needs || res "Q precondition: installed for the fallback tests" FAIL
cp $NV/libwatchdog.so "$SCR/wd.hooked"; "$PY" -c 'import sys; d = bytearray(open(sys.argv[1], "rb").read()); d[-1] ^= 255; open(sys.argv[2], "wb").write(d)' "$SCR/wd.orig" "$SCR/wd.other"
cp "$SCR/wd.other" $NV/libwatchdog.so.orig; rm -f "$MOD_PATH/Backup"/libwatchdog.so.original*; noremove; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
cmp -s $NV/libwatchdog.so "$SCR/wd.hooked" && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.other" && echo "$out" | grep -q "nav box:           WARN could not take dog.so out of $NV/libwatchdog.so (and no kept copy is this library's original)" && res "Q fallback: a library of the same size that is not this one's original does not go back" PASS || { res "Q fallback, wrong copy of the same size" FAIL; echo "$out" | grep -E 'nav box|restore'; }
cp "$SCR/wd.hooked" $NV/libwatchdog.so.orig; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
cmp -s $NV/libwatchdog.so "$SCR/wd.hooked" && [[ -f $NV/dog.so ]] && res "Q fallback: a kept copy that names dog.so itself does not go back" PASS || { res "Q fallback, hooked copy" FAIL; echo "$out" | grep -E 'nav box|restore'; }
cp "$SCR/wd.orig" $NV/libwatchdog.so.orig; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && echo "$out" | grep -q "restore original:  $NV/libwatchdog.so.orig -> $NV/libwatchdog.so" && res "Q fallback: the proven original goes back, then dog.so goes" PASS || { res "Q fallback, proven original" FAIL; echo "$out" | grep -E 'nav box|restore'; }
# libwatchdog.so is missing: not clean. The kept original goes back before dog.so and the copy are removed
standin; frun >/dev/null; needs || res "Q precondition: installed for the missing-library tests" FAIL
rm -f $NV/libwatchdog.so; broken; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 5 && ! -e $NV/libwatchdog.so ]] && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && cmp -s "$MOD_PATH/Backup/libwatchdog.so.original" "$SCR/wd.orig" && echo "$out" | grep -q "nav box:           WARN $NV/libwatchdog.so is missing and no kept copy of it could be put back (the helper navhook/addneeded does not run); nothing removed" && res "Q library missing, no helper: nothing removed, dog.so and both copies of the original stay" PASS || { res "Q library missing, no helper (rc=$rc)" FAIL; echo "$out" | grep -E 'nav box|restore|remove:.*navigation'; }
standin; cp "$SCR/wd.hooked" $NV/libwatchdog.so.orig; rm -f "$MOD_PATH/Backup"/libwatchdog.so.original*; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
[[ ! -e $NV/libwatchdog.so && -f $NV/dog.so && -f $NV/libwatchdog.so.orig ]] && echo "$out" | grep -q "is missing and no kept copy of it could be put back (none that the helper reads as the original)" && res "Q library missing, the only copy is not an original: nothing put back, nothing removed" PASS || { res "Q library missing, bad copy" FAIL; echo "$out" | grep -E 'nav box|restore'; }
cp "$SCR/wd.orig" $NV/libwatchdog.so.orig; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 ]] && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ -x $NV/libwatchdog.so && ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && echo "$out" | grep -q "restore original:  $NV/libwatchdog.so.orig -> $NV/libwatchdog.so" && res "Q library missing: the kept original goes back first, then dog.so and the copy go" PASS || { res "Q library missing, restored (rc=$rc)" FAIL; echo "$out" | grep -E 'nav box|restore'; }
# a library the helper cannot read is left alone, with everything kept
standin; frun >/dev/null; needs || res "Q precondition: installed for the unreadable-library test" FAIL
printf 'not a library\n' > $NV/libwatchdog.so; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
[[ "$(cat $NV/libwatchdog.so)" == "not a library" && -f $NV/dog.so ]] && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && echo "$out" | grep -q "(the helper cannot read this library; it is left as it is)" && res "Q a library the helper cannot read: left as it is, dog.so and the original kept" PASS || { res "Q unreadable library" FAIL; echo "$out" | grep -E 'nav box|restore'; }
cp "$SCR/wd.orig" $NV/libwatchdog.so; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1; [[ ! -f $NV/dog.so ]] || res "Q clean-up after the unreadable-library test" FAIL
rm -f "$SCR/wd.hooked" "$SCR/wd.other"
standin; : > "$NB"; frun >/dev/null; needs || res "Q precondition: installed a fourth time" FAIL
broken; rm -f $NV/libwatchdog.so.orig "$MOD_PATH/Backup"/libwatchdog.so.original*; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
needs && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && noswitch && echo "$out" | grep -q "nav box:           WARN could not take dog.so out of $NV/libwatchdog.so" && res "Q no helper and no copy: dog.so stays with the library that needs it, switches gone" PASS || { res "Q dog.so stays" FAIL; echo "$out" | grep -E 'nav box|restore'; }
standin; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1)
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && res "Q a later uninstall with a working helper finishes the job" PASS || res "Q later uninstall" FAIL
navsetup MH2p_ER_AUG35_P2711 4 48000000; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           skipped (the navigation program is none of the builds the hook was written for: 48000000 bytes, known are 47516812 47923536' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && noswitch && res "Q another navigation build: skipped, nothing changed" PASS || { res "Q another build" FAIL; echo "$out" | grep 'nav box'; }
navsetup MH2p_ER_AUG35_P2711 0 47516812; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           skipped (libwatchdog.so cannot take the dependency: addneeded: no spare slot' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && noswitch && res "Q library without a spare slot: skipped, nothing changed" PASS || { res "Q no spare slot" FAIL; echo "$out" | grep 'nav box'; }
navsetup MH2p_ER_AUG35_P2873 4 47923536; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           ON (trial' && needs && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && cmp -s $NV/libwatchdog.so.orig "$SCR/wd.orig" && [[ -f $AC/komo_feed && -f $AC/komo_show && -f $AC/komo_hook ]] && res "Q P2873 with its navigation build: installed like on P2711" PASS || { res "Q P2873 installed" FAIL; echo "$out" | grep -E 'nav box|ERROR'; }
rm -f "$NB"; out=$(frun)
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && noswitch && res "Q P2873 without nav_box.txt: original bytes back" PASS || { res "Q P2873 removed" FAIL; echo "$out" | grep -E 'nav box|ERROR'; }
navsetup MH2p_ER_AUG35_P2873 4 48000000; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           skipped (the navigation program is none of the builds' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && noswitch && res "Q P2873 with an unknown navigation build: skipped, nothing changed" PASS || { res "Q P2873 unknown build" FAIL; echo "$out" | grep 'nav box'; }
HA="$SCR/fakesd/Mods/ClusterIntegration/hud_arrows.txt"; HF2=/mnt/app/eso/bin/apps/cluster/hud_feed
navsetup MH2p_ER_AUG35_P2711 4 47516812; touch "$HA"; standin; out=$(frun)
echo "$out" | grep -q 'hud scene:         ON (the navigation hook draws the arrow on the head-up display, without the box in the cockpit)' && needs && cmp -s "$MOD_PATH/navhook/dog.so" $NV/dog.so && [[ -f $AC/komo_hook && -f $HF2 && ! -f $AC/komo_feed && ! -f $AC/komo_show ]] && echo "$out" | grep -q 'nav box:           OFF (trial' && res "Q hud_arrows.txt alone: hook and its switch, no box switches" PASS || { res "Q hud_arrows alone" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
touch "$NB"; out=$(frun)
echo "$out" | grep -q 'hud scene:         ON (the navigation hook draws the arrow on the head-up display, with the box in the cockpit)' && echo "$out" | grep -q 'nav box:           ON (trial' && [[ -f $AC/komo_hook && -f $AC/komo_feed && -f $AC/komo_show ]] && needs && res "Q hud_arrows.txt and nav_box.txt: all three switches" PASS || { res "Q hud and box" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
rm -f "$NB"; out=$(frun)
[[ -f $AC/komo_hook && ! -f $AC/komo_feed && ! -f $AC/komo_show ]] && needs && echo "$out" | grep -q "nav box:           removed $AC/komo_show" && res "Q nav_box.txt taken away, hud_arrows.txt stays: box switches go, the hook stays" PASS || { res "Q box off, hud stays" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
touch "$NB"; rm -f "$HA"; out=$(frun)
[[ -f $AC/komo_hook && -f $AC/komo_feed && -f $AC/komo_show && ! -f $HF2 ]] && needs && ! echo "$out" | grep -q 'hud scene' && res "Q hud_arrows.txt taken away, nav_box.txt stays: the box as before, no hud line" PASS || { res "Q hud off, box stays" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
rm -f "$NB"; out=$(frun)
cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig ]] && noswitch && res "Q neither file: original bytes back, everything gone" PASS || { res "Q neither" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
navsetup MH2p_ER_AUG35_P2718 4 47516812; touch "$HA"; standin; out=$(frun)
echo "$out" | grep -q 'hud scene:         OFF (the arrow on the head-up display needs the navigation hook, Audi software P2711 and P2873 only, this is oem=AU sw=2718' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && -f $HF2 ]] && noswitch && res "Q hud_arrows.txt on another Audi software: feed on, no hook, said so" PASS || { res "Q hud on P2718" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
navsetup MH2p_ER_AUG35_P2711 4 48000000; touch "$HA"; standin; out=$(frun)
echo "$out" | grep -q 'hud scene:         OFF (the navigation hook could not be installed' && [[ ! -f $NV/dog.so ]] && noswitch && res "Q hud_arrows.txt with an unknown navigation build: no hook, said so" PASS || { res "Q hud unknown build" FAIL; echo "$out" | grep -E 'nav box|hud|ERROR'; }
rm -f "$HA"
NT="$SCR/fakesd/Mods/ClusterIntegration/nav_box_tabs.txt"; NF="$SCR/fakesd/Mods/ClusterIntegration/nav_flag.txt"
navsetup MH2p_ER_AUG35_P2711 4 47516812; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box tabs:      OFF (turn_box_on_map=1: the box stays over' && echo "$out" | grep -q 'nav flag:          OFF (trial; destination_flag=1 in settings.txt' && [[ ! -f $AC/komo_tab && ! -f $AC/komo_dest ]] && res "Q box without nav_box_tabs.txt and nav_flag.txt: both off, said so" PASS || { res "Q tabs and flag off" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
touch "$NT" "$NF"; out=$(frun)
echo "$out" | grep -q 'nav box tabs:      ON (trial' && echo "$out" | grep -q 'nav flag:          ON (trial' && [[ -f $AC/komo_tab && -f $AC/komo_dest ]] && grep -q "add $AC/komo_tab" "$MOD_PATH/Backup/manifest.txt" && grep -q "add $AC/komo_dest" "$MOD_PATH/Backup/manifest.txt" && res "Q nav_box_tabs.txt and nav_flag.txt with the box: both switches set and recorded" PASS || { res "Q tabs and flag on" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
echo test > $AC/komo_dest; out=$(frun)
[[ "$(cat $AC/komo_dest)" == test ]] && echo "$out" | grep -q 'nav flag:          ON (trial' && res "Q a switch that is there keeps its content" PASS || res "Q switch content kept" FAIL
rm -f "$NB"; touch "$HA"; out=$(frun)
[[ ! -f $AC/komo_tab && -f $AC/komo_dest ]] && echo "$out" | grep -q "nav box tabs:      removed $AC/komo_tab" && echo "$out" | grep -q 'nav box tabs:      ignored (turn_box_on_map=0 needs the box in the cockpit' && echo "$out" | grep -q 'nav flag:          ON (trial' && res "Q head-up display without the box: the flag stays, the tab switch goes and is called ignored" PASS || { res "Q flag with hud only" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
rm -f "$HA"; out=$(frun)
[[ ! -f $AC/komo_tab && ! -f $AC/komo_dest ]] && echo "$out" | grep -q "nav flag:          removed $AC/komo_dest" && echo "$out" | grep -q 'nav flag:          ignored (destination_flag needs the navigation hook' && res "Q neither box nor head-up display: the flag switch goes and is called ignored" PASS || { res "Q flag without hook" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
touch "$NB"; frun >/dev/null; rm -f "$NT" "$NF"; out=$(frun)
[[ ! -f $AC/komo_tab && ! -f $AC/komo_dest && -f $AC/komo_show ]] && echo "$out" | grep -q "nav box tabs:      removed $AC/komo_tab" && echo "$out" | grep -q "nav flag:          removed $AC/komo_dest" && res "Q the two files taken away: switches removed, the box stays" PASS || { res "Q tabs and flag removed" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
touch "$NT" "$NF"; frun >/dev/null; [[ -f $AC/komo_tab && -f $AC/komo_dest ]] || res "Q precondition: tab and flag switches set again" FAIL
rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $AC/komo_tab && ! -f $AC/komo_dest ]] && noswitch && res "Q uninstall removes the tab and flag switches (no manifest)" PASS || res "Q uninstall tab and flag" FAIL
navsetup MH2p_ER_AUG35_P2718 4 47516812; touch "$NB" "$NT" "$NF"; standin; out=$(frun)
echo "$out" | grep -q 'nav box tabs:      ignored' && echo "$out" | grep -q 'nav flag:          ignored' && [[ ! -f $AC/komo_tab && ! -f $AC/komo_dest ]] && res "Q another Audi software: tab and flag files ignored" PASS || { res "Q tabs and flag on P2718" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
rm -f "$NT" "$NF"
navsetup MH2p_ER_AUG35_P2718 4 47516812; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           ignored (turn_box works on Audi software P2711 and P2873 only, this is oem=AU sw=2718)' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so ]] && noswitch && res "Q another Audi software (P2718): ignored, nothing changed" PASS || { res "Q P2718 ignored" FAIL; echo "$out" | grep 'nav box'; }
setup MH2p_ER_AUG35_P2711 aa aa "nav_box.txt"; standin; out=$(frun)
echo "$out" | grep -q "nav box:           skipped (no navigation under $NV)" && res "Q no navigation folder: skipped" PASS || { res "Q no navigation folder" FAIL; echo "$out" | grep 'nav box'; }
# The Asian firmware (issue 23): ALPINE's navigation, no libwatchdog.so; blog.so goes into lib/ and is one
# more dependency of lib/liblog.so, the build is told by the size of lib/navi_hmi_t.so.
LL=$NV/lib/liblog.so
asetup() { # $1 spare slots  $2 size of navi_hmi_t.so
  setup MH2p_AS_AUG35_P2873 aa aa ""; mkdir -p $NV/lib; "$PY" "$RABS/modkit/test/fake_watchdog.py" $LL "$1" liblog.so; chmod 755 $LL
  "$PY" -c 'import sys; open(sys.argv[1], "wb").truncate(int(sys.argv[2]))' $NV/lib/navi_hmi_t.so "$2"; printf '#! /bin/ksh\n' > $NV/navStartup; cp $LL "$SCR/ll.orig"
}
aneeds() { "$PY" "$RABS/src/navhook/add_needed.py" check $LL blog.so >/dev/null 2>&1; }
asetup 4 2690244; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           ON (trial' && aneeds && cmp -s "$MOD_PATH/navhook/blog.so" $NV/lib/blog.so && [[ -f $AC/komo_feed && -f $AC/komo_show && -f $AC/komo_hook && ! -f $NV/dog.so && ! -f $NV/libwatchdog.so ]] && res "Q AS firmware: blog.so in lib/ and named by liblog.so, switches set" PASS || { res "Q AS installed" FAIL; echo "$out" | grep -E 'nav box|ERROR'; }
cmp -s $LL.orig "$SCR/ll.orig" && cmp -s "$MOD_PATH/Backup/liblog.so.original" "$SCR/ll.orig" && grep -q "replace $LL backup=$MOD_PATH/Backup/liblog.so.original" "$MOD_PATH/Backup/manifest.txt" && grep -q "add $NV/lib/blog.so" "$MOD_PATH/Backup/manifest.txt" && res "Q AS: original kept next to the library and on the card, recorded" PASS || res "Q AS original kept" FAIL
[[ "$(ls -l $LL | awk '{print $5}')" == "$(ls -l "$SCR/ll.orig" | awk '{print $5}')" && -x $LL && -x $NV/lib/blog.so ]] && res "Q AS: same size, both readable and executable" PASS || res "Q AS size and mode" FAIL
cp $LL "$SCR/ll.patched"; out=$(frun)
echo "$out" | grep -q 'nav box:           liblog.so names blog.so already' && cmp -s $LL "$SCR/ll.patched" && res "Q AS: second run changes nothing" PASS || { res "Q AS second run" FAIL; echo "$out" | grep -E 'nav box|blog'; }
rm -f "$NB"; out=$(frun)
cmp -s $LL "$SCR/ll.orig" && [[ ! -f $NV/lib/blog.so && ! -f $LL.orig ]] && noswitch && echo "$out" | grep -q "restore original:  $LL" && res "Q AS without nav_box.txt: original bytes back, blog.so and switches gone" PASS || { res "Q AS removed" FAIL; echo "$out" | grep -E 'nav box|restore|blog'; }
touch "$NB"; frun >/dev/null; rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
cmp -s $LL "$SCR/ll.orig" && [[ ! -f $NV/lib/blog.so && ! -f $LL.orig ]] && noswitch && res "Q AS uninstall: original bytes back, blog.so and switches gone" PASS || res "Q AS uninstall" FAIL
# liblog.so missing: the checks of issue 15 with the names of the AS variant. Without the helper nothing is
# removed; with it the kept original goes back first, then blog.so and the copy go.
standin; touch "$NB"; frun >/dev/null; aneeds || res "Q precondition: AS installed for the missing-library tests" FAIL
rm -f $LL; broken; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 5 && ! -e $LL && -f $NV/lib/blog.so ]] && cmp -s $LL.orig "$SCR/ll.orig" && echo "$out" | grep -q "nav box:           WARN $LL is missing and no kept copy of it could be put back (the helper navhook/addneeded does not run); nothing removed: $NV/lib/blog.so, $LL.orig and Backup/liblog.so.original on the card stay" && res "Q AS library missing, no helper: nothing removed, blog.so and the original stay" PASS || { res "Q AS library missing, no helper (rc=$rc)" FAIL; echo "$out" | grep -E 'nav box|restore'; }
standin; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 && -x $LL && ! -f $NV/lib/blog.so && ! -f $LL.orig ]] && cmp -s $LL "$SCR/ll.orig" && echo "$out" | grep -q "restore original:  $LL.orig -> $LL" && res "Q AS library missing: the kept original goes back first, then blog.so and the copy go" PASS || { res "Q AS library missing, restored (rc=$rc)" FAIL; echo "$out" | grep -E 'nav box|restore'; }
asetup 4 2690000; touch "$NB"; standin; out=$(frun)
echo "$out" | grep -q 'nav box:           skipped (the navigation program is none of the builds the hook was written for: 2690000 bytes, known are 2690244' && cmp -s $LL "$SCR/ll.orig" && [[ ! -f $NV/lib/blog.so ]] && noswitch && res "Q AS with another navi_hmi_t.so: skipped, nothing changed" PASS || { res "Q AS another build" FAIL; echo "$out" | grep 'nav box'; }
# The turn animation on the Asian firmware: ALPINE's box format in the renderer (turn_anim.sh), the box window
# renamed by blog.so; only with the box and the navigation build blog.so knows (BoxAsTest, 2026-12-15).
TA=$AC/turn_anim; SFA="$SCR/fakesd/Mods/ClusterIntegration/settings.txt"
asetup 4 2690244; touch "$NB"; standin; out=$(frun)
[[ "$(cat $TA 2>/dev/null)" == 300 && -x $AC/maneuver_render && -x $AC/turn_anim.sh && -f $AC/komo_rename && -f $NV/lib/blog.so ]] && echo "$out" | grep -q 'turn animation:    ON from 300 m (trial, Asian firmware: in the cockpit box, not on the head-up display' && echo "$out" | grep -q "window names:      ON (trial; ALPINE's box window is named A20" && res "Q AS: the turn animation is on with the box, ALPINE's window renamed" PASS || { res "Q AS turn animation" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names|nav box'; }
touch "$HA"; out=$(frun)
echo "$out" | grep -q 'hud scene:         not yet on the Asian firmware (the hook blog.so handles the cockpit box only' && ! echo "$out" | grep -q 'hud scene:         ON' && res "Q AS with hud_arrows.txt: no head-up display arrow promised" PASS || { res "Q AS hud scene line" FAIL; echo "$out" | grep 'hud scene'; }
rm -f "$NB"; out=$(frun)
[[ ! -f $TA && ! -f $AC/maneuver_render && ! -f $AC/komo_rename ]] && echo "$out" | grep -q 'turn animation:    OFF (Asian firmware: the animation is shown in the cockpit box only, and turn_box=0)' && res "Q AS without the box: no turn animation, said so" PASS || { res "Q AS animation without the box" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names'; }
rm -f "$HA"
asetup 4 2690000; touch "$NB"; standin; out=$(frun)
[[ ! -f $TA && ! -f $AC/maneuver_render && ! -f $AC/komo_rename ]] && echo "$out" | grep -q 'turn animation:    OFF (Asian firmware: the navigation is not the build the hook was written for, 2690000 bytes)' && res "Q AS with another navi_hmi_t.so: no turn animation, said so" PASS || { res "Q AS animation, another build" FAIL; echo "$out" | grep 'turn animation'; }
printf 'turn_box=1
turn_animation=1
' > "$SFA"; out=$(run)
[[ ! -f $TA ]] && echo "$out" | grep -q 'turn animation:    ignored (Asian firmware: the navigation is not the build the hook was written for, 2690000 bytes)' && res "Q AS, turn_animation=1 with another build: ignored" PASS || { res "Q AS animation asked, another build" FAIL; echo "$out" | grep 'turn animation'; }
asetup 4 2690244; standin; printf 'turn_animation=0
' > "$SFA"; out=$(run)
[[ ! -f $TA && ! -f $AC/maneuver_render && ! -f $AC/komo_rename && -f $NV/lib/blog.so ]] && echo "$out" | grep -q 'turn animation:    OFF (turn_animation=0 in settings.txt)' && res "Q AS turn_animation=0: the box stays, no animation, no rename" PASS || { res "Q AS turn_animation=0" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names'; }
rm -f "$SCR/ll.orig" "$SCR/ll.patched"
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" "$SCR/wd.orig" "$SCR/wd.patched" /tmp/gal_preload.log
echo "=== S: settings.txt: one file for the switches and the CarPlay map; the single files count where it is silent"
SD="$SCR/fakesd/Mods/ClusterIntegration"; SF="$SD/settings.txt"; SC=$AC/altscreen.conf; DS=$AC/daemon_size
navsetup MH2p_ER_AUG35_P2711 4 47516812; standin; out=$(run)
echo "$out" | grep -q 'settings:          no settings.txt on the card, the single files count' && res "S no settings.txt: said so, the single files count" PASS || res "S no settings.txt" FAIL
echo "$out" | grep -q 'settings:          in effect: turn_box=1 turn_box_on_map=0 hud_navigation=1 destination_flag=1 (on by default on Audi P2711 and P2873: 1)' && echo "$out" | grep -q 'nav box:           ON (trial' && echo "$out" | grep -q 'nav box tabs:      ON (trial' && echo "$out" | grep -q 'nav flag:          ON (trial' && echo "$out" | grep -q 'hud scene:         ON' && [[ -f $NV/dog.so && -f $AC/komo_show && -f $AC/komo_tab && -f $AC/komo_dest && "$(cat $HF2 2>/dev/null)" == 1 ]] && res "S nothing on the card, P2711: box in the tabs without the phone's map, head-up display and flag on" PASS || { res "S defaults on P2711" FAIL; echo "$out" | grep -E 'settings:|nav box|nav flag|hud'; ls $AC; }
printf 'turn_box_on_map=1\n' > "$SF"; out=$(run)
[[ -f $AC/komo_show && ! -f $AC/komo_tab && -f $AC/komo_dest ]] && echo "$out" | grep -q 'nav box tabs:      OFF (turn_box_on_map=1: the box stays over' && res "S turn_box_on_map=1 alone: the box in every tab, the rest stays on" PASS || { res "S turn_box_on_map=1" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
printf 'turn_box=0\nhud_navigation=0\ndestination_flag=0\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'settings:          in effect: turn_box=0 turn_box_on_map=0 hud_navigation=0 destination_flag=0 ' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $NV/libwatchdog.so.orig && ! -f $HF2 && ! -f $AC/komo_tab && ! -f $AC/komo_dest ]] && noswitch && res "S the three lines set to 0: hook out, navigation's original bytes back, switches gone" PASS || { res "S defaults switched off" FAIL; echo "$out" | grep -E 'settings:|nav box|nav flag|hud|restore'; ls $AC $NV; }
rm -f "$SF"
navsetup MH2p_ER_AUG35_P2873 4 47923536; standin; out=$(run)
echo "$out" | grep -q 'nav box:           ON (trial' && [[ -f $NV/dog.so && -f $AC/komo_show && -f $AC/komo_tab && -f $AC/komo_dest && "$(cat $HF2 2>/dev/null)" == 1 ]] && res "S nothing on the card, P2873: the same defaults" PASS || { res "S defaults on P2873" FAIL; echo "$out" | grep -E 'settings:|nav box|nav flag|hud'; }
navsetup MH2p_ER_AUG35_P2718 4 47516812; standin; out=$(run)
echo "$out" | grep -q 'settings:          in effect: turn_box=0 turn_box_on_map=0 hud_navigation=0 destination_flag=0 (on by default on Audi P2711 and P2873: 0)' && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && [[ ! -f $NV/dog.so && ! -f $HF2 ]] && noswitch && ! echo "$out" | grep -q 'nav box:           ignored' && res "S nothing on the card, another Audi software: all off, navigation untouched" PASS || { res "S defaults on P2718" FAIL; echo "$out" | grep -E 'settings:|nav box|nav flag|hud'; }
navsetup MH2p_ER_AUG35_P2711 4 47516812; standin
rm -f /tmp/settings_pwn
printf '# my car\r\nturn_box = 1   # the box\r\nturn_box_on_map=0\r\nhud_navigation=2\r\ndestination_flag=1\r\ncarplay_map=1\r\nmap_turn_card=0\r\nmap_arrival_line=0\r\nmap_area_large=500,155,940,390\r\nzoom_max=12\r\nturnbox=1\r\nhud_navigation=7\r\nPATH=/evil\r\nturn_box=1;touch /tmp/settings_pwn\r\nmap_ports=$(touch /tmp/settings_pwn)\r\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'settings:          settings.txt: turn_box=1 turn_box_on_map=0 hud_navigation=2 destination_flag=1 carplay_map=1 map_turn_card=0 map_arrival_line=0 map_area_large=500,155,940,390 zoom_max=12$' && res "S settings.txt read: CR, blanks and comments dropped, the keys listed" PASS || { res "S settings.txt read" FAIL; echo "$out" | grep 'settings:'; }
[[ $(echo "$out" | grep -c 'settings:          WARN line ignored') -eq 5 ]] && echo "$out" | grep -q 'WARN line ignored (no known key=value): turnbox=1' && echo "$out" | grep -q 'WARN line ignored (no known key=value): hud_navigation=7' && [[ ! -e /tmp/settings_pwn ]] && [[ "$PATH" != /evil ]] && res "S unknown keys and bad values are named and ignored, nothing is run" PASS || { res "S bad lines" FAIL; echo "$out" | grep 'settings:'; ls -la /tmp/settings_pwn 2>&1; }
echo "$out" | grep -q 'nav box:           ON (trial' && echo "$out" | grep -q 'nav box tabs:      ON (trial' && echo "$out" | grep -q 'nav flag:          ON (trial' && [[ -f $AC/komo_show && -f $AC/komo_tab && -f $AC/komo_dest && -f $NV/dog.so ]] && res "S turn_box, turn_box_on_map=0, destination_flag: box, tab switch and flag set" PASS || { res "S box, tabs, flag from settings.txt" FAIL; echo "$out" | grep -E 'nav box|nav flag'; }
[[ "$(cat $HF2 2>/dev/null)" == 2 ]] && echo "$out" | grep -q 'hud arrows:        ON, level 2' && echo "$out" | grep -q 'hud scene:         ON' && res "S hud_navigation=2: head-up display with side streets" PASS || { res "S hud_navigation" FAIL; echo "$out" | grep hud; }
[[ -f $AC/altscreen.so ]] && echo "$out" | grep -q 'carplay altscreen: ON' && res "S carplay_map=1: the map hook is installed without enable_carplay_altscreen.txt" PASS || { res "S carplay_map" FAIL; echo "$out" | grep 'carplay'; }
[[ -f $AC/carplay_turns ]] && echo "$out" | grep -q 'carplay turns:     ON' && res "S CarPlay turn data comes with the box, without a line of its own" PASS || { res "S carplay turns follow the box" FAIL; echo "$out" | grep 'carplay turns'; }
[[ "$(cat $SC 2>/dev/null)" == $'turncard=0\neta=0\nlarge=500,155,940,390\nzoom_max=12' ]] && res "S map_ and zoom_ keys become altscreen.conf under the hook's names" PASS || { res "S map keys" FAIL; cat $SC; }
out=$(run); echo "$out" | grep -q "skip identical:    $SC" && echo "$out" | grep -q "skip identical:    $HF2" && res "S a second run changes nothing" PASS || { res "S second run" FAIL; echo "$out" | grep -E 'altscreen conf|skip identical'; }
printf 'large=1,2,3,4\nphys=300,100\n' > "$SD/altscreen_conf.txt"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == $'large=500,155,940,390\nphys=300,100\nturncard=0\neta=0\nzoom_max=12' ]] && res "S altscreen_conf.txt and settings.txt together: one line per key, settings.txt wins" PASS || { res "S conf merge" FAIL; cat $SC; }
printf 'map_max_fps=30\r\nmap_max_fps=fast\r\n' >> "$SF"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == $'large=500,155,940,390\nphys=300,100\nturncard=0\neta=0\nzoom_max=12\nmax_fps=30' ]] && echo "$out" | grep -q 'WARN line ignored (no known key=value): map_max_fps=fast' && res "S map_max_fps becomes max_fps in altscreen.conf, a word as value is named and ignored" PASS || { res "S map_max_fps" FAIL; cat $SC; echo "$out" | grep 'settings:'; }
# issue #38: the view change's animation time and adjacent view reach altscreen.conf (the defaults are the hook's)
printf 'carplay_map=1\nmap_view_anim_ms=250\nmap_view_adjacent=1\n' > "$SF"; rm -f "$SD/altscreen_conf.txt"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == $'view_anim_ms=250\nview_adjacent=1' ]] && echo "$out" | grep -q 'settings:          settings.txt: carplay_map=1 map_view_anim_ms=250 map_view_adjacent=1$' && ! echo "$out" | grep -q 'WARN line ignored' && res "S map_view_anim_ms and map_view_adjacent become view_anim_ms and view_adjacent" PASS || { res "S view change keys" FAIL; cat $SC; echo "$out" | grep -E 'settings:|altscreen conf'; }
printf 'view_anim_ms=500\nview_adjacent=0\nkeyframe_ms=4000\n' > "$SD/altscreen_conf.txt"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == $'view_anim_ms=250\nview_adjacent=1\nkeyframe_ms=4000' ]] && ! echo "$out" | grep -q 'WARN altscreen_conf.txt has lines' && res "S view_anim_ms and view_adjacent in altscreen_conf.txt are known keys, settings.txt wins" PASS || { res "S view change keys in altscreen_conf.txt" FAIL; cat $SC; echo "$out" | grep 'altscreen conf'; }
printf 'carplay_map=1\nmap_view_anim_ms=slow\nmap_view_adjacent=yes\nzoom_max=12\n' > "$SF"; rm -f "$SD/altscreen_conf.txt"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == 'zoom_max=12' ]] && [[ $(echo "$out" | grep -c 'settings:          WARN line ignored') -eq 2 ]] && echo "$out" | grep -q 'WARN line ignored (no known key=value): map_view_anim_ms=slow' && res "S a view change key without a number is named and ignored" PASS || { res "S bad view change values" FAIL; cat $SC 2>/dev/null; echo "$out" | grep -E 'settings:|altscreen conf'; }
# the zoom is not remembered unless the card asks for it (the hook's default since beta 8)
printf 'carplay_map=1\nzoom_restore=1\n' > "$SF"; out=$(run)
[[ "$(cat $SC 2>/dev/null)" == 'zoom_restore=1' ]] && echo "$out" | grep -q 'settings:          settings.txt: carplay_map=1 zoom_restore=1$' && res "S zoom_restore=1 reaches altscreen.conf" PASS || { res "S zoom_restore" FAIL; cat $SC 2>/dev/null; echo "$out" | grep -E 'settings:|altscreen conf'; }
rm -f "$SD/altscreen_conf.txt"; printf 'turn_box=1\nturn_box_on_map=1\ndestination_flag=0\nhud_navigation=0\ncarplay_map=1\ncarplay_turns=0\n' > "$SF"; out=$(run)
[[ ! -f $SC ]] && echo "$out" | grep -q 'altscreen conf:    settings.txt has no setting, removed' && res "S settings.txt without a map key: altscreen.conf removed, defaults again" PASS || { res "S conf removed" FAIL; echo "$out" | grep 'altscreen conf'; }
[[ ! -f $AC/carplay_turns && ! -f $AC/komo_tab && ! -f $AC/komo_dest && ! -f $HF2 && -f $AC/komo_show ]] && res "S lines set to 0: flag, tab switch, head-up display go, carplay_turns=0 overrules, the box stays" PASS || { res "S lines taken out" FAIL; ls $AC; }
touch "$SD/nav_box.txt" "$SD/nav_box_tabs.txt" "$SD/nav_flag.txt" "$SD/hud_arrows.txt" "$SD/enable_carplay_altscreen.txt" "$SD/carplay_turns.txt" "$SD/daemon_log.txt"; printf '1920x722\n' > "$SD/cockpit_size.txt"
printf '# nothing set\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'settings:          settings.txt: no setting' && [[ -f $AC/komo_show && -f $AC/komo_tab && -f $AC/komo_dest && -f $AC/carplay_turns && -f $AC/altscreen.so && -f $AC/daemon_verbose ]] && [[ "$(cat $HF2)" == 1 && "$(cat $DS)" == 'xres=1920 yres=722' ]] && res "S an empty settings.txt: every single file counts as before" PASS || { res "S single files count" FAIL; ls $AC; }
printf 'turn_box_on_map=1\ndestination_flag=0\nhud_navigation=0\ndaemon_log=0\ncockpit_size=auto\n' > "$SF"; out=$(run)
[[ -f $AC/komo_show && ! -f $AC/komo_tab && ! -f $AC/komo_dest && ! -f $HF2 && ! -f $AC/daemon_verbose && ! -f $DS && -f $AC/altscreen.so ]] && res "S settings.txt wins over the single files, key by key" PASS || { res "S settings.txt wins" FAIL; ls $AC; echo "$out" | grep -E 'nav box|nav flag|hud|daemon log|cockpit size'; }
printf 'turn_box=0\ncarplay_map=0\n' > "$SF"; out=$(run)
[[ -f $NV/dog.so && -f $AC/komo_hook && ! -f $AC/komo_show && ! -f $AC/komo_feed && ! -f $AC/altscreen.so && ! -f $AC/carplay_turns ]] && [[ "$(cat $HF2 2>/dev/null)" == 1 ]] && echo "$out" | grep -q 'hud scene:         ON (the navigation hook draws the arrow on the head-up display, without the box' && res "S turn_box=0 and carplay_map=0 with the files on the card: box and map out, the head-up file still counts" PASS || { res "S switches off" FAIL; ls $AC $NV; echo "$out" | grep -E 'nav box|carplay|hud'; }
rm -f "$SD"/nav_box.txt "$SD"/nav_box_tabs.txt "$SD"/nav_flag.txt "$SD"/hud_arrows.txt "$SD"/enable_carplay_altscreen.txt "$SD"/carplay_turns.txt "$SD"/daemon_log.txt "$SD"/cockpit_size.txt
printf 'cockpit_size=1920X722\ndaemon_log=1\n' > "$SF"; out=$(run)
[[ "$(cat $DS 2>/dev/null)" == 'xres=1920 yres=722' && -f $AC/daemon_verbose ]] && echo "$out" | grep -q 'cockpit size:      xres=1920 yres=722 (cockpit_size in settings.txt' && res "S cockpit_size and daemon_log from settings.txt" PASS || { res "S cockpit_size, daemon_log" FAIL; echo "$out" | grep -E 'cockpit size|daemon log'; }
printf 'cockpit_size=32x722\n' > "$SF"; out=$(run)
[[ ! -f $DS ]] && echo "$out" | grep -q 'cockpit size:      WARN cockpit_size=32x722 in settings.txt is out of range' && res "S a cockpit size out of range is refused" PASS || { res "S cockpit size out of range" FAIL; echo "$out" | grep 'cockpit size'; }
TA=$AC/turn_anim
printf 'turn_animation=1\n' > "$SF"; out=$(run)
[[ ! -f $TA && ! -f $AC/maneuver_render ]] && echo "$out" | grep -q 'turn animation:    ignored (no Audi navigation on this unit: /mnt/app/navigation/libarcore.so is missing)' && res "S turn_animation without Audi's libarcore.so: ignored" PASS || { res "S turn_animation without libarcore" FAIL; echo "$out" | grep 'turn animation'; }
: > $NV/libarcore.so; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 300 && -x $AC/maneuver_render && -x $AC/turn_anim.sh && -f $AC/flag_atlas.rgba ]] && echo "$out" | grep -q 'turn animation:    ON from 300 m' && res "S turn_animation=1: renderer, watcher and switch from 300 m installed" PASS || { res "S turn_animation=1" FAIL; ls $AC; echo "$out" | grep 'turn animation'; }
printf 'turn_animation=450\n' > "$SF"; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 450 ]] && echo "$out" | grep -q "skip identical:    $AC/maneuver_render" && res "S turn_animation=450: only the distance changes" PASS || { res "S turn_animation=450" FAIL; echo "$out" | grep -E 'turn animation|maneuver_render'; }
printf 'turn_animation=99999\n' > "$SF"; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 300 ]] && echo "$out" | grep -q 'turn animation:    WARN turn_animation=99999 is not 1 or 20 to 5000 metres, 300 taken' && res "S a distance out of range: 300 m" PASS || { res "S turn_animation out of range" FAIL; echo "$out" | grep 'turn animation'; }
# since beta 6 the turn animation is on without a line, where the box or the head-up display's arrow is
rm -f "$SF"; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 300 && -x $AC/maneuver_render && -f $AC/komo_rename ]] && echo "$out" | grep -q 'turn animation:    ON from 300 m (on by default, turn_animation=0 in settings.txt turns it off' && echo "$out" | grep -q 'window names:      ON' && res "S no settings.txt: the turn animation is on by default, Audi's windows get their other names" PASS || { res "S turn animation by default" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names'; }
printf 'turn_animation_rename=0\n' > "$SF"; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 300 && ! -f $AC/komo_rename ]] && echo "$out" | grep -q 'window names:      OFF (turn_animation_rename=0' && res "S turn_animation_rename=0: the animation stays, Audi's windows keep their names" PASS || { res "S turn_animation_rename=0" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names'; }
printf 'turn_box=0\nhud_navigation=0\n' > "$SF"; out=$(run)
[[ ! -f $TA && ! -f $AC/maneuver_render && ! -f $AC/komo_rename ]] && echo "$out" | grep -q 'turn animation:    OFF (on by default with turn_box or hud_navigation' && res "S box and head-up display off: no turn animation by default" PASS || { res "S turn animation without box and head-up display" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|window names'; }
printf 'turn_box=0\nhud_navigation=1\n' > "$SF"; out=$(run)
[[ "$(cat $TA 2>/dev/null)" == 300 && -x $AC/maneuver_render ]] && res "S head-up display alone: the turn animation is on by default" PASS || { res "S turn animation with the head-up display alone" FAIL; ls $AC; echo "$out" | grep 'turn animation'; }
printf 'turn_animation=0\n' > "$SF"; out=$(run)
[[ ! -f $TA && ! -f $AC/maneuver_render && ! -f $AC/turn_anim.sh && ! -f $AC/flag_atlas.rgba ]] && ls "$MOD_PATH"/Backup/maneuver_render.backup.* >/dev/null 2>&1 && res "S turn_animation=0: switch and files out, the renderer kept in Backup/" PASS || { res "S turn_animation=0" FAIL; ls $AC; echo "$out" | grep -E 'turn animation|remove animation'; }
rm -f $NV/libarcore.so
navsetup MH2p_ER_AUG35_P2718 4 47516812; standin; printf 'turn_box=1\nturn_box_on_map=0\ndestination_flag=1\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'nav box:           ignored (turn_box works on Audi software P2711 and P2873 only' && echo "$out" | grep -q 'carplay turns:     OFF' && noswitch && cmp -s $NV/libwatchdog.so "$SCR/wd.orig" && res "S another Audi software: the box from settings.txt is ignored, nothing changed" PASS || { res "S P2718" FAIL; echo "$out" | grep -E 'nav box|carplay turns'; }
# carplay_park_sensors: its own jar next to the Audi JAR, only on P2711/P2873
PJ=/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_ParkSensors.jar
printf 'carplay_park_sensors=1\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'carplay parking:   ignored (carplay_park_sensors works on Audi software P2711 and P2873 only, this is oem=AU sw=2718)' && [[ ! -f $PJ ]] && res "S carplay_park_sensors on another Audi software: ignored, no jar" PASS || { res "S parking on P2718" FAIL; echo "$out" | grep 'carplay parking'; }
rm -f "$SF"; out=$(run)
echo "$out" | grep -q 'carplay parking:   OFF (works on Audi software P2711 and P2873 only)' && [[ ! -f $PJ ]] && res "S another Audi software without a word: parking rule off, no jar" PASS || { res "S parking default on P2718" FAIL; echo "$out" | grep 'carplay parking'; }
navsetup MH2p_ER_AUG35_P2711 4 47516812; standin; rm -f "$SF"; out=$(run)
echo "$out" | grep -q 'carplay parking:   ON (CarPlay stays beside' && cmp -s $PJ "$MOD_PATH/audi/ClusterIntegration_ParkSensors.jar" && [[ -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Navigation.jar ]] && res "S parking rule on by default on P2711: parking jar installed next to the Audi JAR" PASS || { res "S parking on" FAIL; echo "$out" | grep -E 'carplay parking|remove old jar'; ls /mnt/app/eso/hmi/lsd/jars; }
out=$(run)
[[ -f $PJ ]] && ! echo "$out" | grep -q "remove old jar:    $PJ" && echo "$out" | grep -q "skip identical:    $PJ" && res "S parking jar kept on the next run (not taken for an old jar)" PASS || { res "S parking jar kept" FAIL; echo "$out" | grep -E 'carplay parking|old jar|ParkSensors'; }
printf 'carplay_park_sensors=0\n' > "$SF"; out=$(run)
[[ ! -f $PJ ]] && echo "$out" | grep -q "carplay parking:   removed $PJ" && ls "$MOD_PATH"/Backup/ClusterIntegration_ParkSensors.jar.backup.* >/dev/null 2>&1 && res "S carplay_park_sensors=0: jar removed with a backup" PASS || { res "S parking off removes" FAIL; echo "$out" | grep 'carplay parking'; }
out=$(run)
[[ ! -f $PJ ]] && echo "$out" | grep -q "carplay parking:   OFF (carplay_park_sensors=0; Audi's rule" && res "S carplay_park_sensors=0 on the next run: said so, no jar" PASS || { res "S parking off said" FAIL; echo "$out" | grep 'carplay parking'; }
rm -f "$SF"; touch "$SD/park_sensors.txt"; out=$(run)
[[ -f $PJ ]] && echo "$out" | grep -q 'carplay parking:   ON (CarPlay stays beside' && res "S park_sensors.txt on the card counts like the key" PASS || { res "S park_sensors.txt" FAIL; echo "$out" | grep 'carplay parking'; }
mv "$MOD_PATH/audi/ClusterIntegration_ParkSensors.jar" "$SCR/pj.keep"; out=$(run)
[[ ! -f $PJ ]] && echo "$out" | grep -q 'carplay parking:   ignored (ClusterIntegration_ParkSensors.jar is not on the card)' && echo "$out" | grep -q "carplay parking:   removed $PJ" && res "S jar missing on the card: rule ignored, installed jar removed" PASS || { res "S parking jar missing on card" FAIL; echo "$out" | grep 'carplay parking'; }
mv "$SCR/pj.keep" "$MOD_PATH/audi/ClusterIntegration_ParkSensors.jar"; out=$(run); [[ -f $PJ ]] || res "S precondition: parking jar back" FAIL
# park_auto_camera: a marker next to the daemon, only with the parking jar
AM=/mnt/app/eso/bin/apps/cluster/park_auto_camera
[[ ! -f $AM ]] && echo "$out" | grep -q 'park camera:       OFF (park_auto_camera=1 brings the camera' && res "S automatic camera off by default: said so, no marker" PASS || { res "S automatic camera default" FAIL; echo "$out" | grep 'park camera'; }
printf 'park_auto_camera=1\n' > "$SF"; out=$(run)
[[ -f $AM && -f $PJ ]] && echo "$out" | grep -q 'park camera:       ON (camera instead' && res "S park_auto_camera=1 (park_sensors.txt on the card): marker installed" PASS || { res "S park_auto_camera=1" FAIL; echo "$out" | grep 'park camera'; }
out=$(run)
[[ -f $AM ]] && echo "$out" | grep -q 'park camera:       ON (camera instead' && res "S automatic camera kept on the next run" PASS || { res "S automatic camera next run" FAIL; echo "$out" | grep 'park camera'; }
printf 'park_auto_camera=0\n' > "$SF"; out=$(run)
[[ ! -f $AM && -f $PJ ]] && echo "$out" | grep -q "park camera:       OFF (removed $AM)" && res "S park_auto_camera=0: marker removed, parking jar stays" PASS || { res "S park_auto_camera=0" FAIL; echo "$out" | grep 'park camera'; }
rm -f "$SF"; touch "$SD/park_auto_camera.txt"; out=$(run)
[[ -f $AM ]] && echo "$out" | grep -q 'park camera:       ON (camera instead' && res "S park_auto_camera.txt on the card counts like the key" PASS || { res "S park_auto_camera.txt" FAIL; echo "$out" | grep 'park camera'; }
printf 'carplay_park_sensors=0\n' > "$SF"; out=$(run)
[[ ! -f $AM && ! -f $PJ ]] && echo "$out" | grep -q 'park camera:       ignored (park_auto_camera needs carplay_park_sensors=1 and its jar)' && echo "$out" | grep -q "park camera:       OFF (removed $AM)" && res "S automatic camera without the parking rule: refused, marker removed" PASS || { res "S automatic camera without the rule" FAIL; echo "$out" | grep 'park'; }
printf 'park_auto_camera=1\n' > "$SF"; out=$(run)
[[ -f $AM && -f $PJ ]] || res "S precondition: automatic camera back on" FAIL
# park_reverse_view: a marker next to the daemon, only with the parking jar
RV=/mnt/app/eso/bin/apps/cluster/park_reverse_view
[[ ! -f $RV ]] && echo "$out" | grep -q 'park rear view:    ON with the automatic camera' && res "S rear view comes with the automatic camera, no marker of its own" PASS || { res "S rear view with the automatic camera" FAIL; echo "$out" | grep 'park rear view'; }
printf 'park_auto_camera=0\n' > "$SF"; out=$(run)
[[ ! -f $RV ]] && echo "$out" | grep -q 'park rear view:    OFF (park_reverse_view=1 switches to the rear view' && res "S rear view in reverse gear off by default: said so, no marker" PASS || { res "S rear view default" FAIL; echo "$out" | grep 'park rear view'; }
printf 'park_auto_camera=1\npark_reverse_view=1\n' > "$SF"; out=$(run)
[[ -f $RV && -f $AM && -f $PJ ]] && echo "$out" | grep -q 'park rear view:    ON (rear view when reverse gear' && res "S park_reverse_view=1: marker installed next to the automatic camera" PASS || { res "S park_reverse_view=1" FAIL; echo "$out" | grep 'park'; }
out=$(run)
[[ -f $RV ]] && echo "$out" | grep -q 'park rear view:    ON (rear view' && res "S rear view kept on the next run" PASS || { res "S rear view next run" FAIL; echo "$out" | grep 'park rear view'; }
printf 'park_auto_camera=1\npark_reverse_view=0\n' > "$SF"; out=$(run)
[[ ! -f $RV && -f $AM && -f $PJ ]] && echo "$out" | grep -q 'park rear view:    ON with the automatic camera' && res "S park_reverse_view=0 with the automatic camera: marker removed, the rear view still comes with the camera" PASS || { res "S park_reverse_view=0" FAIL; echo "$out" | grep 'park'; }
printf 'park_auto_camera=0\npark_reverse_view=1\n' > "$SF"; out=$(run)
printf 'park_auto_camera=0\npark_reverse_view=0\n' > "$SF"; out=$(run)
[[ ! -f $RV && ! -f $AM && -f $PJ ]] && echo "$out" | grep -q "park rear view:    OFF (removed $RV)" && res "S park_reverse_view=0 without the automatic camera: marker removed, jar stays" PASS || { res "S park_reverse_view=0 alone" FAIL; echo "$out" | grep 'park'; }
printf 'park_auto_camera=1\n' > "$SF"; touch "$SD/park_reverse_view.txt"; out=$(run)
[[ -f $RV ]] && echo "$out" | grep -q 'park rear view:    ON (rear view' && res "S park_reverse_view.txt on the card counts like the key" PASS || { res "S park_reverse_view.txt" FAIL; echo "$out" | grep 'park rear view'; }
printf 'carplay_park_sensors=0\n' > "$SF"; out=$(run)
[[ ! -f $RV && ! -f $PJ ]] && echo "$out" | grep -q 'park rear view:    ignored (park_reverse_view needs carplay_park_sensors=1 and its jar)' && echo "$out" | grep -q "park rear view:    OFF (removed $RV)" && res "S rear view without the parking rule: refused, marker removed" PASS || { res "S rear view without the rule" FAIL; echo "$out" | grep 'park'; }
printf 'park_auto_camera=1\n' > "$SF"; out=$(run)
[[ -f $RV && -f $AM && -f $PJ ]] || res "S precondition: rear view back on" FAIL
rm -f "$SD/park_sensors.txt" "$SD/park_auto_camera.txt" "$SD/park_reverse_view.txt" "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $PJ ]] && res "S uninstall removes the parking jar (no manifest)" PASS || res "S uninstall parking jar" FAIL
[[ ! -f $AM ]] && res "S uninstall removes the automatic camera marker" PASS || res "S uninstall automatic camera marker" FAIL
[[ ! -f $RV ]] && res "S uninstall removes the rear view marker" PASS || res "S uninstall rear view marker" FAIL
# carplay_phone: its own jar next to the Audi JAR, on by default on P2711/P2873 only
FJ=/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Phone.jar
rm -f "$SF"; out=$(run)
[[ -f $FJ ]] && cmp -s $FJ "$MOD_PATH/audi/ClusterIntegration_Phone.jar" && echo "$out" | grep -q 'carplay phone:     ON (' && res "S carplay phone on by default on P2711: its jar next to the Audi JAR" PASS || { res "S carplay phone default on" FAIL; echo "$out" | grep 'carplay phone'; }
out=$(run)
[[ -f $FJ ]] && ! echo "$out" | grep -q "remove old jar:    $FJ" && echo "$out" | grep -q "skip identical:    $FJ" && res "S phone jar kept on the next run (not taken for an old jar)" PASS || { res "S phone jar kept" FAIL; echo "$out" | grep -E 'carplay phone|old jar|Phone.jar'; }
printf 'carplay_phone=0\n' > "$SF"; out=$(run)
[[ ! -f $FJ ]] && echo "$out" | grep -q "carplay phone:     removed $FJ" && ls "$MOD_PATH"/Backup/ClusterIntegration_Phone.jar.backup.* >/dev/null 2>&1 && res "S carplay_phone=0: phone jar removed with a backup" PASS || { res "S carplay_phone=0" FAIL; echo "$out" | grep 'carplay phone'; }
navsetup MH2p_ER_AUG35_P2718 4 47516812; standin; rm -f "$SF"; out=$(run)
[[ ! -f $FJ ]] && ! echo "$out" | grep -q 'carplay phone:     ON' && res "S another Audi software: no phone jar by default" PASS || { res "S phone on P2718 default" FAIL; echo "$out" | grep 'carplay phone'; }
printf 'carplay_phone=1\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'carplay phone:     ignored (carplay_phone works on Audi software P2711 and P2873 only, this is oem=AU sw=2718)' && [[ ! -f $FJ ]] && res "S carplay_phone=1 on another Audi software: ignored, no jar" PASS || { res "S phone on P2718" FAIL; echo "$out" | grep 'carplay phone'; }
# carplay_multitouch: on by default on P2711/P2873 only, elsewhere on Audi when asked for
MTD=$AC/multitouch.so
printf 'carplay_map=1\n' > "$SF"; out=$(run)
[[ -f $AC/altscreen.so && ! -f $MTD ]] && echo "$out" | grep -q 'multitouch:        OFF (on by default on Audi software P2711 and P2873; carplay_multitouch=1 in settings.txt asks for it)' && res "S another Audi software: no multitouch hook by default" PASS || { res "S multitouch on P2718 default" FAIL; echo "$out" | grep -E 'multitouch|altscreen'; }
printf 'carplay_map=1\ncarplay_multitouch=1\n' > "$SF"; out=$(run)
[[ -x $MTD ]] && cmp -s $MTD "$MOD_PATH/multitouch/multitouch.so" && echo "$out" | grep -q 'multitouch:        ON (two fingers' && res "S carplay_multitouch=1 on another Audi software: installed with the map" PASS || { res "S multitouch on P2718 asked for" FAIL; echo "$out" | grep -E 'multitouch|altscreen'; }
printf 'carplay_multitouch=1\n' > "$SF"; out=$(run)
[[ ! -f $MTD ]] && echo "$out" | grep -q 'multitouch:        OFF (it needs the CarPlay map' && ls "$MOD_PATH"/Backup/multitouch.so.backup.* >/dev/null 2>&1 && res "S carplay_multitouch=1 without the CarPlay map: left out, the installed hook removed with a backup" PASS || { res "S multitouch without the map" FAIL; echo "$out" | grep -E 'multitouch|altscreen'; }
# carplay_wired: Audi software P2711 and P2873 only, also when asked for
printf 'carplay_map=1\ncarplay_wired=1\n' > "$SF"; out=$(run)
[[ -f $AC/altscreen.so && ! -f $AC/carplay_wired.so && ! -f $AC/carplay_wired_active ]] && echo "$out" | grep -q 'carplay wired:     OFF (carplay_wired works on Audi software P2711 and P2873 only, this is oem=AU sw=2718)' && res "S carplay_wired=1 on another Audi software: left out" PASS || { res "S wired on P2718" FAIL; echo "$out" | grep -E 'wired|altscreen'; }
printf 'carplay_map=1\n' > "$SF"; out=$(run)
echo "$out" | grep -q 'carplay wired:' && res "S another Audi software: no word about carplay_wired without the line" FAIL || res "S another Audi software: no word about carplay_wired without the line" PASS
rm -f "$SF"
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" "$SCR/wd.orig" /tmp/gal_preload.log /tmp/settings_pwn
echo "=== T: gal and dio_manager (issue 15): the wrapper is renamed in, an existing .real is checked, failures are named at the end"
AP=/mnt/app/eso/bin/apps; SMGT=/mnt/app/eso/bin/servicemgrmibhigh; RK="$(command -v mksh)"
elf() { printf '\177ELF%s\n' "$2" > "$1"; chmod 755 "$1"; }   # a file that starts like a program
# faultdir: this toolset's commands once more; faultcmd NAME BODY puts a stand-in in place of one ($REAL is the toolset's own)
faultdir() { rm -rf "$SCR/faultbin"; mkdir -p "$SCR/faultbin"; cp -P "$SCR/qnxbin_$TS"/* "$SCR/faultbin/"; }
faultcmd() { rm -f "$SCR/faultbin/$1"; printf '#!/bin/bash\nREAL=%s\n%s\n' "$SCR/qnxbin_$TS/$1" "$2" > "$SCR/faultbin/$1"; chmod 755 "$SCR/faultbin/$1"; }
frunf() { env PATH="$SCR/faultbin:$SCR/stubs" "$RK" "$MOD_PATH/$1" 2>&1; }
lastline() { echo "$1" | awk 'NF { l = $0 } END { print l }'; }
setup MH2p_ER_AUG35_P2873 none none ""; BK="$MOD_PATH/Backup"; WL="$SCR/window.log"; rm -f "$WL"
# every cp, mv and rm of the run looks whether gal is at its place afterwards: the program (GALBIN, later gal.newfw) or a complete wrapper
WATCH='"$REAL" "$@"; rc=$?; g=/mnt/app/eso/bin/apps/gal; if [[ ! -s $g ]]; then echo "no gal after: $*" >> '"$WL"'; elif [[ "$(/usr/bin/cat $g)" != GALBIN ]] && ! /usr/bin/cmp -s $g '"$MOD_PATH"'/gal && ! /usr/bin/cmp -s $g '"$SCR"'/gal.oldwrap && ! /usr/bin/cmp -s $g '"$SCR"'/gal.newfw; then echo "half a gal after: $*" >> '"$WL"'; fi; exit $rc'
faultdir; faultcmd cp "$WATCH"; faultcmd mv "$WATCH"; faultcmd rm "$WATCH"; out=$(frunf install.sh); rc=$?
[[ $rc == 0 && ! -s "$WL" ]] && res "T install: gal is the program or the complete wrapper after every cp, mv and rm" PASS || { res "T install: gal never missing" "FAIL (rc=$rc)"; cat "$WL" 2>/dev/null; }
[[ "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN && -x $AP/gal && -x $AP/gal.real ]] && cmp -s $AP/gal "$MOD_PATH/gal" && [[ "$(ls -l $AP/gal.real | awk '{print $1, $3, $4}')" == "-rwxr-xr-x root root" ]] && res "T install: wrapper at gal, the program as gal.real with its mode and owner" PASS || { res "T install: wrapper and gal.real" FAIL; ls -l $AP; }
ls $AP/*.new >/dev/null 2>&1 && res "T install: no .new work file left" FAIL || res "T install: no .new work file left" PASS
echo "$out" | grep -q "preserve original: $AP/gal -> $AP/gal.real (a verified copy" && echo "$out" | grep -q "install wrapper:   $AP/gal" && grep -q "swap $AP/gal original=$AP/gal.real backup=" "$BK/manifest.txt" && [[ "$(cat "$BK/gal.real")" == GALBIN && "$(lastline "$out")" == "Done." ]] && res "T install: logged, recorded, copy on the card, ends with Done." PASS || { res "T install: log and manifest" FAIL; echo "$out" | grep -E 'preserve|wrapper|Done'; }
cp "$MOD_PATH/gal" "$SCR/gal.oldwrap"; printf '# a newer wrapper\n' >> "$MOD_PATH/gal"; rm -f "$WL"; out=$(frunf install.sh)
cmp -s $AP/gal "$MOD_PATH/gal" && [[ ! -s "$WL" && "$(cat $AP/gal.real)" == GALBIN ]] && echo "$out" | grep -q "refresh wrapper:   $AP/gal" && ! ls $AP/*.new >/dev/null 2>&1 && res "T a changed wrapper is renamed in as well, gal.real untouched" PASS || { res "T refresh wrapper" FAIL; cat "$WL" 2>/dev/null; echo "$out" | grep -E 'wrapper'; }
rm -f "$WL"; out=$(frunf uninstall.sh); rc=$?
[[ $rc == 0 && ! -s "$WL" && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real && "$(lastline "$out")" == "Done." ]] && res "T uninstall: gal never missing, the program back, ends with Done. and exit 0" PASS || { res "T uninstall: gal never missing" "FAIL (rc=$rc)"; cat "$WL" 2>/dev/null; echo "$out" | tail -3; }
# the rename of the wrapper fails: a stock unit again, and the log says so at its end
faultdir; faultcmd mv 'for a in "$@"; do d="$a"; done; [[ "$d" == /mnt/app/eso/bin/apps/gal ]] && exit 1; exec "$REAL" "$@"'
out=$(frunf install.sh); rc=$?
[[ $rc == 5 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real ]] && ! ls $AP/*.new >/dev/null 2>&1 && echo "$out" | grep -q 'ERROR: install wrapper failed' && echo "$out" | grep -q 'ERROR: install incomplete, the wrapper is not in place for: gal ' && [[ "$(lastline "$out")" == "Done, with errors." ]] && res "T install, rename fails: gal still the program, no gal.real, named at the end, exit 5" PASS || { res "T install, rename fails" "FAIL (rc=$rc)"; ls -l $AP; echo "$out" | grep -E 'ERROR|Done'; }
# the copy to gal.real fails (a full /mnt/app): nothing changed
faultdir; faultcmd cp 'for a in "$@"; do d="$a"; done; [[ "$d" == /mnt/app/eso/bin/apps/gal.real.new ]] && exit 1; exec "$REAL" "$@"'
out=$(frunf install.sh); rc=$?
[[ $rc == 5 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real ]] && ! ls $AP/*.new >/dev/null 2>&1 && echo "$out" | grep -q "ERROR: could not copy $AP/gal to $AP/gal.real.new" && [[ "$(lastline "$out")" == "Done, with errors." ]] && res "T install, the copy to gal.real fails: nothing changed at gal, exit 5" PASS || { res "T install, copy fails" "FAIL (rc=$rc)"; ls -l $AP; echo "$out" | grep -E 'ERROR|Done'; }
out=$(run); rc=$?
[[ $rc == 0 && "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN ]] && res "T the next run without the fault installs" PASS || res "T next run installs (rc=$rc)" FAIL
# uninstall, the rename back fails: the wrapper stays whole with gal.real, and the end of the log names gal
faultdir; faultcmd mv 'for a in "$@"; do d="$a"; done; [[ "$d" == /mnt/app/eso/bin/apps/gal ]] && exit 1; exec "$REAL" "$@"'
out=$(frunf uninstall.sh); rc=$?
[[ $rc == 5 && "$(cat $AP/gal.real)" == GALBIN ]] && cmp -s $AP/gal "$MOD_PATH/gal" && echo "$out" | grep -q 'ERROR: mv gal.real -> gal failed; the wrapper stays' && echo "$out" | grep -q 'ERROR: uninstall incomplete, not restored: gal ' && [[ "$(lastline "$out")" == "Done, with errors." ]] && ! echo "$out" | grep -q '^Done\.$' && res "T uninstall, rename fails: wrapper and gal.real stay, named at the end, no bare Done., exit 5" PASS || { res "T uninstall, rename fails" "FAIL (rc=$rc)"; ls -l $AP; echo "$out" | grep -E 'ERROR|Done'; }
out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real && "$(lastline "$out")" == "Done." ]] && res "T the next uninstall finishes: exit 0 and Done." PASS || res "T next uninstall (rc=$rc)" FAIL
# an install that was cut short after the copy: gal.real is there, gal is still the same program
setup MH2p_ER_AUG35_P2873 none none ""; BK="$MOD_PATH/Backup"; cp -p $AP/gal $AP/gal.real; out=$(run); rc=$?
[[ $rc == 0 && "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN ]] && echo "$out" | grep -q "resume install:    $AP/gal.real is the unit's program already" && res "T resume: gal.real next to the same program, the wrapper goes in" PASS || { res "T resume" "FAIL (rc=$rc)"; echo "$out" | grep -E 'resume|wrapper|ERROR'; }
# the state the old order could leave: gal.real there, nothing at gal
"$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1; mv $AP/gal $AP/gal.real; out=$(run); rc=$?
[[ $rc == 0 && "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN ]] && echo "$out" | grep -q 'resume install:' && res "T resume: gal.real and nothing at gal, the wrapper goes in" PASS || { res "T resume without gal" "FAIL (rc=$rc)"; echo "$out" | grep -E 'resume|wrapper|ERROR'; }
"$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1; cp -p $AP/gal $AP/gal.real; out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real ]] && echo "$out" | grep -q "restore original:  $AP/gal is the unit's program already, removed the copy $AP/gal.real" && res "T uninstall after a cut-short install: the copy gal.real goes, gal stays" PASS || { res "T uninstall resume" "FAIL (rc=$rc)"; echo "$out" | grep -E 'restore|ERROR'; }
# a firmware update replaced gal and left the mod's gal.real: the old one must not count as the original, and nobody has to clear it by hand
run >/dev/null; elf $AP/gal "program of a newer firmware"; cp -p $AP/gal "$SCR/gal.newfw"; rm -f "$WL"
faultdir; faultcmd cp "$WATCH"; faultcmd mv "$WATCH"; faultcmd rm "$WATCH"; out=$(frunf install.sh); rc=$?
[[ $rc == 0 && ! -s "$WL" && "$(head -1 $AP/gal)" == '#!/bin/ksh' ]] && cmp -s $AP/gal.real "$SCR/gal.newfw" && cmp -s "$BK/gal.real" "$SCR/gal.newfw" && [[ "$(cat "$BK"/gal.real.stale.*)" == GALBIN ]] && res "T newer program at gal: it becomes gal.real, the old gal.real goes to the card, gal never missing" PASS || { res "T newer program at gal" "FAIL (rc=$rc)"; cat "$WL" 2>/dev/null; ls -l $AP "$BK"; echo "$out" | grep -E 'wrapper|remove:|ERROR'; }
echo "$out" | grep -q "wrapper check:     $AP/gal is a program that differs from $AP/gal.real" && echo "$out" | grep -q "remove:            $AP/gal.real -> $BK/gal.real.stale." && grep -q "remove $AP/gal.real backup=$BK/gal.real.stale." "$BK/manifest.txt" && [[ "$(lastline "$out")" == "Done." ]] && res "T newer program at gal: said in the log and recorded" PASS || { res "T newer program, log" FAIL; echo "$out" | grep -E 'wrapper check|remove:|Done'; }
# the same state in the uninstaller: the newer program stays, the old gal.real goes to the card
"$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1; rm -f "$BK"/gal.real.stale.*; printf 'GALBIN\n' > $AP/gal.real; chmod 755 $AP/gal.real
out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 && ! -e $AP/gal.real ]] && cmp -s $AP/gal "$SCR/gal.newfw" && [[ "$(cat "$BK"/gal.real.stale.*)" == GALBIN ]] && echo "$out" | grep -q "keep program:      $AP/gal is not our wrapper and differs from $AP/gal.real" && [[ "$(lastline "$out")" == "Done." ]] && res "T uninstall with a newer program at gal: it stays, the old gal.real goes to the card" PASS || { res "T uninstall, newer program" "FAIL (rc=$rc)"; ls -l $AP "$BK"; echo "$out" | grep -E 'keep|restore|ERROR|Done'; }
# the old gal.real cannot be copied to the card: both stay, the wrapper does not go in, and the end of the log says so
printf 'GALBIN\n' > $AP/gal.real; chmod 755 $AP/gal.real
faultdir; faultcmd cp 'for a in "$@"; do d="$a"; done; case "$d" in */Backup/gal.real.stale.*) exit 1 ;; esac; exec "$REAL" "$@"'
out=$(frunf install.sh); rc=$?
[[ $rc == 5 && "$(cat $AP/gal.real)" == GALBIN ]] && cmp -s $AP/gal "$SCR/gal.newfw" && echo "$out" | grep -q "ERROR: could not copy the old $AP/gal.real to" && [[ "$(lastline "$out")" == "Done, with errors." ]] && res "T newer program, the card takes no copy of the old gal.real: both left, exit 5" PASS || { res "T newer program, no copy" "FAIL (rc=$rc)"; ls -l $AP; echo "$out" | grep -E 'ERROR|Done'; }
out=$(run); rc=$?
[[ $rc == 0 && "$(head -1 $AP/gal)" == '#!/bin/ksh' ]] && cmp -s $AP/gal.real "$SCR/gal.newfw" && cmp -s "$BK/gal.real" "$SCR/gal.newfw" && res "T the next run takes the newer program as gal.real" PASS || { res "T next run after the failed copy" "FAIL (rc=$rc)"; echo "$out" | grep -E 'ERROR|wrapper'; }
# the wrapper without its original: it must not be taken for the original (it would start itself, and replace the copy on the card)
rm -f $AP/gal.real; cp -p $AP/gal "$SCR/gal.wrapper"; out=$(run); rc=$?
[[ $rc == 4 && ! -e $AP/gal.real ]] && cmp -s $AP/gal "$SCR/gal.wrapper" && cmp -s "$BK/gal.real" "$SCR/gal.newfw" && echo "$out" | grep -q "ERROR: $AP/gal is the mod's wrapper, but the original it starts (gal.real) is missing" && res "T orphan: the wrapper without gal.real stops the installer, the copy on the card is not overwritten" PASS || { res "T orphan" "FAIL (rc=$rc)"; echo "$out" | grep -E 'ERROR'; }
out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 ]] && cmp -s $AP/gal "$SCR/gal.newfw" && [[ -x $AP/gal ]] && ! ls $AP/*.new >/dev/null 2>&1 && echo "$out" | grep -q "restore original:  $BK/gal.real -> $AP/gal (from SD backup)" && res "T orphan, uninstall: the program comes back from the card, renamed in" PASS || { res "T orphan, uninstall" "FAIL (rc=$rc)"; echo "$out" | grep -E 'restore|ERROR'; }
# something at gal that is neither the wrapper nor a program, next to a gal.real: the installer stops before any change
run >/dev/null; printf '#!/bin/sh\n# the script of another mod\n' > $AP/gal; n1=$(wc -l < "$BK/manifest.txt"); t1=$(cd /mnt/app && find . -type f | sort | xargs cksum | cksum)
out=$(run); rc=$?; t2=$(cd /mnt/app && find . -type f | sort | xargs cksum | cksum)
[[ $rc == 4 && "$t1" == "$t2" && "$n1" == "$(wc -l < "$BK/manifest.txt")" ]] && echo "$out" | grep -q "ERROR: $AP/gal is neither the mod's wrapper nor a program, and it differs from $AP/gal.real, the original the mod saved earlier. Aborting before any change." && ! echo "$out" | grep -q 'Slaying' && res "T conflict: an unknown file at gal next to gal.real stops the installer before any change" PASS || { res "T conflict" "FAIL (rc=$rc)"; echo "$out" | grep -E 'ERROR|Slaying'; }
# the uninstaller there: nothing is overwritten, and it is said
out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 5 && "$(head -1 $AP/gal)" == '#!/bin/sh' ]] && cmp -s $AP/gal.real "$SCR/gal.newfw" && echo "$out" | grep -q "ERROR: $AP/gal is neither our wrapper nor a program" && echo "$out" | grep -q 'ERROR: uninstall incomplete, not restored: gal ' && [[ "$(lastline "$out")" == "Done, with errors." ]] && res "T uninstall, an unknown file at gal: both left, named at the end, exit 5" PASS || { res "T uninstall, unknown file at gal" "FAIL (rc=$rc)"; echo "$out" | grep -E 'ERROR|Done'; }
# a unit where dd shows no first bytes: no check, and an existing .real counts as before
setup MH2p_ER_AUG35_P2873 none none ""; faultdir; faultcmd dd 'exit 1'; elf $SMGT "start program"; out=$(frunf install.sh); rc=$?
[[ $rc == 0 && "$(cat $AP/gal.real)" == GALBIN ]] && cmp -s $AP/gal "$MOD_PATH/gal" && echo "$out" | grep -q 'wrapper check:     skipped (dd does not read' && echo "$out" | grep -q 'modkit boot:       skipped (dd does not read' && res "T no dd: both checks say skipped, the install goes through" PASS || { res "T no dd, install" "FAIL (rc=$rc)"; echo "$out" | grep -E 'skipped|ERROR'; }
out=$(frunf uninstall.sh); rc=$?
[[ $rc == 0 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real ]] && echo "$out" | grep -q 'wrapper check:     skipped' && res "T no dd: uninstall puts gal.real back as before" PASS || { res "T no dd, uninstall" "FAIL (rc=$rc)"; echo "$out" | grep -E 'skipped|restore|ERROR'; }
# the ModKit's start at boot. Another patch's start script: Android Auto goes in, the CarPlay map and the turn animation stay out
setup MH2p_ER_AUG35_P2873 none none "enable_carplay_altscreen.txt"; BK="$MOD_PATH/Backup"; AC=$AP/cluster
printf '#!/bin/sh\n# [q3team]\n/eso/bin/servicemgrmibhigh99 &\n' > $SMGT; elf ${SMGT}99 "the unit's start program"; h1=$(cat $SMGT ${SMGT}99 | cksum)
out=$(run); rc=$?; h2=$(cat $SMGT ${SMGT}99 | cksum)
[[ $rc == 0 && "$h1" == "$h2" && ! -e ${SMGT}0 && "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN && -f $AC/cluster && -f $AC/gal_cluster.so && -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Navigation.jar && "$(lastline "$out")" == "Done." ]] && res "T no boot part (another patch's start script): Android Auto is installed, the start script untouched" PASS || { res "T no boot part, Android Auto" "FAIL (rc=$rc)"; echo "$out" | grep -E 'modkit boot|ERROR|Done'; }
[[ ! -e $AC/altscreen.so && ! -e $AC/altscreen_pf.sh && ! -e $AP/dio_manager.real && "$(cat $AP/dio_manager)" == DIOBIN && ! -e $AC/carplay_phone.so && ! -e $AC/carplay_turns ]] && echo "$out" | grep -q 'carplay altscreen: ignored (the ModKit has no start at boot on this unit' && echo "$out" | grep -q 'carplay altscreen: OFF (the ModKit has no start at boot on this unit)' && res "T no boot part: the CarPlay map stays out, dio_manager stays the unit's" PASS || { res "T no boot part, CarPlay map" FAIL; ls $AC $AP; echo "$out" | grep -E 'carplay'; }
[[ ! -e $AC/maneuver_render && ! -e $AC/turn_anim && ! -e $AC/turn_anim.sh && ! -e $AC/komo_rename ]] && echo "$out" | grep -q 'turn animation:    OFF (the ModKit has no start at boot on this unit: nothing would start the renderer)' && res "T no boot part: the turn animation stays out" PASS || { res "T no boot part, animation" FAIL; echo "$out" | grep -E 'turn animation|window names'; }
echo "$out" | grep -q 'modkit boot:       WARN .*unknown patch state' && echo "$out" | grep -q "modkit boot:       the original start program seems to be ${SMGT}99 (left alone)" && echo "$out" | grep -q 'modkit boot:       without the boot part nothing starts the cluster daemon and the turn animation when the unit starts. Android Auto is installed as usual' && ! echo "$out" | grep 'modkit boot' | grep -q -i -w 'port' && res "T no boot part: said with its consequence, the reason is the daemon, not the port" PASS || { res "T no boot part, lines" FAIL; echo "$out" | grep 'modkit boot'; }
printf 'turn_animation=1\n' > "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"; out=$(run); rm -f "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"
echo "$out" | grep -q 'turn animation:    ignored (the ModKit has no start at boot on this unit' && [[ ! -e $AC/maneuver_render ]] && res "T no boot part: turn_animation=1 is reported as ignored" PASS || { res "T no boot part, animation asked for" FAIL; echo "$out" | grep 'turn animation'; }
mv ${SMGT}99 ${SMGT}0; out=$(run); rc=$?
[[ $rc == 0 && -e $AC/altscreen.so && -e $AP/dio_manager.real ]] && echo "$out" | grep -q 'modkit boot:       OK' && echo "$out" | grep -q 'carplay altscreen: ON' && res "T the ModKit's own start script (original as servicemgrmibhigh0): OK, the CarPlay map goes in" PASS || { res "T ModKit's own patch" "FAIL (rc=$rc)"; echo "$out" | grep -E 'modkit boot|carplay altscreen|ERROR'; }
# the start script turns foreign with the CarPlay map installed: the map comes out again, Android Auto stays
mv ${SMGT}0 ${SMGT}99; out=$(run); rc=$?
[[ $rc == 0 && ! -e $AC/altscreen.so && ! -e $AP/dio_manager.real && "$(cat $AP/dio_manager)" == DIOBIN && "$(head -1 $AP/gal)" == '#!/bin/ksh' && "$(cat $AP/gal.real)" == GALBIN ]] && echo "$out" | grep -q "remove altscreen:  $AC/altscreen.so" && echo "$out" | grep -q "restore original:  $AP/dio_manager.real -> $AP/dio_manager" && res "T no boot part with the CarPlay map installed: the map comes out, dio_manager is the unit's again, Android Auto stays" PASS || { res "T no boot part, map installed" "FAIL (rc=$rc)"; ls $AC $AP; echo "$out" | grep -E 'modkit boot|altscreen|restore|ERROR'; }
out=$("$M" "$MOD_PATH/uninstall.sh" 2>&1); rc=$?
[[ $rc == 0 && "$(cat $AP/gal)" == GALBIN && ! -e $AP/gal.real && ! -d $AC ]] && res "T no boot part: uninstall removes the mod" PASS || { res "T no boot part, uninstall" "FAIL (rc=$rc)"; echo "$out" | grep -E 'ERROR|Done'; }
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" "$SCR/faultbin" "$SCR/gal.newfw" "$SCR/gal.wrapper" "$SCR/gal.oldwrap" "$WL" /tmp/gal_preload.log
echo "=== O: gal wrapper starts the cluster daemon when it is missing"
setup MH2p_ER_AUG35_P2873 aa aa ""; run >/dev/null
printf '#!/bin/sh\necho "daemon-stub $*"\nsleep 20\n' > "$MOD_PATH/aa_only/cluster"; run >/dev/null   # a daemon stand-in that stays alive
printf '#!/bin/sh\nexit 0\n' > /mnt/app/eso/bin/apps/gal.real; chmod 755 /mnt/app/eso/bin/apps/gal.real /mnt/app/eso/bin/apps/cluster/cluster
pkill -f '^/bin/sh /mnt/app/eso/bin/apps/cluster/cluster daemon' 2>/dev/null; rm -f /tmp/gal_preload.log
PATH="$SCR/stubs:$PATH" mksh /mnt/app/eso/bin/apps/gal >/dev/null 2>&1; sleep 1
grep -q 'cluster daemon: not running, started by the gal wrapper' /tmp/gal_preload.log && pgrep -f 'cluster daemon verbose=2' >/dev/null && res "O wrapper starts a missing daemon" PASS || { res "O wrapper starts a missing daemon" FAIL; cat /tmp/gal_preload.log; }
PATH="$SCR/stubs:$PATH" mksh /mnt/app/eso/bin/apps/gal >/dev/null 2>&1; sleep 1
[[ $(grep -c 'started by the gal wrapper' /tmp/gal_preload.log) -eq 1 && $(pgrep -fc 'cluster daemon verbose=2') -le 2 ]] && res "O running daemon not started twice" PASS || { res "O daemon not started twice" FAIL; grep -c 'started by' /tmp/gal_preload.log; pgrep -fa 'cluster daemon'; }
pkill -f '^/bin/sh /mnt/app/eso/bin/apps/cluster/cluster daemon' 2>/dev/null; pkill -f '^sleep 20$' 2>/dev/null
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" /tmp/gal_preload.log
echo "=== T: Android Auto in gal (aa_nav.so: view insets, arrival trial)"
NA=/mnt/app/eso/bin/apps/cluster/aa_nav.so; NO=/mnt/app/eso/bin/apps/cluster/aa_insets_off; NE=/mnt/app/eso/bin/apps/cluster/aa_arrival
NP=/mnt/app/eso/bin/apps/cluster/aa_navprobe.so
setup MH2p_ER_AUG35_P2873 aa aa ""; rm -f "$SF"
mkdir -p /mnt/app/eso/bin/apps/cluster; printf 'old probe\n' > $NP; printf '7\n' > /mnt/app/eso/bin/apps/cluster/aa_navprobe_version
out=$(run)
[[ -f $NA && ! -f $NO && -f $NE ]] && cmp -s $NA "$MOD_PATH/aa_nav/aa_nav.so" && echo "$out" | grep -q 'aa view insets:    ON (aa_view_insets=1, the default' && echo "$out" | grep -q 'aa arrival:        ON (' && res "T default: aa_nav.so in, view insets on, arrival on" PASS || { res "T aa_nav default" FAIL; echo "$out" | grep -E 'aa '; }
[[ ! -f $NP && ! -f /mnt/app/eso/bin/apps/cluster/aa_navprobe_version ]] && echo "$out" | grep -q "aa navprobe:       removed $NP" && res "T the navprobe library and its switch are taken away" PASS || { res "T navprobe removed" FAIL; echo "$out" | grep 'navprobe'; }
printf '#!/bin/sh\necho "LD_PRELOAD=$LD_PRELOAD" > /tmp/aanav_gal_env\n' > /mnt/app/eso/bin/apps/gal.real; chmod 755 /mnt/app/eso/bin/apps/gal.real
chmod 644 /mnt/app/eso/bin/apps/cluster/cluster 2>/dev/null   # no daemon start in this section
printf 'probe\n' > $NP
rm -f /tmp/aanav_gal_env; PATH="$SCR/stubs:$PATH" mksh /mnt/app/eso/bin/apps/gal >/dev/null 2>&1
grep -q "^LD_PRELOAD=/mnt/app/eso/bin/apps/cluster/gal_cluster.so:$NA\$" /tmp/aanav_gal_env && res "T gal gets aa_nav.so after the hook, not the probe next to it" PASS || { res "T gal preload" FAIL; cat /tmp/aanav_gal_env; }
rm -f $NA; rm -f /tmp/aanav_gal_env; PATH="$SCR/stubs:$PATH" mksh /mnt/app/eso/bin/apps/gal >/dev/null 2>&1
grep -q "^LD_PRELOAD=/mnt/app/eso/bin/apps/cluster/gal_cluster.so:$NP\$" /tmp/aanav_gal_env && res "T without aa_nav.so the probe (SSH tests)" PASS || { res "T gal probe fallback" FAIL; cat /tmp/aanav_gal_env; }
rm -f $NP
printf 'aa_arrival=1\naa_view_insets=0\n' > "$SF"; out=$(run)
[[ -f $NA && -f $NO && -f $NE ]] && echo "$out" | grep -q 'aa arrival:        ON (' && echo "$out" | grep -q 'aa view insets:    OFF (aa_view_insets=0' && res "T aa_arrival=1, aa_view_insets=0: both markers" PASS || { res "T markers" FAIL; echo "$out" | grep -E 'aa '; ls /mnt/app/eso/bin/apps/cluster | grep aa_; }
printf 'aa_arrival=0\naa_view_insets=0\n' > "$SF"; out=$(run)
[[ ! -f $NA && ! -f $NO && ! -f $NE ]] && echo "$out" | grep -q "aa nav:            removed $NA" && ls "$MOD_PATH"/Backup/aa_nav.so.backup.* >/dev/null 2>&1 && res "T both off: library and markers removed, with a backup" PASS || { res "T both off" FAIL; echo "$out" | grep -E 'aa '; }
printf 'aa_arrival=0\naa_view_insets=1\n' > "$SF"; out=$(run)
[[ -f $NA && ! -f $NE && ! -f $NO ]] && echo "$out" | grep -q 'aa arrival:        OFF (aa_arrival=0)' && echo "$out" | grep -q 'aa view insets:    ON (aa_view_insets=1' && res "T aa_arrival=0, aa_view_insets=1: arrival marker removed, view insets on" PASS || { res "T aa_arrival=0" FAIL; echo "$out" | grep -E 'aa '; }
printf 'aa_arrival=0\naa_view_insets=0\n' > "$SF"; out=$(run)
rm -f "$SF"; out=$(run)
[[ -f $NA && -f $NE && ! -f $NO ]] && echo "$out" | grep -q 'aa view insets:    ON (aa_view_insets=1, the default' && res "T without the keys: arrival on again, view insets on again" PASS || { res "T arrival default again" FAIL; echo "$out" | grep -E 'aa '; }
NL=/mnt/app/eso/bin/apps/cluster/aa_arrival_line_off
NLO=/mnt/app/eso/bin/apps/cluster/aa_arrival_line
[[ ! -f $NL ]] && echo "$out" | grep -q 'aa arrival line:   KEPT with Audi Only (' && res "T default: Google's arrival line kept with Audi Only, no marker" PASS || { res "T arrival line default" FAIL; echo "$out" | grep -E 'aa '; }
printf 'aa_arrival_line=0\n' > "$SF"; : > "$NLO"; out=$(run)
[[ -f $NL && ! -f $NLO ]] && echo "$out" | grep -q 'aa arrival line:   OFF with Audi Only (aa_arrival_line=0' && grep -q "add $NL" "$MOD_PATH/Backup/manifest.txt" && res "T aa_arrival_line=0: marker written and recorded, aanav8's old marker gone" PASS || { res "T aa_arrival_line=0" FAIL; echo "$out" | grep -E 'aa '; }
rm -f "$SF"; out=$(run)
[[ ! -f $NL ]] && res "T without the key the marker goes again" PASS || { res "T arrival line marker removed" FAIL; echo "$out" | grep -E 'aa '; }
printf 'aa_arrival_line=0\n' > "$SF"; out=$(run)
mv "$MOD_PATH/aa_nav" "$SCR/an.keep"; out=$(run)
[[ ! -f $NA && ! -f $NE && ! -f $NL ]] && echo "$out" | grep -q "aa nav:            removed $NA" && res "T package without the library: removed" PASS || { res "T package without aa_nav" FAIL; echo "$out" | grep -E 'aa '; }
mv "$SCR/an.keep" "$MOD_PATH/aa_nav"; out=$(run); rm -f "$SF"; [[ -f $NA && -f $NL ]] || res "T precondition: aa_nav back" FAIL
rm -f "$MOD_PATH/Backup/manifest.txt"; "$M" "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $NA && ! -f $NE && ! -f $NO && ! -f $NL ]] && res "T uninstall removes aa_nav.so and its markers (no manifest)" PASS || res "T uninstall aa_nav" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/aa_arrival.txt"
rm -rf /mnt/app /fs /ifs "$SCR/jarsrc" /tmp/gal_preload.log /tmp/aanav_gal_env
