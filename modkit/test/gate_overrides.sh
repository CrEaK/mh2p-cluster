#!/usr/bin/env bash
set -u
SCR="$1"; REPO="$2"; export PATH="$SCR/stubs:$PATH"
SYMS_SO=$SCR/zip34/Mods/ClusterIntegration/Update/gal_cluster.so
setup() { # $1 release, $2 with_sportchrono, $3 with_aa_jar
  rm -rf /mnt/app /fs; mkdir -p /mnt/app/armle/usr/bin /mnt/app/eso/hmi/lsd/jars /mnt/app/eso/bin/apps /mnt/app/eso/lib
  printf 'GALBIN\n' > /mnt/app/eso/bin/apps/gal; printf 'DIOBIN\n' > /mnt/app/eso/bin/apps/dio_manager; chmod 755 /mnt/app/eso/bin/apps/*
  printf '#!/bin/sh\nprintf "%%060d%%s\\n" 0 "'"$1"'"\n' > /mnt/app/armle/usr/bin/pc; chmod 755 /mnt/app/armle/usr/bin/pc
  rm -rf $SCR/fakejars && mkdir -p $SCR/fakejars/de/audi/app/terminalmode/smartphone/androidauto2 $SCR/fakejars/de/audi/app/car/adi/legacy/sportchrono
  echo x > $SCR/fakejars/de/audi/app/terminalmode/smartphone/androidauto2/AndroidAuto2Subsystem.class
  (cd $SCR/fakejars && zip -q /mnt/app/eso/hmi/lsd/jars/de.audi.app.terminalmode.jar de/audi/app/terminalmode/smartphone/androidauto2/AndroidAuto2Subsystem.class)
  if [[ "$2" == 1 ]]; then echo y > $SCR/fakejars/de/audi/app/car/adi/legacy/sportchrono/StorageMountHandler.class; (cd $SCR/fakejars && zip -q /mnt/app/eso/hmi/lsd/jars/de.audi.app.car.jar de/audi/app/car/adi/legacy/sportchrono/StorageMountHandler.class); fi
  { head -c 200 /dev/urandom; readelf --dyn-syms -W $SYMS_SO | awk '$7!="UND" && $4=="FUNC" && $5=="GLOBAL" {print $8}' | grep '^_ZN' | grep -v sendChannelOpenResp; head -c 200 /dev/urandom; } > /mnt/app/eso/lib/libautoreceiver.so
  rm -rf "$SCR/fakesd"; mkdir -p "$SCR/fakesd/Mods/ClusterIntegration"; cp -r "$REPO/modkit/Mods/ClusterIntegration/Update" "$SCR/fakesd/Mods/ClusterIntegration/"
  for f in ClusterIntegration_vTEST.jar cluster gal_cluster.so dio_cluster.so; do printf 'payload %s\n' "$f" > "$SCR/fakesd/Mods/ClusterIntegration/Update/$f"; done
  rm -rf "$SCR/fakesd/Mods/ClusterIntegration/Update/aa_only"
  if [[ "$3" == 1 ]]; then mkdir -p "$SCR/fakesd/Mods/ClusterIntegration/Update/aa_only"; printf 'aa\n' > "$SCR/fakesd/Mods/ClusterIntegration/Update/aa_only/ClusterIntegration_Navigation.jar"; printf 'aa cluster\n' > "$SCR/fakesd/Mods/ClusterIntegration/Update/aa_only/cluster"; fi
  cp $SCR/zip34/Mods/ClusterIntegration/Update/cluster_config.json "$SCR/fakesd/Mods/ClusterIntegration/Update/"
  export MOD_PATH="$SCR/fakesd/Mods/ClusterIntegration/Update"
}
CFG=/mnt/app/eso/bin/apps/cluster/cluster_config.json
res() { printf '%-44s %s\n' "$1" "$2"; }
echo "=== overrides: CRLF file, trailing comment, nested key, out-of-block keys, bad value ==="
setup MH2p_ER_AUG35_P2873 1 1
printf 'forceRHD=true  # RHD car\r\nimperialSmallUnit="yards"\r\nzoomX=2.0\r\ndistance=42\r\nimperial=false\r\nname="e-tron"\r\nheartbeatInterval=abc\r\nlogFileSize=25\r\n# comment line\r\n' > "$SCR/fakesd/Mods/ClusterIntegration/config_overrides.txt"
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -E "config override|hook symbols" | sed 's/^/    | /'
python3 - "$CFG" "$SCR/zip34/Mods/ClusterIntegration/Update/cluster_config.json" <<'PY'
import json,sys
new=json.load(open(sys.argv[1])); old=json.load(open(sys.argv[2],encoding='utf-8'))
def res(n,c): print(("PASS " if c else "FAIL ")+n)
res("valid JSON after overrides", True)
res("forceRHD true (comment stripped)", new["config"]["forceRHD"] is True)
res("imperialSmallUnit yards (CRLF stripped)", new["config"]["imperialSmallUnit"]=="yards")
res("logFileSize 25", new["config"]["logFileSize"]==25)
res("heartbeatInterval unchanged (bad value)", new["config"]["heartbeatInterval"]==old["config"]["heartbeatInterval"])
g=dict(old["config"]["gal_h264"]); g.update({"codecRes":1080,"mode":"fill","panY":0.0})
res("nested mirror untouched, gal_h264 = shipped + Audi defaults (1080, fill, panY 0)", new["config"]["mirror"]==old["config"]["mirror"] and new["config"]["gal_h264"]==g)
res("dynamicThresholds untouched", new["dynamicThresholds"]==old["dynamicThresholds"])
res("countries untouched", new["countries"]==old["countries"])
res("Audi: Porsche entries of carConfig renamed, contents kept", new["carConfig"]=={"porsche_"+k:v for k,v in old["carConfig"].items()} and len(old["carConfig"])==4)
res("no CR left in file", b"\r" not in open(sys.argv[1],'rb').read())
PY
grep -c "override" "$MOD_PATH/Backup/manifest.txt" | sed 's/^/    | manifest override lines: /'
echo "=== carConfig: an owner's own entry stays, also under a Porsche number ==="
python3 - "$MOD_PATH/cluster_config.json" <<'PY'
import sys
p=sys.argv[1]; s=open(p,encoding='utf-8',newline='').read()
s=s.replace('"Macan"','"my Audi"').replace('"carConfig": {','"carConfig": {\n    "5_1": {\n      "name": "e-tron", "gal_h264": { "mode": "stretch" }\n    },',1)
open(p,'w',encoding='utf-8',newline='').write(s)
PY
mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
python3 -c "import json;k=sorted(json.load(open('$CFG'))['carConfig']);print(('PASS' if k==['4_1','5_1','porsche_5_3','porsche_6_2','porsche_6_8'] else 'FAIL')+' carConfig: own entries kept, Porsche ones renamed')"
cp "$SCR/zip34/Mods/ClusterIntegration/Update/cluster_config.json" "$MOD_PATH/cluster_config.json"
echo "=== root cluster_config.json warning ==="; mkdir -p /fs/sda0; cp $CFG /fs/sda0/cluster_config.json; out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "WARN: /fs/sda0/cluster_config.json exists" && res "root config warning" PASS || res "root config warning" FAIL; rm -rf /fs
echo "=== diag + overrides via apply_override ==="; touch "$SCR/fakesd/Mods/ClusterIntegration/diag.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
python3 -c "import json;c=json.load(open('$CFG'))['config'];print(('PASS' if c['enableMapRender'] is False and c['forceRHD'] is True else 'FAIL')+' diag: enableMapRender=false, forceRHD kept')"
rm -f "$SCR/fakesd/Mods/ClusterIntegration/diag.txt"
echo "=== manifest-driven cleanup of an extra 'add' ==="; echo "extra" > /mnt/app/eso/bin/apps/cluster/extra_future_file; echo "20260101_000000 add /mnt/app/eso/bin/apps/cluster/extra_future_file" >> "$MOD_PATH/Backup/manifest.txt"; echo "20260101_000000 add /mnt/app/eso/bin/apps/gal" >> "$MOD_PATH/Backup/manifest.txt"
out=$(mksh "$MOD_PATH/uninstall.sh" 2>&1); [[ ! -f /mnt/app/eso/bin/apps/cluster/extra_future_file && ! -d /mnt/app/eso/bin/apps/cluster && "$(cat /mnt/app/eso/bin/apps/gal)" == "GALBIN" ]] && res "manifest add cleanup (own dirs only)" PASS || res "manifest add cleanup (own dirs only)" FAIL
echo "=== aa_only jar missing on Audi -> abort before change ==="; setup MH2p_ER_AUG35_P2873 1 0; out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; echo "$out" | grep -E "ERROR" | sed 's/^/    | /'; [[ $rc == 4 && ! -f /mnt/app/eso/bin/apps/gal.real && -z "$(ls /mnt/app/eso/hmi/lsd/jars | grep ClusterIntegration)" ]] && res "abort without aa_only jar" PASS || res "abort without aa_only jar" FAIL
touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); [[ -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_vTEST.jar ]] && res "enable_carplay.txt allows full jar" PASS || res "enable_carplay.txt allows full jar" FAIL
echo "=== wrappers: no SD-root marker any more ==="; mkdir -p /fs/sda0; touch /fs/sda0/cluster_diag.txt; printf '#!/bin/sh\necho "MERGE=$GAL_CLUSTER_MERGE"\n' > /mnt/app/eso/bin/apps/gal.real; chmod 755 /mnt/app/eso/bin/apps/gal.real; mksh /mnt/app/eso/bin/apps/gal 2>/dev/null | grep -q "MERGE=$" && res "root marker ignored" PASS || res "root marker ignored" FAIL; rm -rf /fs
echo "=== 27xx Audi warning ==="; setup MH2p_ER_AUG35_P2711 1 1; out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "outside the 28xx window" && res "27xx warning printed" PASS || res "27xx warning printed" FAIL
echo "=== P2711 with altscreen: no Porsche-window warning ==="; setup MH2p_US_AUG35_P2711 1 1; touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "made and tested on" && ! echo "$out" | grep -q -e "outside the 28xx window" -e "EXPERIMENTAL" && echo "$out" | grep -q "re-run the ModKit" && res "P2711 altscreen: toned-down message" PASS || res "P2711 altscreen: toned-down message" FAIL
echo "=== Audi JAR without its daemon (aa_only/cluster) -> abort before change ==="
setup MH2p_ER_AUG35_P2711 1 1; rm -f "$MOD_PATH/aa_only/cluster"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?
[[ $rc == 4 && ! -f /mnt/app/eso/bin/apps/gal.real ]] && echo "$out" | grep -q 'aa_only/cluster not found' && res "abort without aa_only/cluster" PASS || res "abort without aa_only/cluster" "FAIL (rc=$rc)"
echo "=== altscreen: enable_carplay_altscreen.txt ==="
AC=/mnt/app/eso/bin/apps/cluster
setup MH2p_ER_AUG35_P2711 1 1; touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"
out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; echo "$out" | grep -E "carplay|cluster daemon|ERROR" | sed 's/^/    | /'
[[ $rc == 0 && -f $AC/altscreen.so && -x $AC/altscreen_pf.sh && -f /mnt/app/eso/bin/apps/dio_manager.real ]] && res "altscreen: hook, pf script and dio_manager wrapper installed" PASS || res "altscreen: files installed" "FAIL (rc=$rc)"
[[ "$(cat $AC/cluster)" == "aa cluster" ]] && res "altscreen: daemon from aa_only (displayable 62)" PASS || res "altscreen: daemon from aa_only" FAIL
python3 - "$CFG" "$SCR/zip34/Mods/ClusterIntegration/Update/cluster_config.json" <<'PY'
import json,sys
new=json.load(open(sys.argv[1])); old=json.load(open(sys.argv[2],encoding='utf-8'))
def res(n,c): print(("PASS " if c else "FAIL ")+n)
m=dict(old["config"]["mirror"]); m["mode"]="fill capture=h264"
res("altscreen: config mirror.mode = fill capture=h264, rest of mirror kept", new["config"]["mirror"]==m)
g=dict(old["config"]["gal_h264"]); g.update({"codecRes":1080,"mode":"fill","panY":0.0})
res("altscreen: gal_h264 = shipped + Audi defaults, Porsche entries renamed", new["config"]["gal_h264"]==g and new["carConfig"]=={"porsche_"+k:v for k,v in old["carConfig"].items()})
PY
[[ -f $AC/carplay_turns ]] && echo "$out" | grep -q 'carplay turns:     ON' && res "carplay turns: on by default on P2711, with the box and the head-up display" PASS || res "carplay turns: on by default on P2711" FAIL
[[ -f /mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Phone.jar && -x $AC/carplay_phone.so ]] && echo "$out" | grep -q 'carplay phone:     ON (' && res "carplay phone: on by default on P2711, jar and hook with the map" PASS || { res "carplay phone: on by default on P2711" FAIL; echo "$out" | grep 'carplay phone'; }
[[ -x $AC/multitouch.so ]] && cmp -s $AC/multitouch.so "$MOD_PATH/multitouch/multitouch.so" && echo "$out" | grep -q 'multitouch:        ON (two fingers' && res "multitouch: on by default on P2711 with the map, hook installed" PASS || { res "multitouch: on by default on P2711" FAIL; echo "$out" | grep 'multitouch'; }
# the tests below are about the map alone: box, head-up display, flag phone and multitouch off (BM leaves multitouch at its default)
PJ=/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_Phone.jar; ST="$SCR/fakesd/Mods/ClusterIntegration/settings.txt"; BN='turn_box=0\nhud_navigation=0\ndestination_flag=0\n'; BM="${BN}carplay_wired=0\n"; B="${BM}carplay_multitouch=0\n"; BW="${BN}carplay_multitouch=0\n"
printf "${B}carplay_phone=0\n" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
printf '#!/bin/sh\necho "PRELOAD=$LD_PRELOAD"\n' > /mnt/app/eso/bin/apps/dio_manager.real; chmod 755 /mnt/app/eso/bin/apps/dio_manager.real
mkdir -p /mnt/ota/modkit; : > /mnt/ota/modkit/modkit_persist.sh   # a unit where the ModKit set up its start at boot
mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "altscreen: wrapper preloads altscreen.so" PASS || res "altscreen: wrapper preloads altscreen.so" FAIL
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "skip identical:    $AC/altscreen.so" && echo "$out" | grep -q 'carplay altscreen: ON' && res "altscreen: re-run idempotent" PASS || res "altscreen: re-run idempotent" FAIL
echo "$out" | grep -q 'modkit boot:       skipped' && res "modkit boot: skipped without a start program" PASS || res "modkit boot: skipped without a start program" FAIL
SMGT=/mnt/app/eso/bin/servicemgrmibhigh
pfclean() { pkill -f 'altscreen_pf.sh' 2>/dev/null; pkill -f '^sleep 10$' 2>/dev/null; pkill -f '^sleep 2$' 2>/dev/null; rm -f /tmp/altscreen_pf.pid; }
cp /bin/ls $SMGT; out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q 'modkit boot:       OK' && res "modkit boot: clean unit reported OK" PASS || res "modkit boot: clean unit" FAIL
mv $SMGT ${SMGT}0; printf '#!/bin/sh\n/eso/bin/servicemgrmibhigh0 &\n' > $SMGT; out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q 'modkit boot:       OK' && res "modkit boot: ModKit's own patch reported OK" PASS || res "modkit boot: ModKit patch" FAIL
mv ${SMGT}0 ${SMGT}99; printf '#!/bin/sh\n# [q3team]\n/eso/bin/servicemgrmibhigh99 &\n' > $SMGT; h1=$(cat $SMGT ${SMGT}99 | cksum); rm -rf /mnt/ota/modkit/Logs
out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; h2=$(cat $SMGT ${SMGT}99 | cksum)
[[ $rc == 0 ]] && echo "$out" | grep -q 'modkit boot:       WARN .*unknown patch state' && echo "$out" | grep -q "seems to be ${SMGT}99 (left alone)" && echo "$out" | grep -q 'the CarPlay map and the turn animation are left out, they could not show' && [[ ! -d /mnt/ota/modkit/Logs && "$h1" == "$h2" && ! -e ${SMGT}0 ]] && res "modkit boot: foreign start script reported with its consequence, the start script untouched" PASS || { res "modkit boot: foreign start script" "FAIL (rc=$rc)"; echo "$out" | grep 'modkit boot'; }
[[ ! -e $AC/altscreen.so && ! -e $AC/altscreen_pf.sh && ! -e /mnt/app/eso/bin/apps/dio_manager.real && -e /mnt/app/eso/bin/apps/gal.real ]] && echo "$out" | grep -q 'carplay altscreen: ignored (the ModKit has no start at boot on this unit' && echo "$out" | grep -q 'remove altscreen:' && res "modkit boot: without the boot part the CarPlay map comes out, Android Auto stays installed" PASS || { res "modkit boot: CarPlay map left out" FAIL; ls $AC; echo "$out" | grep -E 'carplay altscreen|remove altscreen'; }
echo "$out" | grep -q 'without the boot part nothing starts the cluster daemon and the turn animation when the unit starts' && ! echo "$out" | grep 'modkit boot' | grep -q -i -w 'port' && res "modkit boot: the reason given is the daemon, not the port" PASS || { res "modkit boot: reason" FAIL; echo "$out" | grep 'modkit boot'; }
rm -f $SMGT ${SMGT}99
out=$(mksh "$MOD_PATH/install.sh" 2>&1)   # the CarPlay map back in; the tests below read this run's lines
printf '#!/bin/sh\necho "PRELOAD=$LD_PRELOAD"\n' > /mnt/app/eso/bin/apps/dio_manager.real; chmod 755 /mnt/app/eso/bin/apps/dio_manager.real
pfclean; rm -f /tmp/dio_preload.log /tmp/cluster_daemon.pid /mnt/ota/modkit/modkit_persist.sh; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so" && sleep 1 && [[ ! -f /tmp/altscreen_pf.pid && ! -f /tmp/cluster_daemon.pid ]] && res "wrapper starts nothing of the boot part, with or without the ModKit's boot script" PASS || res "wrapper starts nothing of the boot part" FAIL
mkdir -p /mnt/ota/modkit/Logs; mksh $AC/altscreen_pf.sh >/dev/null 2>&1 & sleep 1; read pfp < /tmp/altscreen_pf.pid 2>/dev/null
[[ -n "$pfp" && -d /proc/$pfp ]] && mksh $AC/altscreen_pf.sh 2>&1 | grep -q "already running (pid $pfp)" && read pfq < /tmp/altscreen_pf.pid && [[ "$pfp" == "$pfq" ]] && res "port watcher: a second start leaves the running one" PASS || res "port watcher: second start" FAIL
pfclean; echo 999999 > /tmp/altscreen_pf.pid; mksh $AC/altscreen_pf.sh >/dev/null 2>&1 & sleep 1; read pfq < /tmp/altscreen_pf.pid
[[ "$pfq" != 999999 && -d /proc/$pfq ]] && res "port watcher: a stale pid file does not block the start" PASS || res "port watcher: stale pid file" FAIL
pfclean; : > /mnt/ota/modkit/modkit_persist.sh
echo "$out" | grep -q 'carplay turns:     OFF (trial' && [[ ! -f $AC/carplay_turns ]] && res "carplay turns: off without carplay_turns.txt" PASS || res "carplay turns: off without carplay_turns.txt" FAIL
touch "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -f $AC/carplay_turns ]] && echo "$out" | grep -q 'carplay turns:     ON' && grep -q "add $AC/carplay_turns" "$MOD_PATH/Backup/manifest.txt" && res "carplay turns: marker installed and recorded" PASS || res "carplay turns: marker installed" FAIL
mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/dio_cluster.so$" && grep -q "dio_cluster.so as well" /tmp/dio_preload.log && res "carplay turns: wrapper preloads both hooks, map hook first" PASS || res "carplay turns: wrapper preloads both hooks" FAIL
mv $AC/dio_cluster.so $AC/dio_cluster.so.away; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "carplay turns: map hook alone when dio_cluster.so is missing" PASS || res "carplay turns: missing dio_cluster.so" FAIL; mv $AC/dio_cluster.so.away $AC/dio_cluster.so
rm -f "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/carplay_turns ]] && echo "$out" | grep -q "carplay turns:     removed $AC/carplay_turns" && mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "carplay turns: marker removed with the file, wrapper back to the map hook" PASS || res "carplay turns: marker removed" FAIL
echo "$out" | grep -q 'carplay phone:     OFF (carplay_phone=0' && [[ ! -f $AC/carplay_phone.so && ! -f $PJ ]] && res "carplay phone: carplay_phone=0 keeps jar and hook out" PASS || { res "carplay phone: carplay_phone=0" FAIL; echo "$out" | grep 'carplay phone'; }
printf "${B}carplay_phone=1\n" > "$ST"; touch "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $AC/carplay_phone.so ]] && cmp -s $AC/carplay_phone.so "$MOD_PATH/carplay_phone/carplay_phone.so" && cmp -s $PJ "$MOD_PATH/audi/ClusterIntegration_Phone.jar" && echo "$out" | grep -q 'carplay phone:     ON (' && echo "$out" | grep -q 'carplay phone:     recents and mute ON' && grep -q "carplay_phone.so" "$MOD_PATH/Backup/manifest.txt" && res "carplay phone: jar and hook installed and recorded" PASS || { res "carplay phone: jar and hook installed" FAIL; echo "$out" | grep 'carplay phone'; }
rm -f /tmp/dio_preload.log; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/carplay_phone.so:$AC/dio_cluster.so$" && grep -q "carplay_phone.so as well (carplay_phone)" /tmp/dio_preload.log && res "carplay phone: wrapper order map, phone, turns" PASS || { res "carplay phone: wrapper order" FAIL; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null; }
touch $AC/carplay_phone_off; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/dio_cluster.so$" && res "carplay phone: carplay_phone_off keeps it out of the wrapper" PASS || res "carplay phone: off marker" FAIL
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "carplay phone:     WARN $AC/carplay_phone_off exists" && res "carplay phone: installer warns about the off marker" PASS || res "carplay phone: off marker warning" FAIL; rm -f $AC/carplay_phone_off
out=$(mksh "$MOD_PATH/install.sh" 2>&1); [[ -f $PJ ]] && ! echo "$out" | grep -q "remove old jar:    $PJ" && echo "$out" | grep -q "skip identical:    $PJ" && res "carplay phone: jar kept on the next run (not taken for an old jar)" PASS || { res "carplay phone: jar kept" FAIL; echo "$out" | grep -E 'carplay phone|old jar|Phone.jar'; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/carplay_phone.so$" && res "carplay phone: without the turn hook map and phone only" PASS || res "carplay phone: without turns" FAIL
printf "${B}carplay_phone=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/carplay_phone.so && ! -f $PJ ]] && ls "$MOD_PATH/Backup" | grep -q '^carplay_phone.so.backup.' && ls "$MOD_PATH/Backup" | grep -q '^ClusterIntegration_Phone.jar.backup.' && echo "$out" | grep -q "carplay phone:     removed $PJ" && grep -q "remove $AC/carplay_phone.so backup=" "$MOD_PATH/Backup/manifest.txt" && mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "carplay phone: jar and hook removed with backups when switched off" PASS || { res "carplay phone: removed" FAIL; echo "$out" | grep -E 'phone'; }
printf "${B}carplay_map=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/carplay_phone.so && -f $PJ ]] && echo "$out" | grep -q 'carplay phone:     recents and mute OFF (they need the CarPlay map' && res "carplay phone: without the CarPlay map the jar only" PASS || { res "carplay phone: without the map" FAIL; echo "$out" | grep -E 'phone|settings'; }
echo "$out" | grep -q 'remove altscreen:' && ! echo "$out" | grep -q '^NOTE:  ' && res "altscreen off by carplay_map=0: asked for, no NOTE at the end" PASS || res "altscreen off by carplay_map=0: no NOTE" FAIL
printf "${B}carplay_phone=1\n" > "$ST"; touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -f $AC/carplay_phone.so && -f $PJ ]] && echo "$out" | grep -q 'settings:          settings.txt:.* carplay_phone=1' && res "carplay phone: carplay_phone=1 in settings.txt" PASS || { res "carplay phone: settings key" FAIL; echo "$out" | grep -E 'phone|settings'; }
mv "$MOD_PATH/carplay_phone/carplay_phone.so" "$MOD_PATH/carplay_phone/cp.away"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; mv "$MOD_PATH/carplay_phone/cp.away" "$MOD_PATH/carplay_phone/carplay_phone.so"
[[ $rc == 4 ]] && echo "$out" | grep -q "carplay_phone.so not found. Aborting before any change" && res "carplay phone: missing hook on the card aborts before any change" PASS || res "carplay phone: missing hook (rc=$rc)" FAIL
printf "${B}carplay_phone_log=1\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -f $AC/carplay_phone_log ]] && echo "$out" | grep -q 'carplay phone:     log ON' && grep -q "add $AC/carplay_phone_log" "$MOD_PATH/Backup/manifest.txt" && res "carplay phone: carplay_phone_log=1 sets the log marker" PASS || { res "carplay phone: log marker" FAIL; echo "$out" | grep 'carplay phone'; }
printf "${B}" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/carplay_phone_log ]] && echo "$out" | grep -q "carplay phone:     log OFF (removed $AC/carplay_phone_log)" && res "carplay phone: log marker removed without the line" PASS || { res "carplay phone: log marker removed" FAIL; echo "$out" | grep 'carplay phone'; }
touch "$SCR/fakesd/Mods/ClusterIntegration/diag.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); [[ -f $AC/carplay_phone_log ]] && echo "$out" | grep -q 'carplay phone:     log ON' && res "carplay phone: diag.txt turns the log on as well" PASS || { res "carplay phone: diag.txt log" FAIL; echo "$out" | grep 'carplay phone'; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/diag.txt"; printf "${B}carplay_phone=0\ncarplay_phone_log=1\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/carplay_phone_log && ! -f $PJ ]] && res "carplay phone: no log marker while the phone is off" PASS || { res "carplay phone: log marker without phone" FAIL; echo "$out" | grep 'carplay phone'; }
# carplay_multitouch: two fingers for CarPlay on the MMI screen, multitouch.so next to the map hook
MT=$AC/multitouch.so; MTS="$MOD_PATH/multitouch/multitouch.so"
echo "$out" | grep -q 'multitouch:        OFF (carplay_multitouch=0 in settings.txt)' && [[ ! -f $MT ]] && ls "$MOD_PATH/Backup" | grep -q '^multitouch.so.backup.' && res "multitouch: carplay_multitouch=0 takes the hook out, kept in Backup" PASS || { res "multitouch: carplay_multitouch=0" FAIL; echo "$out" | grep 'multitouch'; }
printf "${BM}carplay_phone=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $MT ]] && cmp -s $MT "$MTS" && echo "$out" | grep -q 'multitouch:        ON (two fingers' && res "multitouch: back in without the line" PASS || { res "multitouch: back in without the line" FAIL; echo "$out" | grep 'multitouch'; }
echo "the trial build put there over SSH" > $MT; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
cmp -s $MT "$MTS" && echo "$out" | grep -q "backup target:     $MT" && ls "$MOD_PATH/Backup" | grep -q '^multitouch.so.backup.' && res "multitouch: another build on the unit is replaced, with a backup" PASS || { res "multitouch: another build replaced" FAIL; echo "$out" | grep -E 'multitouch'; }
rm -f /tmp/dio_preload.log; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$MT$" && grep -q "multitouch.so as well (carplay_multitouch)" /tmp/dio_preload.log && res "multitouch: wrapper preloads it next to the map hook" PASS || res "multitouch: wrapper preload" FAIL
touch $AC/multitouch_off; mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "multitouch: multitouch_off keeps it out of the wrapper" PASS || res "multitouch: multitouch_off" FAIL
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "multitouch:        WARN $AC/multitouch_off exists" && echo "$out" | grep -q "skip identical:    $MT" && res "multitouch: installer warns about the off marker, hook kept on the next run" PASS || { res "multitouch: off marker warning" FAIL; echo "$out" | grep 'multitouch'; }
rm -f $AC/multitouch_off
printf "${BM}carplay_phone=1\n" > "$ST"; touch "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
mksh /mnt/app/eso/bin/apps/dio_manager 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/carplay_phone.so:$AC/dio_cluster.so:$MT$" && res "multitouch: last after the phone and the turn hook" PASS || res "multitouch: order with phone and turns" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"
printf "${BM}carplay_phone=0\ncarplay_multitouch=1\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $MT ]] && echo "$out" | grep -q 'settings:          settings.txt:.* carplay_multitouch=1' && res "multitouch: carplay_multitouch=1 in settings.txt" PASS || { res "multitouch: settings key" FAIL; echo "$out" | grep -E 'settings|multitouch'; }
printf "${BM}carplay_phone=0\ncarplay_multitouch=2\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'settings:          WARN line ignored (no known key=value): carplay_multitouch=2' && [[ -x $MT ]] && res "multitouch: a value other than 0 or 1 is named and ignored" PASS || { res "multitouch: bad value" FAIL; echo "$out" | grep -E 'settings|multitouch'; }
printf "${BM}carplay_phone=0\n" > "$ST"; mv "$MTS" "$MTS.away"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; mv "$MTS.away" "$MTS"
[[ $rc == 0 && ! -f $MT ]] && echo "$out" | grep -q 'multitouch:        OFF (multitouch/multitouch.so is not on the card)' && [[ "$(echo "$out" | tail -1)" == "Done." ]] && res "multitouch: hook missing on the card: left out, the install goes through" PASS || { res "multitouch: missing on the card (rc=$rc)" FAIL; echo "$out" | grep 'multitouch'; }
printf "${BM}carplay_phone=0\ncarplay_map=0\n" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $MT ]] && echo "$out" | grep -q 'multitouch:        OFF (it needs the CarPlay map' && res "multitouch: not without the CarPlay map" PASS || { res "multitouch: without the map" FAIL; echo "$out" | grep 'multitouch'; }
# carplay_wired: wired CarPlay through the hooks, carplay_wired.so as the last hook in the dio_manager wrapper, on by default on P2711/P2873
WD=$AC/carplay_wired.so; WDS="$MOD_PATH/carplay_wired/carplay_wired.so"; WA=$AC/carplay_wired_active; WC="$SCR/fakesd/Mods/ClusterIntegration/cinemo"; DM=/mnt/app/eso/bin/apps/dio_manager
wclean() { rm -f /tmp/dio_preload.log /tmp/carplay_wired_fails /tmp/carplay_wired_unresolved /tmp/cluster_cp.state; }
printf "${BW}carplay_phone=0\ncarplay_wired=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $WD && ! -f $WA ]] && echo "$out" | grep -q 'carplay wired:     OFF (carplay_wired=0' && res "wired: carplay_wired=0 installs nothing" PASS || { res "wired: carplay_wired=0" FAIL; echo "$out" | grep 'wired'; }
printf "${BW}carplay_phone=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $WD && -f $WA && ! -d $WC ]] && cmp -s $WD "$WDS" && echo "$out" | grep -q 'carplay wired:     ON (turns, recents' && grep -q "add $WD" "$MOD_PATH/Backup/manifest.txt" && grep -q "add $WA" "$MOD_PATH/Backup/manifest.txt" && res "wired: on without the line, hook and bridge marker installed" PASS || { res "wired: on by default" FAIL; echo "$out" | grep 'wired'; }
printf "${BW}carplay_phone=0\ncarplay_wired=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $WD && ! -f $WA ]] && echo "$out" | grep -q "remove wired:      $WD" && mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && res "wired: carplay_wired=0 takes an installed hook and its marker out" PASS || { res "wired: 0 after on" FAIL; echo "$out" | grep 'wired'; }
printf "${BW}carplay_phone=0\ncarplay_wired=2\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $WD && ! -f $WA && ! -d $WC ]] && cmp -s $WD "$WDS" && echo "$out" | grep -q 'carplay wired:     MEASURE (carplay_wired=2' && grep -q "add $WD" "$MOD_PATH/Backup/manifest.txt" && echo "$out" | grep -q 'settings:          settings.txt:.* carplay_wired=2' && res "wired: carplay_wired=2 installs the hook, measuring" PASS || { res "wired: carplay_wired=2" FAIL; echo "$out" | grep -E 'wired|settings'; }
wclean; mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$WD$" && grep -q "carplay_wired.so as well (carplay_wired)" /tmp/dio_preload.log && res "wired: wrapper preloads it after the map hook" PASS || { res "wired: wrapper preload" FAIL; cat /tmp/dio_preload.log; }
printf "${BW}carplay_phone=0\ncarplay_wired=1\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $WD && -f $WA ]] && echo "$out" | grep -q 'carplay wired:     ON (turns, recents' && echo "$out" | grep -q "skip identical:    $WD" && grep -q "add $WA" "$MOD_PATH/Backup/manifest.txt" && res "wired: carplay_wired=1 sets the bridge marker" PASS || { res "wired: carplay_wired=1" FAIL; echo "$out" | grep 'wired'; }
printf "${BW}carplay_phone=0\ncarplay_wired=2\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -x $WD && ! -f $WA ]] && echo "$out" | grep -q 'carplay wired:     MEASURE' && res "wired: back to 2 takes the bridge marker away" PASS || { res "wired: back to 2" FAIL; echo "$out" | grep 'wired'; }
touch $AC/carplay_wired_off; wclean; mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && out=$(mksh "$MOD_PATH/install.sh" 2>&1) && echo "$out" | grep -q "carplay wired:     WARN $AC/carplay_wired_off exists" && res "wired: carplay_wired_off keeps it out of the wrapper, installer warns" PASS || { res "wired: carplay_wired_off" FAIL; echo "$out" | grep 'wired'; }
rm -f $AC/carplay_wired_off
wclean; : > /tmp/carplay_wired_unresolved; mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so$" && grep -q "carplay_wired.so left out (/tmp/carplay_wired_unresolved" /tmp/dio_preload.log && res "wired: left out once it could not find Cinemo's functions" PASS || { res "wired: unresolved marker" FAIL; cat /tmp/dio_preload.log; }
wclean; cp /mnt/app/eso/bin/apps/dio_manager.real "$SCR/dio.real.keep"; printf '#!/bin/sh\necho "PRELOAD=$LD_PRELOAD"\nexit 7\n' > /mnt/app/eso/bin/apps/dio_manager.real
w1=$(mksh $DM 2>/dev/null); w2=$(mksh $DM 2>/dev/null); w3=$(mksh $DM 2>/dev/null); w4=$(mksh $DM 2>/dev/null); mksh $DM >/dev/null 2>&1; wrc=$?
[[ "$w1$w2$w3" == "PRELOAD=$AC/altscreen.so:$WD""PRELOAD=$AC/altscreen.so:$WD""PRELOAD=$AC/altscreen.so:$WD" && "$w4" == "PRELOAD=$AC/altscreen.so" && $wrc == 7 && "$(cat /tmp/carplay_wired_fails)" == 3 ]] && grep -q "early failure 3 of 3" /tmp/dio_preload.log && grep -q "carplay_wired.so left out (3 early failures" /tmp/dio_preload.log && res "wired: three early failures of dio_manager with it, then started without it" PASS || { res "wired: failure counter" FAIL; echo "$w1|$w2|$w3|$w4|$wrc"; cat /tmp/dio_preload.log; }
cp "$SCR/dio.real.keep" /mnt/app/eso/bin/apps/dio_manager.real; rm -f "$SCR/dio.real.keep"; echo 2 > /tmp/carplay_wired_fails
mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$WD$" && [[ ! -f /tmp/carplay_wired_fails ]] && res "wired: a good run forgets earlier failures" PASS || res "wired: counter reset" FAIL
echo garbage > /tmp/carplay_wired_fails; mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$WD$" && res "wired: a counter that is no number counts as none" PASS || res "wired: garbage counter" FAIL
wclean; printf '@cluster_cp\nsession_active:b:true\nroute_state:n:1\n' > /tmp/cluster_cp.state; mksh $DM >/dev/null 2>&1
[[ "$(cat /tmp/cluster_cp.state)" == "@cluster_cp
session_active:b:false" ]] && rm -f /tmp/cluster_cp.state && mksh $DM >/dev/null 2>&1 && [[ ! -f /tmp/cluster_cp.state ]] && res "wrapper: the last connection's turn state starts as no route, none is made" PASS || { res "wrapper: turn state reset" FAIL; cat /tmp/cluster_cp.state; }
printf "${BN}carplay_multitouch=0\ncarplay_phone=1\ncarplay_wired=2\n" > "$ST"; touch "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
wclean; mksh $DM 2>/dev/null | grep -q "PRELOAD=$AC/altscreen.so:$AC/carplay_phone.so:$AC/dio_cluster.so:$WD$" && res "wired: last, after the phone and the turn hook" PASS || { res "wired: order with phone and turns" FAIL; mksh $DM; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"
printf "${BW}carplay_phone=0\ncarplay_wired=3\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'settings:          WARN line ignored (no known key=value): carplay_wired=3' && [[ -x $WD && -f $WA ]] && echo "$out" | grep -q 'carplay wired:     ON (turns, recents' && res "wired: a value other than 0, 1 or 2 is named and ignored, the default counts" PASS || { res "wired: bad value" FAIL; echo "$out" | grep -E 'settings|wired'; }
printf "${BW}carplay_phone=0\ncarplay_wired=0\n" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; ls "$MOD_PATH/Backup" | grep -q '^carplay_wired.so.backup.' && res "wired: taken out with a backup" PASS || res "wired: backup" FAIL
printf "${BW}carplay_phone=0\ncarplay_wired=2\n" > "$ST"; mv "$WDS" "$WDS.away"; out=$(mksh "$MOD_PATH/install.sh" 2>&1); rc=$?; mv "$WDS.away" "$WDS"
[[ $rc == 0 && ! -f $WD ]] && echo "$out" | grep -q 'carplay wired:     OFF (carplay_wired/carplay_wired.so is not on the card)' && [[ "$(echo "$out" | tail -1)" == "Done." ]] && res "wired: hook missing on the card: left out, the install goes through" PASS || { res "wired: hook missing" FAIL; echo "$out" | grep 'wired'; }
mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; printf "${BW}carplay_phone=0\ncarplay_wired=1\ncarplay_map=0\n" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $WD && ! -f $WA ]] && echo "$out" | grep -q 'carplay wired:     OFF (it needs the CarPlay map' && res "wired: not without the CarPlay map, marker gone too" PASS || { res "wired: without the map" FAIL; echo "$out" | grep 'wired'; }
wclean
printf "${B}carplay_phone=0\ncarplay_phone_log=1\n" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1   # as the phone tests left it
printf "${B}cockpit_menu=0\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ -f $AC/cockpit_menu_off ]] && echo "$out" | grep -q 'cockpit menu:      OFF (cockpit_menu=0' && echo "$out" | grep -q 'settings:          settings.txt:.* cockpit_menu=0' && grep -q "add $AC/cockpit_menu_off" "$MOD_PATH/Backup/manifest.txt" && res "cockpit menu: cockpit_menu=0 sets the off marker" PASS || { res "cockpit menu: off marker" FAIL; echo "$out" | grep -E 'cockpit menu|settings'; }
mkdir -p /mnt/ota/modkit; printf 'turn_box=0\nhud_navigation=1\nrubbish\n' > /mnt/ota/modkit/cockpit_menu.txt; printf '1\n' > /mnt/ota/modkit/turn_box_on_map.txt; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'cockpit menu:      switched in the car: turn_box=0 hud_navigation=1 turn_box_on_map=1 (cockpit_menu=0: only' && res "cockpit menu: the log names what was switched in the car, menu off" PASS || { res "cockpit menu: switched in the car, menu off" FAIL; echo "$out" | grep 'cockpit menu'; }
printf "${B}cockpit_menu=1\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $AC/cockpit_menu_off ]] && echo "$out" | grep -q "cockpit menu:      ON (removed $AC/cockpit_menu_off)" && echo "$out" | grep -q 'cockpit menu:      switched in the car: turn_box=0 hud_navigation=1 turn_box_on_map=1 (these count until' && [[ -f /mnt/ota/modkit/cockpit_menu.txt ]] && res "cockpit menu: on again, the stored choices are kept and named" PASS || { res "cockpit menu: on again" FAIL; echo "$out" | grep 'cockpit menu'; }
printf "${B}" > "$ST"; rm -f /mnt/ota/modkit/cockpit_menu.txt /mnt/ota/modkit/turn_box_on_map.txt; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'cockpit menu:' && { res "cockpit menu: silent when nothing is set" FAIL; echo "$out" | grep 'cockpit menu'; } || res "cockpit menu: no line without the key and without stored choices" PASS
printf "${B}cockpit_menu=2\n" > "$ST"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'settings:          WARN line ignored (no known key=value): cockpit_menu=2' && [[ ! -f $AC/cockpit_menu_off ]] && res "cockpit menu: a value other than 0 or 1 is named and ignored" PASS || { res "cockpit menu: bad value" FAIL; echo "$out" | grep -E 'cockpit menu|settings'; }
printf "${B}" > "$ST"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
rm -f "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"   # from here on without a settings file again
echo "=== altscreen_conf.txt: tuning file from the card ==="
ACF=$AC/altscreen.conf; ACS="$SCR/fakesd/Mods/ClusterIntegration/altscreen_conf.txt"
printf '# Performance view\r\nlarge=500,155,940,370  # less high\r\nphys=384,144\r\nurl=maps:/car\r\nsmall=1,2,x,4\r\nPATH=/evil\r\nsport_small=54,155,480,370\r\nzoom_max=12\r\nzoom_per_view=0\r\n' > "$ACS"
out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == $'large=500,155,940,370\nphys=384,144\nsport_small=54,155,480,370\nzoom_max=12\nzoom_per_view=0' ]] && echo "$out" | grep -q 'altscreen conf:    WARN' && echo "$out" | grep -q 'altscreen conf:    large=500,155,940,370' && res "altscreen conf: only valid lines installed (CR, comments, unknown keys dropped)" PASS || res "altscreen conf: only valid lines installed" FAIL
grep -q "add $ACF" "$MOD_PATH/Backup/manifest.txt" && res "altscreen conf: recorded as add" PASS || res "altscreen conf: recorded as add" FAIL
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q "skip identical:    $ACF" && res "altscreen conf: unchanged file skipped by content" PASS || res "altscreen conf: unchanged file skipped" FAIL
printf 'large=500,155,940,350\n' > "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == 'large=500,155,940,350' ]] && echo "$out" | grep -q "backup target:     $ACF" && ! echo "$out" | grep -q 'altscreen conf:    WARN' && res "altscreen conf: changed file replaces the installed one, with backup" PASS || res "altscreen conf: changed file replaces the installed one" FAIL
rm -f "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == 'large=500,155,940,350' ]] && echo "$out" | grep -q 'large=500,155,940,350 (installed file, kept)' && res "altscreen conf: kept without altscreen_conf.txt" PASS || res "altscreen conf: kept without altscreen_conf.txt" FAIL
printf '# back to the defaults\n' > "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ ! -f $ACF ]] && echo "$out" | grep -q 'has no setting, removed' && ls "$MOD_PATH/Backup" | grep -q '^altscreen.conf.backup' && res "altscreen conf: file without a setting removes altscreen.conf" PASS || res "altscreen conf: file without a setting removes altscreen.conf" FAIL
out=$(mksh "$MOD_PATH/install.sh" 2>&1); echo "$out" | grep -q 'has no setting, the hook uses its defaults' && [[ ! -f $ACF ]] && res "altscreen conf: nothing to remove, defaults reported" PASS || res "altscreen conf: nothing to remove" FAIL
printf 'eta=0\nturncard=0  # the box in the cockpit shows it\nspeedlimit=1\neta=yes\n' > "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == $'eta=0\nturncard=0\nspeedlimit=1' ]] && echo "$out" | grep -q 'altscreen conf:    WARN' && res "altscreen conf: eta and turncard are known keys, a word as value is not" PASS || { res "altscreen conf: eta and turncard" FAIL; cat $ACF; }
printf 'ports=6200,7100\nports=six thousand\n' > "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == 'ports=6200,7100' ]] && echo "$out" | grep -q 'altscreen conf:    WARN' && res "altscreen conf: ports is a known key, numbers only" PASS || { res "altscreen conf: ports" FAIL; cat $ACF; }
printf 'max_fps=30\nmax_fps=fast\n' > "$ACS"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
[[ "$(cat $ACF)" == 'max_fps=30' ]] && echo "$out" | grep -q 'altscreen conf:    WARN' && res "altscreen conf: max_fps is a known key, numbers only" PASS || { res "altscreen conf: max_fps" FAIL; cat $ACF; }
printf '# back to the defaults\n' > "$ACS"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; [[ ! -f $ACF ]] || res "altscreen conf: clean-up after the eta test" FAIL
rm -f "$ACS"
touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q 'enable_carplay_altscreen.txt) needs the Audi JAR' && [[ ! -f $AC/altscreen.so ]] && res "altscreen: ignored and removed with enable_carplay.txt" PASS || res "altscreen: ignored with enable_carplay.txt" FAIL
rm -f "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1
rm -f "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
python3 -c "import json;c=json.load(open('$CFG'))['config'];print(('PASS' if c['mirror']['mode']=='fill' else 'FAIL')+' altscreen off: shipped mirror.mode back')"
[[ ! -f $AC/altscreen.so && ! -f $AC/altscreen_pf.sh && ! -f /mnt/app/eso/bin/apps/dio_manager.real ]] && echo "$out" | grep -q 'remove altscreen:' && res "altscreen off: files removed, stock dio_manager back" PASS || res "altscreen off: files removed" FAIL
echo "$out" | grep -q '^NOTE:              the CarPlay map was installed and this run took it out' && [[ "$(echo "$out" | tail -1)" == "Done." ]] && res "altscreen off without a word on the card: said at the end of the log, Done. stays last" PASS || res "altscreen off without a word on the card: NOTE at the end" FAIL
touch "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt"; out=$(mksh "$MOD_PATH/install.sh" 2>&1)
echo "$out" | grep -q '^NOTE:  ' && res "altscreen off: no NOTE on a run that takes nothing out" FAIL || res "altscreen off: no NOTE on a run that takes nothing out" PASS
echo "$out" | grep -q 'carplay turns:     ignored (carplay_turns needs the CarPlay map' && [[ ! -f $AC/carplay_turns ]] && res "carplay turns: ignored without the map hook" PASS || res "carplay turns: ignored without the map hook" FAIL
touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; rm -f "$MOD_PATH/Backup/manifest.txt"; mksh "$MOD_PATH/uninstall.sh" >/dev/null 2>&1
[[ ! -f $AC/carplay_turns ]] && res "carplay turns: uninstall removes the marker without a manifest" PASS || res "carplay turns: uninstall removes the marker" FAIL
printf 'carplay_wired=1\n' >> "$SCR/fakesd/Mods/ClusterIntegration/settings.txt"
mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; touch $AC/carplay_wired_off; touch $AC/multitouch_off $AC/carplay_phone_off $AC/carplay_phone_nomute $AC/carplay_phone_log $AC/cockpit_menu_off; mkdir -p /mnt/ota/modkit; printf 'turn_box=0\n' > /mnt/ota/modkit/cockpit_menu.txt; : > /mnt/ota/modkit/menu_off; rm -f "$MOD_PATH/Backup/manifest.txt"; out=$(mksh "$MOD_PATH/uninstall.sh" 2>&1)
[[ ! -f $AC/carplay_phone.so && ! -f $AC/carplay_phone_off && ! -f $PJ ]] && ls "$MOD_PATH/Backup" | grep -q '^carplay_phone.so.removed' && res "carplay phone: uninstall removes jar, hook and off marker, hook kept in Backup" PASS || { res "carplay phone: uninstall" FAIL; echo "$out" | grep -i phone; }
[[ ! -f $AC/carplay_phone_nomute && ! -f $AC/carplay_phone_log ]] && echo "$out" | grep -q "remove:            $AC/carplay_phone_nomute" && echo "$out" | grep -q "remove:            $AC/carplay_phone_log" && res "carplay phone: uninstall removes the no-mute and log markers" PASS || { res "carplay phone: uninstall, markers" FAIL; echo "$out" | grep phone; }
[[ ! -f $AC/multitouch.so && ! -f $AC/multitouch_off ]] && ls "$MOD_PATH/Backup" | grep -q '^multitouch.so.removed' && echo "$out" | grep -q "remove:            $AC/multitouch_off" && res "multitouch: uninstall removes hook and off marker, hook kept in Backup" PASS || { res "multitouch: uninstall" FAIL; echo "$out" | grep -i multitouch; }
[[ ! -f $AC/carplay_wired.so && ! -f $AC/carplay_wired_active && ! -f $AC/carplay_wired_off ]] && ls "$MOD_PATH/Backup" | grep -q '^carplay_wired.so.removed' && echo "$out" | grep -q "remove:            $AC/carplay_wired_active" && echo "$out" | grep -q "remove:            $AC/carplay_wired_off" && res "wired: uninstall removes hook, bridge and off marker, hook kept in Backup" PASS || { res "wired: uninstall" FAIL; echo "$out" | grep -i wired; ls $AC; }
[[ ! -f $AC/cockpit_menu_off && ! -f /mnt/ota/modkit/cockpit_menu.txt && ! -f /mnt/ota/modkit/menu_off ]] && echo "$out" | grep -q "remove:            /mnt/ota/modkit/cockpit_menu.txt" && echo "$out" | grep -q "remove:            /mnt/ota/modkit/menu_off" && echo "$out" | grep -q "remove:            $AC/cockpit_menu_off" && res "cockpit menu: uninstall removes the marker, the stored choices and menu_off" PASS || { res "cockpit menu: uninstall" FAIL; echo "$out" | grep -E 'cockpit|menu'; }
rm -f "$SCR/fakesd/Mods/ClusterIntegration/carplay_turns.txt" "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; setup MH2p_ER_AUG35_P2711 1 1
touch "$SCR/fakesd/Mods/ClusterIntegration/enable_carplay_altscreen.txt"; mksh "$MOD_PATH/install.sh" >/dev/null 2>&1; echo "phys=384,144" > $AC/altscreen.conf
out=$(mksh "$MOD_PATH/uninstall.sh" 2>&1); [[ ! -d $AC && "$(head -1 /mnt/app/eso/bin/apps/dio_manager)" != "#!/bin/ksh" ]] && ls "$MOD_PATH/Backup" | grep -q '^altscreen.conf.removed' && res "altscreen: uninstall removes everything, keeps altscreen.conf in Backup" PASS || res "altscreen: uninstall" FAIL
rm -rf /mnt/ota
rm -rf /mnt/app /fs /tmp/gal_preload.log /tmp/dio_preload.log
