#!/bin/ksh
#
# Copyright (c) 2026 fifthBro
# https://fifthbro.github.io
#
# Licensed under CC BY-NC-SA 4.0
# https://creativecommons.org/licenses/by-nc-sa/4.0/
# NOT FOR COMMERCIAL USE
#
# install.sh 
#
# Idempotent installer. Re-runs are safe.
# - Supported head units: Porsche PCM5 (OEM=PO, firmware 26xx/28xx, tested)
#   and Audi MH2p (OEM=AU, experimental). Other OEMs abort unless
#   Mods/ClusterIntegration/force_install.txt exists on the SD card.
# - settings.txt next to the Update/ folder on the SD card: one file with
#   key=value lines for the switches and the CarPlay map (see
#   settings.example.txt and the block that reads it below). A key in it wins
#   over the single file of the same meaning.
# - Marker files next to the Update/ folder on the SD card:
#     force_install.txt   skip the OEM / firmware gate
#     diag.txt            hook logs only, no cluster service injected,
#                         installed config set to turn-by-turn only
#     enable_carplay.txt  install the CarPlay hook and full JAR on Audi
#     enable_carplay_hook.txt  Audi: install the CarPlay hook (dio_manager
#                         wrapper + dio_cluster.so) but keep the Audi JAR; the
#                         CarPlay cluster integration is started from
#                         AndroidAuto2Subsystem, the stock CarPlayDSIManager
#                         keeps running CarPlay
#     enable_carplay_altscreen.txt  Audi: CarPlay map video in the cockpit
#                         (the iPhone's instrument-cluster stream, "altScreen"):
#                         installs altscreen.so, preloaded into dio_manager
#                         instead of dio_cluster.so, and altscreen_pf.sh, which
#                         the Persist script starts to open TCP 6031 in Audi's
#                         packet filter; sets mirror.mode "fill capture=h264".
#                         Built for libairplay 320.17.1 (MH2p_ER_AUG35_P2711);
#                         on any other build the hook passes everything through
#     altscreen_conf.txt  with enable_carplay_altscreen.txt: key=value lines
#                         for the CarPlay cockpit map (view areas per cockpit
#                         layout, physical size, zoom), installed as
#                         altscreen.conf; an empty file removes it again
#     config_overrides.txt  key=value lines applied to the installed
#                         cluster_config.json "config" block (e.g. forceRHD=true)
#     no_stub.txt         Audi: do not install the StorageMountHandler stand-in
#     gal_env.txt         GAL_CLUSTER_*=value lines exported to the Android
#                         Auto hook by the gal wrapper (insets, live logging)
#     daemon_log.txt      start the cluster daemon with verbose=2
#                         (cluster_daemon.log on USB or /tmp)
#     cockpit_size.txt    WIDTHxHEIGHT of the cockpit display (e.g. 1920x722)
#                         for cars where the daemon picks the wrong display
#     carplay_turns.txt   trial, with enable_carplay_altscreen.txt: load the
#                         turn-by-turn hook next to the map hook (wireless
#                         CarPlay), so CarPlay turn data reaches the JAR
#     carplay_phone.txt   the same as carplay_phone=1 (CarPlay calls in the
#                         cockpit; on without it on Audi P2711 and P2873)
#     hud_arrows.txt      the phone's next turn on the head-up display
#                         (hud-feed.log in the ModKit log folder says what the
#                         car answered); "2" in the file adds side streets.
#                         On Audi P2711 and P2873 it installs the navigation
#                         hook as well (the arrow needs it) and is on without
#                         the file; elsewhere the file turns on the street name
#     nav_box.txt         Audi P2711 and P2873: the phone's next turn in
#                         Audi's own cockpit box (hook in the navigation
#                         process, see navhook/navhook.sh). On without the
#                         file there since beta 5; turn_box=0 turns it off
#     nav_box_tabs.txt    file of the test packages, no longer read: no box
#                         while the cockpit shows the phone's map is the
#                         default, turn_box_on_map=1 puts it in every tab
#     nav_flag.txt        Audi P2711 and P2873: Audi's picture with the flag
#                         in place of the arrow for the last 200 m. On
#                         without the file there; destination_flag=0 turns
#                         it off
#     uninstall.txt       ModKit convention: run uninstall.sh instead
# - Copies JAR, cluster, gal_cluster.so, dio_cluster.so to their target dirs.
# - On Audi also installs Update/audi/ClusterIntegration_StorageMountHandler_
#   stub.jar, a no-op copy of a Porsche-only class the mod's Java code
#   constructs, unless the HMI image is seen to provide the class or
#   no_stub.txt exists.
# - Skips copies when the target file is identical to the source (by
#   content where the unit has a comparison tool, else by size, wc counts
#   and modification time).
# - Backs up any existing target before overwriting (timestamped, into
#   $MOD_PATH/Backup/).
# - Replaces /mnt/app/eso/bin/apps/gal with a wrapper script that sets
#   LD_PRELOAD=gal_cluster.so before execing the real gal binary.
#   The original binary is preserved at /mnt/app/eso/bin/apps/gal.real so
#   uninstall.sh can restore it. The original is copied to gal.real and the
#   wrapper renamed over gal, so gal is never missing; an existing gal.real is
#   checked against gal before it counts as the original.
# - Same for dio_manager.
# - Where the ModKit cannot set up its start at boot (another patch's start
#   script, "modkit boot" in the log) the CarPlay map and the turn animation
#   are left out; Android Auto is installed as usual.
# - A wrapper that could not be put in place is named at the end of the log
#   ("Done, with errors.", exit 5).
# - Writes Backup/manifest.txt (add / replace / swap / remove / override
#   lines with the backup path for each) as the record of what was changed.
#   uninstall.sh / rollback.sh restore the swapped binaries and remove the
#   mod's own files (its fixed list plus any "add" entries in the manifest
#   under the mod's own directories).
#

set -u

export MOD_PATH="${modPath:-${MOD_PATH:-}}"
[[ -z "$MOD_PATH" ]] && { print -u2 "ERROR: MOD_PATH not set"; exit 1; }

[[ ! -e /mnt/app ]] && mount -t qnx6 /dev/mnanda0t177.1 /mnt/app
mount -uw /mnt/app/

# The ModKit runs this script with a short PATH, and part of the unit's
# toolset lives under /mnt/app/armle (wc, awk and sed on an e-tron).
# Appended, never prepended, so the ModKit's own choices win.
export PATH="${PATH:-/bin:/usr/bin}:/mnt/app/armle/usr/bin:/mnt/app/armle/bin:/usr/bin:/bin"

# The MH2p QNX image carries a trimmed toolset: an e-tron has no tr, sum,
# cmp, od, cksum, md5sum, unzip or strings, and its grep has no -a. Only
# commands the upstream scripts already use are relied on unconditionally
# (awk, sed, cut, head, ls, cp, mv, rm, mkdir, chmod, dd, date, sync, slay,
# mount). Everything else is probed: a check that needs a missing tool is
# reported as skipped, never as a negative result, and file comparison
# degrades to a size check.
have() { whence "$1" >/dev/null 2>&1; }
TOOLS_MISSING=""
for t in grep find awk sed cut head wc sum cmp diff od dd; do
    have "$t" || TOOLS_MISSING="$TOOLS_MISSING $t"
done

# ---- file size and content comparison with whatever this unit offers ----
# Size: wc -c, or ls -l field 5 (the same in every POSIX ls) without wc.
file_size() {
    typeset sz
    sz=""
    if have wc; then sz=$(wc -c < "$1" 2>/dev/null | awk '{print $1}'); fi
    [[ "$sz" == +([0-9]) ]] || sz=$(ls -l "$1" 2>/dev/null | awk '{print $5}')
    [[ "$sz" == +([0-9]) ]] || sz=""
    print -r -- "$sz"
}
# Content: the first of cmp, diff, sum, cksum, md5sum, od, wc that exists
# and tells two small known files apart. wc is the weakest (byte, line and
# word counts, not a checksum) but it is binary-safe and the e-tron has it.
# FILE_CMP stays empty when none works.
same_content_with() { # TOOL A B: 0 same, 1 different, 2 could not compare
    typeset h1 h2
    h1=""; h2=""
    case "$1" in
        cmp)    cmp -s "$2" "$3" >/dev/null 2>&1
                case $? in 0) return 0 ;; 1) return 1 ;; *) return 2 ;; esac ;;
        diff)   diff "$2" "$3" >/dev/null 2>&1
                case $? in 0) return 0 ;; 1) return 1 ;; *) return 2 ;; esac ;;
        sum)    h1=$(sum < "$2" 2>/dev/null);    h2=$(sum < "$3" 2>/dev/null) ;;
        cksum)  h1=$(cksum < "$2" 2>/dev/null);  h2=$(cksum < "$3" 2>/dev/null) ;;
        md5sum) h1=$(md5sum < "$2" 2>/dev/null); h2=$(md5sum < "$3" 2>/dev/null) ;;
        od)     h1=$(od -An -v -tu1 "$2" 2>/dev/null | awk '{ for (i = 1; i <= NF; i++) h = (h * 31 + $i) % 4294967296 } END { print h + 0 }')
                h2=$(od -An -v -tu1 "$3" 2>/dev/null | awk '{ for (i = 1; i <= NF; i++) h = (h * 31 + $i) % 4294967296 } END { print h + 0 }') ;;
        wc)     h1=$(wc -l -w -c < "$2" 2>/dev/null | awk 'NF == 3 { print $1 "/" $2 "/" $3 }')
                h2=$(wc -l -w -c < "$3" 2>/dev/null | awk 'NF == 3 { print $1 "/" $2 "/" $3 }') ;;
        *)      return 2 ;;
    esac
    [[ -n "$h1" && -n "$h2" ]] || return 2
    [[ "$h1" == "$h2" ]] && return 0
    return 1
}
FILE_CMP=""
file_cmp_probe() {
    typeset t a b
    a="/tmp/cluster_cmp_a.$$"; b="/tmp/cluster_cmp_b.$$"
    print "cluster probe one" > "$a"; print "cluster probe two, longer" > "$b"
    for t in cmp diff sum cksum md5sum od wc; do
        have "$t" || continue
        same_content_with "$t" "$a" "$a"; [[ $? -eq 0 ]] || continue
        same_content_with "$t" "$a" "$b"; [[ $? -eq 1 ]] || continue
        FILE_CMP="$t"; break
    done
    rm -f "$a" "$b"
}
file_cmp_probe
# files_same A B: 0 = same size and content (as far as this unit can tell),
# 1 = different, 2 = same size but the content cannot be compared. Used to
# verify a backup copy: a FAT card stores times in 2-second steps, so a copy
# made there never carries the unit file's exact time, and times are not
# part of this check.
files_same() {
    typeset sz1 sz2
    [[ -f "$1" && -f "$2" ]] || return 1
    sz1=$(file_size "$1"); sz2=$(file_size "$2")
    [[ -n "$sz1" && -n "$sz2" && "$sz1" == "$sz2" ]] || return 1
    [[ -n "$FILE_CMP" ]] || return 2
    same_content_with "$FILE_CMP" "$1" "$2"
    case $? in 0) return 0 ;; 1) return 1 ;; *) return 2 ;; esac
}
# text_same A B: do two small text files hold the same lines? Shell built-ins
# only. For the files this script stages itself (gal_env, altscreen.conf):
# they are new on every run, so the time rule of files_identical cannot be
# used, and on a unit with only the wc fingerprint files_same takes a
# same-length edit (360 -> 390) for no change. Seen on an A6: a changed view
# area height was reported as "skip identical" and never reached the unit.
text_same() {
    typeset la lb ra rb
    [[ -f "$1" && -f "$2" ]] || return 1
    exec 5<"$1" 6<"$2"
    while :; do
        la=""; lb=""
        IFS= read -r la <&5; ra=$?
        IFS= read -r lb <&6; rb=$?
        if [[ $ra -ne 0 || $rb -ne 0 ]]; then
            exec 5<&- 6<&-
            [[ $ra -ne 0 && $rb -ne 0 && "$la" == "$lb" ]] && return 0
            return 1
        fi
        if [[ "$la" != "$lb" ]]; then
            exec 5<&- 6<&-
            return 1
        fi
    done
}
# files_identical SRC DST: is the unit's copy current? files_same plus,
# with only the wc fingerprint (counts, not a checksum: a same-length edit
# such as 2000 -> 3000 keeps it), the same modification time. Every install
# copy is cp -p from the card, which keeps the card file's time exactly, so
# an unchanged file matches and anything new on the card does not.
files_identical() {
    typeset rc
    files_same "$1" "$2"; rc=$?
    if [[ $rc -eq 0 && "$FILE_CMP" == wc ]]; then
        [[ "$1" -nt "$2" || "$1" -ot "$2" ]] && return 1
    fi
    return $rc
}

# ex: MH2p_US_PO416_P2870 (Porsche), MH2p_ER_AUG35_P2873 (Audi e-tron),
#     MH2p_ER_AU_P2873 (Audi units without a TYPE code, e.g. Q3/A1)
# The ModKit exports RELEASE_VERSION (same pc call) before running this
# script; use it when present. Run by hand over SSH, pc needs the HMI's
# library path and working directory and aborts without them, so a value
# set by the caller (export RELEASE_VERSION=MH2p_...) is taken as is.
if [[ -z "${RELEASE_VERSION:-}" ]]; then
    export RELEASE_VERSION=`/mnt/app/armle/usr/bin/pc b:46924065:401 2>/dev/null | cut -c 61- | sed ':a;N;$!ba;s/\n//g' | sed -e 's/\.//g' | sed -e 's/ //g'`
else
    export RELEASE_VERSION
fi
# AS, CN, ER, US, ...
export REGION="$(echo $RELEASE_VERSION | cut -d'_' -f2)"
# VW, AU, PO, LB, ...
export OEM="$(echo $RELEASE_VERSION | cut -d'_' -f3 | cut -b -2)"
# 416, 636, G33, G35, G36, ...
export TYPE="$(echo $RELEASE_VERSION | cut -d'_' -f3 | cut -b 3-)"
# 9830, 2870, ...
export SOFTWARE_VERSION="$(echo $RELEASE_VERSION | cut -d'_' -f4 | cut -b 2-)"

# Override marker. Create Mods/ClusterIntegration/force_install.txt on the
# SD card (next to the Update/ folder) to skip the OEM / firmware gate.
# Only for people who know their head unit is MH2p and accept the risk.
MOD_ROOT="${MOD_PATH%/*}"
FORCE_INSTALL=0
[[ -e "$MOD_ROOT/force_install.txt" ]] && FORCE_INSTALL=1

print "Head unit:        release=$RELEASE_VERSION oem=$OEM type=$TYPE region=$REGION sw=$SOFTWARE_VERSION force=$FORCE_INSTALL"
print "tools missing:    ${TOOLS_MISSING:- none}"
case "$FILE_CMP" in
    "")  print "file compare:      size only (no cmp, diff, sum, cksum, md5sum, od or wc on this unit)" ;;
    wc)  print "file compare:      wc (byte, line and word counts; no checksum tool on this unit)" ;;
    *)   print "file compare:      $FILE_CMP" ;;
esac

# One settings file. Mods/ClusterIntegration/settings.txt on the card holds
# key=value lines (see settings.example.txt) for everything the single files
# below switch, and for the CarPlay map. A key in settings.txt decides; for a
# key it does not name, the single file on the card counts as before
# (enable_carplay_altscreen.txt, nav_box.txt, ...), so a card set up for an
# earlier version keeps working. The files that start an action and are no
# setting stay files: uninstall.txt, force_install.txt, diag.txt.
#   carplay_map=0|1         enable_carplay_altscreen.txt
#   turn_box=0|1            nav_box.txt; on by default on Audi P2711 and P2873
#   turn_box_on_map=0|1     0, the default: no box while the cockpit shows the
#                           phone's map (nav_box_tabs.txt of the test packages)
#   hud_navigation=0|1|2    hud_arrows.txt (2 = side streets too); 1 by default
#                           on Audi P2711 and P2873
#   destination_flag=0|1    nav_flag.txt; on by default on Audi P2711 and P2873
#   turn_animation=0|1|M    the turn animation in Audi's box and on the
#                           head-up display: 1 = from 300 m before the turn,
#                           M = from M metres (20 to 5000), 0 = off. On by
#                           default where turn_box or hud_navigation is on by
#                           default (Audi P2711 and P2873 with Audi's navigation)
#   turn_animation_rename=0|1  with the turn animation: Audi's box and head-up
#                           display windows get names the display manager
#                           does not take (1, the default); 0 leaves them
#   carplay_turns=0|1       carplay_turns.txt; without the key it follows
#                           turn_box and hud_navigation
#   carplay_phone=0|1       carplay_phone.txt; CarPlay calls in the cockpit,
#                           on by default on Audi P2711 and P2873 (jar, and
#                           carplay_phone.so with the CarPlay map)
#   carplay_phone_log=0|1   carplay_phone_log.txt; the phone's logs (also on
#                           with diag.txt), off by default
#   carplay_multitouch=0|1  two fingers for CarPlay on the MMI screen (zoom,
#                           rotate and tilt in the map apps); on by default
#                           on Audi P2711 and P2873 (multitouch.so with the
#                           CarPlay map), 0 turns it off
#   carplay_wired=0|1|2     wired CarPlay with what wireless has (turns in the
#                           box and on the head-up display, recents,
#                           favourites, mute, EV routing): carplay_wired.so
#                           in dio_manager hands wired iAP2 to the hooks
#                           (marker cluster/carplay_wired_active). On by
#                           default on Audi P2711 and P2873 with the CarPlay
#                           map, nowhere else. 0 turns it off, 2 only
#                           measures (reads along, logs, changes nothing)
#   cockpit_size=WxH|auto   cockpit_size.txt
#   daemon_log=0|1          daemon_log.txt
#   carplay_park_sensors=0|1  park_sensors.txt; on by default on Audi P2711 and
#                           P2873 with the Audi JAR: CarPlay stays beside Audi's
#                           sensor popup and is back after the camera
#   park_auto_camera=0|1    park_auto_camera.txt; off by default (needs
#                           carplay_park_sensors): camera instead of the sensor
#                           popup when the sensors come by themselves
#   park_reverse_view=0|1   park_reverse_view.txt; off by default (needs
#                           carplay_park_sensors): rear view when reverse gear
#                           is engaged while the camera shows the front view;
#                           on anyway while park_auto_camera is on
#   cockpit_menu=0|1        the "Smartphone Cockpit" submenu of the cockpit's
#                           navigation menu, on by default; 0 = no submenu,
#                           and what its rows stored does not count
#   aa_view_insets=0|1      aa_view_insets.txt; Android Auto's cockpit map
#                           follows the cockpit view (aa_nav.so in gal sends
#                           the phone new insets, e.g. for the small window of
#                           the Performance layout); on by default; it froze
#                           Android Auto on one phone, 0 turns it off
#   aa_arrival=0|1          aa_arrival.txt; Android Auto's arrival time in
#                           Audi's box (on by default): aa_nav.so asks
#                           the phone as protocol 4.3 and translates its
#                           modern navigation messages for the old receiver;
#                           the menu's "Map: Audi" then hides Google's turn card
#   aa_arrival_line=0|1     with "Audi Only" in the cockpit menu Google's arrival
#                           line stays at the bottom of the map (1, default; the
#                           map with the area's own top and bottom); 0 pushes it
#                           below the cockpit, the car then sits lower (marker
#                           cluster/aa_arrival_line_off)
#   map_* and zoom_*        the keys of altscreen_conf.txt under plain names
SETTINGS_SRC="$MOD_ROOT/settings.txt"
SETTINGS_STAGE="/tmp/cluster_settings.$$"
SETTINGS_LIST=""
rm -f "$SETTINGS_STAGE"
if [[ -f "$SETTINGS_SRC" ]]; then
    awk '{ sub(/\r$/, ""); sub(/#.*$/, ""); gsub(/[ \t]/, "") }
         /^$/ { next }
         /^(carplay_map|turn_box|turn_box_on_map|destination_flag|carplay_turns|carplay_phone|carplay_phone_log|carplay_multitouch|daemon_log|carplay_park_sensors|turn_animation_rename|park_auto_camera|park_reverse_view|cockpit_menu|aa_view_insets|aa_arrival|aa_arrival_line)=[01]$/ { print; next }
         /^hud_navigation=[012]$/ { print; next }
         /^carplay_wired=[012]$/ { print; next }
         /^turn_animation=[0-9]+$/ { print; next }
         /^cockpit_size=([0-9]+[xX][0-9]+|auto)$/ { print tolower($0); next }
         /^(map_area_large|map_area_small|map_area_sport_large|map_area_sport_small|map_area_sport_wide|map_size_mm|map_turn_card|map_arrival_line|map_speed_limit|map_ports|map_keyframe_ms|map_max_fps|map_view_anim_ms|map_view_adjacent|zoom_invert|zoom_restore|zoom_per_view|zoom_max|zoom_step_ms)=[0-9]+(,[0-9]+)*$/ { print; next }
         { print "BAD=" $0 }' "$SETTINGS_SRC" > "$SETTINGS_STAGE" 2>/dev/null
    while IFS='=' read -r SETTINGS_K SETTINGS_V; do
        case "$SETTINGS_K" in
            "") ;;
            BAD) print "settings:          WARN line ignored (no known key=value): $SETTINGS_V" ;;
            *)   eval "SET_$SETTINGS_K=\$SETTINGS_V"; SETTINGS_LIST="$SETTINGS_LIST $SETTINGS_K=$SETTINGS_V" ;;
        esac
    done < "$SETTINGS_STAGE"
    rm -f "$SETTINGS_STAGE"
    print "settings:          settings.txt:${SETTINGS_LIST:- no setting}"
else
    print "settings:          no settings.txt on the card, the single files count (settings.example.txt shows the file)"
fi
# card_switch KEY FILE [DEFAULT]: is the switch on? settings.txt decides when
# it names the key, otherwise the single file on the card, otherwise DEFAULT
# (1 = on; off when left out).
card_switch() {
    typeset v
    eval "v=\${SET_$1:-}"
    if [[ -n "$v" ]]; then
        [[ "$v" != 0 ]]
        return
    fi
    [[ -e "$MOD_ROOT/$2" ]] && return 0
    [[ "${3:-0}" == 1 ]]
}
# What is on without a word from the card (since beta 5): on Audi software
# P2711 and P2873, the two the navigation hook knows, the phone's next turn in
# Audi's box, on the head-up display, and the flag near the destination. They
# ran on an A6 C8 and a Q8 (P2711) and an S6 C8 (P2873). Anywhere else they
# stay off until asked for: there the hook is not installed, and the head-up
# display's street name alone has not been seen on such a unit. To turn them
# off: turn_box=0, hud_navigation=0, destination_flag=0 in settings.txt.
NAV_DEFAULT=0
[[ "$OEM" == "AU" && ( "$SOFTWARE_VERSION" == 2711 || "$SOFTWARE_VERSION" == 2873 ) ]] && NAV_DEFAULT=1
WANT_MAP=0;   card_switch carplay_map enable_carplay_altscreen.txt && WANT_MAP=1
WANT_BOX=0;   card_switch turn_box nav_box.txt $NAV_DEFAULT && WANT_BOX=1
WANT_FLAG=0;  card_switch destination_flag nav_flag.txt $NAV_DEFAULT && WANT_FLAG=1
WANT_DLOG=0;  card_switch daemon_log daemon_log.txt && WANT_DLOG=1
# The parking rule is on by default where it was checked (P2711, P2873);
# PARK_ASKED tells a word from the card apart from that default.
WANT_PARK=0;  card_switch carplay_park_sensors park_sensors.txt $NAV_DEFAULT && WANT_PARK=1
PARK_ASKED=0; card_switch carplay_park_sensors park_sensors.txt && PARK_ASKED=1
WANT_AUTOCAM=0; card_switch park_auto_camera park_auto_camera.txt && WANT_AUTOCAM=1
WANT_REVVIEW=0; card_switch park_reverse_view park_reverse_view.txt && WANT_REVVIEW=1
WANT_PHONE=0; card_switch carplay_phone carplay_phone.txt $NAV_DEFAULT && WANT_PHONE=1
WANT_PLOG=0;  card_switch carplay_phone_log carplay_phone_log.txt && WANT_PLOG=1
WANT_MT=0;    card_switch carplay_multitouch carplay_multitouch.txt $NAV_DEFAULT && WANT_MT=1
WANT_WIRED="${SET_carplay_wired:-$NAV_DEFAULT}"
WANT_AA_INSETS=0; card_switch aa_view_insets aa_view_insets.txt 1 && WANT_AA_INSETS=1
WANT_AA_ARRIVAL=0; card_switch aa_arrival aa_arrival.txt 1 && WANT_AA_ARRIVAL=1
WANT_AA_LINE=0; card_switch aa_arrival_line aa_arrival_line.txt 1 && WANT_AA_LINE=1
# head-up display: 0 off, 1 arrow, distance and road, 2 side streets too
WANT_HUD=$NAV_DEFAULT
if [[ -n "${SET_hud_navigation:-}" ]]; then
    WANT_HUD=$SET_hud_navigation
elif [[ -f "$MOD_ROOT/hud_arrows.txt" ]]; then
    WANT_HUD=1
    HUD_FIRST=""
    read HUD_FIRST < "$MOD_ROOT/hud_arrows.txt"
    case "$HUD_FIRST" in 2*) WANT_HUD=2 ;; esac
fi
# The box makes way for the phone's map unless told otherwise: the iPhone
# draws its own turn card there. turn_box_on_map=1 keeps the box in every tab.
WANT_TABS=1
if [[ -n "${SET_turn_box_on_map:-}" ]]; then
    [[ "$SET_turn_box_on_map" == 0 ]] || WANT_TABS=0
fi
print "settings:          in effect: turn_box=$WANT_BOX turn_box_on_map=$((1 - WANT_TABS)) hud_navigation=$WANT_HUD destination_flag=$WANT_FLAG (on by default on Audi P2711 and P2873: $NAV_DEFAULT)"
# CarPlay's turn data: asked for by name, or because the box or the head-up
# display would have nothing to show with CarPlay without it
WANT_TURNS=0; TURNS_ASKED=0
if [[ -n "${SET_carplay_turns:-}" ]]; then
    WANT_TURNS=$SET_carplay_turns; TURNS_ASKED=$SET_carplay_turns
elif [[ -e "$MOD_ROOT/carplay_turns.txt" ]]; then
    WANT_TURNS=1; TURNS_ASKED=1
elif [[ $WANT_BOX -eq 1 || $WANT_HUD -gt 0 ]]; then
    WANT_TURNS=1
fi

# Supported head units:
#   PO  Porsche PCM5 (MH2P) firmware 26xx / 28xx     - tested
#   AU  Audi MH2p firmware 26xx / 27xx / 28xx        - EXPERIMENTAL
#       Firmware build numbers are one VAG-wide counter. Public e-tron GE
#       strings are AUG35 P2711 / P2718 / K2716_1 / P2873; P2873 sits in the
#       same build window as the Porsche P2870/P2874 the hooks were built
#       against and is the best-case target. MY2021+ e-tron is MIB3 (3xxx)
#       and out of scope.
# Anything else aborts unless force_install.txt is present.
case "$OEM" in
    PO|AU)
        if [[ "$OEM" == "PO" ]]; then
            brand="Porsche"; range="26xx / 28xx"
            in_range=0
            [[ "$SOFTWARE_VERSION" == 26?? || "$SOFTWARE_VERSION" == 28?? ]] && in_range=1
        else
            brand="Audi"; range="26xx / 27xx / 28xx"
            in_range=0
            [[ "$SOFTWARE_VERSION" == 26?? || "$SOFTWARE_VERSION" == 27?? || "$SOFTWARE_VERSION" == 28?? ]] && in_range=1
        fi
        if [[ $in_range -eq 0 ]]; then
            if [[ $FORCE_INSTALL -eq 1 ]]; then
                print "WARNING: $brand firmware $RELEASE_VERSION outside tested range ($range), continuing because force_install.txt is present."
            else
                print "Firmware $RELEASE_VERSION not in supported range ($range). Aborting."
                print "To override, create Mods/ClusterIntegration/force_install.txt on the SD card."
                exit 0
            fi
        else
            print "$brand firmware $RELEASE_VERSION OK, installing..."
        fi
        if [[ "$OEM" == "AU" && "$SOFTWARE_VERSION" == 2711 && $WANT_MAP -eq 1 ]]; then
            # The CarPlay cockpit map (altScreen) was built and tested on
            # P2711 (A6 C8, EU and US units); the Porsche-window warning below
            # is about the Android Auto hooks and only confused its users.
            print "Audi P2711 with the CarPlay cockpit map: the build it was made and tested on (A6 C8, EU and US). Still a beta."
        elif [[ "$OEM" == "AU" ]]; then
            print "Audi support is EXPERIMENTAL: the JAR and native hooks were built against Porsche PCM5."
            if [[ "$SOFTWARE_VERSION" != 28?? ]]; then
                print "WARNING: Audi build $SOFTWARE_VERSION is outside the 28xx window the hooks were built against (P2873 is the closest known match). Run the diagnostic pass first."
            fi
        fi
        if [[ "$OEM" == "AU" ]]; then
            print "If Android Auto or CarPlay stop working: put uninstall.txt in Mods/ClusterIntegration/ and re-run the ModKit."
        fi
        ;;
    *)
        if [[ $FORCE_INSTALL -eq 1 ]]; then
            print "WARNING: unsupported head unit (OEM='$OEM', release='$RELEASE_VERSION'), continuing because force_install.txt is present."
        else
            print "Unsupported head unit (OEM='$OEM', release='$RELEASE_VERSION'). Aborting."
            print "Supported: Porsche (PO) firmware 26xx/28xx, Audi (AU, experimental)."
            print "To override, create Mods/ClusterIntegration/force_install.txt on the SD card."
            exit 0
        fi
        ;;
esac

JAR_DIR=/mnt/app/eso/hmi/lsd/jars
CLUSTER_DIR=/mnt/app/eso/bin/apps/cluster
APPS_DIR=/mnt/app/eso/bin/apps

# Preflight: refuse to touch anything if the MH2p layout we expect is not
# there. Protects against running on a head unit whose /mnt/app differs.
if [[ ! -d "$JAR_DIR" ]]; then
    print -u2 "ERROR: $JAR_DIR not found. This does not look like an MH2p HMI layout. Aborting before any change."
    exit 4
fi
if [[ ! -d "$APPS_DIR" ]]; then
    print -u2 "ERROR: $APPS_DIR not found. This does not look like an MH2p HMI layout. Aborting before any change."
    exit 4
fi
if [[ ! -f "$APPS_DIR/gal" && ! -f "$APPS_DIR/gal.real" ]]; then
    print "WARN: $APPS_DIR/gal not found. Android Auto cluster video hook cannot be installed on this unit; BAP turn-by-turn (JAR) will still be installed."
fi

# ---- Preflight: the ModKit's start at boot --------------------------------
# After the mods the ModKit puts its own script in place of the MMI's start
# program (/mnt/app/eso/bin/servicemgrmibhigh, the original becomes
# servicemgrmibhigh0); that script runs the mod's Persist/install.sh at every
# boot. When another patch already replaced the start program and keeps the
# original under another name, the ModKit stops after this script with
# "error: unknown patch state" in _ModKit_Update.log and nothing ever runs the
# mod's boot part (seen on an A6 C8 with a "Q3Team" patch, 2026-11-24). The
# boot part is what starts the cluster daemon and the turn animation when the
# unit starts. (The port of the CarPlay cockpit video is no longer the reason:
# since the hook build port1 it listens on a port Audi's filter passes anyway.)
# Android Auto does not need the boot part: its gal wrapper starts the daemon
# with the session. So on such a unit (BOOT_PART=0) the mod is installed for
# Android Auto as usual, and the two parts that only the boot part could
# bring up are left out, with a line each: the CarPlay map (nothing starts the
# daemon for CarPlay, and dio_manager stays Audi's) and the turn animation
# (turn_anim.sh). Until beta 6 the installer only warned at its end and
# installed the CarPlay map anyway, which could never show.
# The test is the ModKit's own (bytes 2 to 4 of the file are "ELF"). Where dd
# cannot read a file's first bytes the check says "skipped".
# This only looks; servicemgrmibhigh* is never touched.
HEAD_CHECK=1
[[ "$(dd if="$MOD_PATH/install.sh" bs=1 count=10 2>/dev/null)" == "#!/bin/ksh" ]] || HEAD_CHECK=0
SMG=/mnt/app/eso/bin/servicemgrmibhigh
is_program() {
    [[ -f "$1" ]] || return 1
    [[ "$(dd if="$1" bs=1 skip=1 count=3 2>/dev/null)" == "ELF" ]]
}
BOOT_PART=1
if [[ ! -f "$SMG" ]]; then
    print "modkit boot:       skipped ($SMG not found)"
elif [[ $HEAD_CHECK -eq 0 ]]; then
    print "modkit boot:       skipped (dd does not read a file's first bytes on this unit)"
elif is_program "$SMG" || is_program "${SMG}0"; then
    print "modkit boot:       OK (the ModKit starts the mod at boot)"
else
    BOOT_PART=0
    print "modkit boot:       WARN $SMG is the start script of another patch and there is no ${SMG}0; after this script the ModKit will stop with \"unknown patch state\" and never set up its start at boot"
    typeset smg_other
    for smg_other in "$SMG"?*; do
        is_program "$smg_other" && print "modkit boot:       the original start program seems to be $smg_other (left alone)"
    done
    print "modkit boot:       without the boot part nothing starts the cluster daemon and the turn animation when the unit starts. Android Auto is installed as usual (its wrapper starts the daemon with the session); the CarPlay map and the turn animation are left out, they could not show. The mod cannot work around the other patch"
fi

# CarPlay on Audi: two independent opt-ins. enable_carplay.txt installs the
# full JAR (shadows Audi's CarPlayDSIManager with the Porsche copy; known not
# to link on P2873) and the dio_manager hook. enable_carplay_hook.txt installs
# only the hook and keeps the Audi JAR from aa_only/, whose
# AndroidAuto2Subsystem starts the CarPlay cluster integration itself.
# Without either marker the Audi JAR is required; refuse to fall back to the
# full JAR.
CARPLAY_HOOK=1
FULL_JAR=1
if [[ "$OEM" == "AU" ]]; then
    [[ -e "$MOD_ROOT/enable_carplay.txt" ]] || FULL_JAR=0
    [[ -e "$MOD_ROOT/enable_carplay.txt" || -e "$MOD_ROOT/enable_carplay_hook.txt" ]] || CARPLAY_HOOK=0
fi
if [[ $FULL_JAR -eq 0 ]]; then
    # The Audi JAR has a fixed name since beta 6 (before: ClusterIntegration_v0034_..._aa.jar, after
    # the release it was derived from); an installed JAR of the old name goes with "remove old jar".
    AA_JAR="$MOD_PATH/aa_only/ClusterIntegration_Navigation.jar"
    if [[ ! -f "$AA_JAR" ]]; then
        print -u2 "ERROR: $AA_JAR not found. Aborting before any change."
        print -u2 "       This folder is part of the Audi (_audi.zip) package and of the tracked modkit/Mods tree; it is missing when the Porsche"
        print -u2 "       package is used with only the scripts copied over it. Extract the Audi zip to an empty card (or copy the whole"
        print -u2 "       modkit/Mods/ClusterIntegration folder), or create Mods/ClusterIntegration/enable_carplay.txt to install the full JAR instead."
        exit 4
    fi
    # The Audi JAR shows the video on displayable 62 (its DisplayManagerMIB2High
    # adds cluster contexts with 62 in place of the map's 33); the daemon built
    # for it posts there. The release daemon posts on 33 and would stay hidden.
    if [[ ! -f "$MOD_PATH/aa_only/cluster" ]]; then
        print -u2 "ERROR: $MOD_PATH/aa_only/cluster not found. Aborting before any change."
        print -u2 "       The Audi JAR needs the cluster daemon built next to it (modkit/build_sd_package.sh puts it into aa_only/);"
        print -u2 "       extract the whole Audi zip to an empty card."
        exit 4
    fi
fi

# CarPlay map video in the cockpit on Audi (enable_carplay_altscreen.txt).
# Needs the Audi JAR (KombiMapGuard switches the cockpit to the video and back)
# and the dio_manager wrapper, which preloads altscreen.so when it is installed.
ALTSCREEN=0
ALT_SRC="$MOD_PATH/altscreen"
if [[ "$OEM" == "AU" && $WANT_MAP -eq 1 ]]; then
    if [[ $FULL_JAR -eq 1 ]]; then
        print "WARN: the CarPlay map (carplay_map=1 or enable_carplay_altscreen.txt) needs the Audi JAR and is ignored while enable_carplay.txt is present."
    elif [[ $BOOT_PART -eq 0 ]]; then
        print "carplay altscreen: ignored (the ModKit has no start at boot on this unit, see the modkit boot lines: nothing would start the cluster daemon for CarPlay)"
    elif [[ ! -f "$ALT_SRC/altscreen.so" || ! -f "$ALT_SRC/altscreen_pf.sh" ]]; then
        print -u2 "ERROR: $ALT_SRC/altscreen.so or altscreen_pf.sh not found. Aborting before any change."
        print -u2 "       Extract the whole Audi zip to an empty card, or turn the CarPlay map off (carplay_map=0 in settings.txt, or delete enable_carplay_altscreen.txt)."
        exit 4
    else
        ALTSCREEN=1
        CARPLAY_HOOK=1
    fi
fi

# A cluster_config.json at the root of an inserted card or stick takes
# precedence over the installed copy for every reader (JAR, cluster daemon,
# gal hook). Warn, because config_overrides.txt and diag mode only touch the
# installed copy and would be ignored while that file is present.
typeset rootcfg
for rootcfg in /fs/usb0_0 /fs/usb1_0 /fs/sda0 /fs/sdb0; do
    if [[ -f "$rootcfg/cluster_config.json" ]]; then
        print "WARN: $rootcfg/cluster_config.json exists and overrides the installed config while inserted; config_overrides.txt and diag mode have no effect until it is removed."
    fi
done

NEW_JAR="$(ls -1t "$MOD_PATH"/ClusterIntegration_*.jar 2>/dev/null | head -1)"
[[ -z "$NEW_JAR" || ! -f "$NEW_JAR" ]] && {
    print -u2 "ERROR: no ClusterIntegration_*.jar in $MOD_PATH"
    exit 3
}

# ---- Which stock classes does this HMI image provide? --------------------
# The mod's AndroidAuto2Subsystem shadows the stock one and constructs
# de.audi.app.car.adi.legacy.sportchrono.StorageMountHandler, a Porsche-side
# class ("Sport Chrono"). Without that class the shadowed subsystem dies
# with NoClassDefFoundError and Android Auto stops working; on Audi the
# stand-in jar under Update/audi/ provides a no-op copy.
#
# Where the stock classes live: /ifs/lsd.jxe is what lsd.sh puts on the JVM
# boot class path (a J9 ROM class image); /mnt/app/eso/hmi/lsd/lsd.jar is a
# plain jar of the same code on the units seen so far; lsd/jars holds small
# plugin jars. Jar entry names sit uncompressed in the central directory,
# so a text search finds them, and only the last 8 MB of a big jar is
# searched (copied out with dd).
#
# The QNX grep on an e-tron has no -a and never matched inside a jar, so
# each candidate command is self-tested on the mod's own JAR (whose central
# directory lists the probe class, and does not list a made-up one) and the
# first that passes is used. With none, the checks are reported as skipped,
# never as "not found".
LSD_DIR=/mnt/app/eso/hmi/lsd
LSD_JXE=/ifs/lsd.jxe
BIN_SEARCH=""
bin_search() { # NEEDLE FILE: 0 match, 1 no match or error, 2 no usable command
    typeset rc
    [[ -f "$2" ]] || return 1
    case "$BIN_SEARCH" in
        grep-aq) grep -a -q "$1" "$2" 2>/dev/null; rc=$? ;;
        grep-q)  grep -q "$1" "$2" 2>/dev/null; rc=$? ;;
        grep)    grep "$1" "$2" >/dev/null 2>&1; rc=$? ;;
        awk)     awk -v n="$1" 'index($0, n) { f = 1; exit } END { exit !f }' "$2" 2>/dev/null; rc=$? ;;
        *)       return 2 ;;
    esac
    [[ $rc -eq 0 ]] && return 0
    return 1
}
bin_search_probe() {
    typeset cand yes no
    yes="de/audi/app/terminalmode/smartphone/androidauto2/AndroidAuto2Subsystem.class"
    no="de/audi/app/terminalmode/smartphone/androidauto2/NoSuchClassForTheProbe.class"
    for cand in grep-aq grep-q grep awk; do
        case "$cand" in grep*) have grep || continue ;; awk) have awk || continue ;; esac
        BIN_SEARCH="$cand"
        bin_search "$yes" "$NEW_JAR" || continue
        bin_search "$no" "$NEW_JAR" && continue
        return 0
    done
    BIN_SEARCH=""
    return 1
}
bin_search_probe
case "$BIN_SEARCH" in
    grep-aq)     print "binary search:     grep -a (self-test on ${NEW_JAR##*/} passed)" ;;
    grep-q|grep) print "binary search:     grep (self-test on ${NEW_JAR##*/} passed)" ;;
    awk)         print "binary search:     awk (self-test on ${NEW_JAR##*/} passed; grep cannot read a binary file on this unit)" ;;
    *)           print "binary search:     none (neither grep nor awk finds a class name inside ${NEW_JAR##*/} on this unit; class and symbol checks skipped)" ;;
esac

# Last 8 MB of lsd.jar (its central directory) copied to /tmp with dd, or
# the file itself when it is small or dd fails. Sets LSD_TAIL.
LSD_TAIL=""
lsd_jar_tail() {
    typeset sz skip
    [[ -f "$LSD_DIR/lsd.jar" ]] || return 1
    sz="$(file_size "$LSD_DIR/lsd.jar")"
    if [[ "$sz" == +([0-9]) && "$sz" -gt 8388608 ]]; then
        LSD_TAIL="/tmp/cluster_lsdtail.$$"
        skip=$(( (sz - 8388608) / 65536 ))
        if ! dd if="$LSD_DIR/lsd.jar" of="$LSD_TAIL" bs=65536 skip="$skip" >/dev/null 2>&1 || [[ ! -s "$LSD_TAIL" ]]; then
            rm -f "$LSD_TAIL"; LSD_TAIL="$LSD_DIR/lsd.jar"
        fi
    else
        LSD_TAIL="$LSD_DIR/lsd.jar"
    fi
    return 0
}
[[ -n "$BIN_SEARCH" ]] && lsd_jar_tail
# The JXE is searched in full, with grep only (awk is too slow on a file
# that size).
JXE_SEARCHED=0
case "$BIN_SEARCH" in grep*) [[ -f "$LSD_JXE" ]] && JXE_SEARCHED=1 ;; esac
SEARCHED="lsd/jars"
[[ -n "$LSD_TAIL" ]] && SEARCHED="lsd/lsd.jar, $SEARCHED"
[[ $JXE_SEARCHED -eq 1 ]] && SEARCHED="/ifs/lsd.jxe, $SEARCHED"

# find_stock_class CLASS (slash form, no .class): prints where it was found,
# returns 0 found, 1 not found, 2 skipped.
find_stock_class() {
    typeset hits j
    [[ -n "$BIN_SEARCH" ]] || return 2
    hits=""
    if [[ -n "$LSD_TAIL" ]]; then
        bin_search "$1.class" "$LSD_TAIL" && hits="$hits lsd/lsd.jar"
    fi
    if [[ $JXE_SEARCHED -eq 1 ]]; then
        bin_search "$1" "$LSD_JXE" && hits="$hits /ifs/lsd.jxe"
    fi
    for j in "$JAR_DIR"/*.jar "$JAR_DIR"/*/*.jar; do
        [[ -f "$j" ]] || continue
        case "$j" in */ClusterIntegration_*|*/AndroidAutoCluster_*) continue ;; esac
        bin_search "$1.class" "$j" && hits="$hits lsd/jars/${j#$JAR_DIR/}"
    done
    print -r -- "${hits# }"
    [[ -n "$hits" ]] && return 0
    return 1
}
AA_CLS=de/audi/app/terminalmode/smartphone/androidauto2/AndroidAuto2Subsystem
SM_CLS=de/audi/app/car/adi/legacy/sportchrono/StorageMountHandler
aa_where="$(find_stock_class "$AA_CLS")"; aa_rc=$?
sm_where="$(find_stock_class "$SM_CLS")"; sm_rc=$?
case $aa_rc in
    0) print "stock AA class:    AndroidAuto2Subsystem found in: $aa_where" ;;
    1) print "stock AA class:    AndroidAuto2Subsystem NOT found in $SEARCHED (the search cannot see this unit's class image; report this with the ModKit log)" ;;
    *) print "stock AA class:    skipped" ;;
esac
case $sm_rc in
    0) print "hmi class check:   StorageMountHandler found in: $sm_where" ;;
    1) print "hmi class check:   StorageMountHandler NOT found in $SEARCHED" ;;
    *) print "hmi class check:   skipped" ;;
esac
# The stock subsystem is the control: when it is not seen either, a
# negative result says nothing about the image and is treated as unknown.
if [[ $sm_rc -eq 1 && $aa_rc -ne 0 ]]; then
    print "hmi class check:   control class not found either, so this result is unreliable (treated as unknown)"
    sm_rc=2
fi
# A hit only in the JXE (searched by bare name, which a mere reference to
# the class also matches) while lsd.jar was searched and does not list the
# class is contradictory; treated as unknown so the stand-in stays.
if [[ $sm_rc -eq 0 && -n "$LSD_TAIL" && "$sm_where" == "/ifs/lsd.jxe" ]]; then
    print "hmi class check:   only /ifs/lsd.jxe matched (a reference matches too) while lsd/lsd.jar does not list the class; treated as unknown"
    sm_rc=2
fi

# Stand-in for StorageMountHandler (Audi only). Installed to $JAR_DIR, which
# lsd.sh puts on the boot class path ahead of lsd.jxe, so it is used only
# when no earlier entry provides the class; a real class in a plugin jar
# ahead of it would still win, and shadowing the JXE copy loses nothing the
# mod needs.
STUB_SRC="$MOD_PATH/audi/ClusterIntegration_StorageMountHandler_stub.jar"
STUB_DST="$JAR_DIR/${STUB_SRC##*/}"
INSTALL_STUB=0
if [[ "$OEM" == "AU" ]]; then
    if [[ -e "$MOD_ROOT/no_stub.txt" ]]; then
        print "stand-in class:    OFF (no_stub.txt present)"
    elif [[ $sm_rc -eq 0 ]]; then
        print "stand-in class:    not needed (this HMI image provides StorageMountHandler)"
    elif [[ ! -f "$STUB_SRC" ]]; then
        if [[ -f "$STUB_DST" ]]; then
            INSTALL_STUB=2
            print "stand-in class:    kept (${STUB_DST##*/} is already installed; the card has no audi/ folder to refresh it from)"
        else
            print -u2 "ERROR: $STUB_SRC not found and no stand-in is installed on this unit. Aborting before any change."
            print -u2 "       The shadowed AndroidAuto2Subsystem needs StorageMountHandler, which this HMI image was not seen to provide; without"
            print -u2 "       the stand-in jar Android Auto would stop working. Extract the Audi zip to an empty card (its Update/audi/ folder"
            print -u2 "       carries the jar), or create Mods/ClusterIntegration/no_stub.txt if you know the class exists on this unit."
            [[ -n "$LSD_TAIL" && "$LSD_TAIL" != "$LSD_DIR/lsd.jar" ]] && rm -f "$LSD_TAIL"
            exit 4
        fi
    else
        INSTALL_STUB=1
        if [[ $sm_rc -eq 1 ]]; then
            print "stand-in class:    ON (StorageMountHandler is not in this HMI image; ${STUB_SRC##*/} provides a no-op copy)"
        else
            print "stand-in class:    ON (presence of StorageMountHandler could not be checked; installed by default on Audi, create Mods/ClusterIntegration/no_stub.txt to skip it)"
        fi
    fi
elif [[ $sm_rc -eq 1 ]]; then
    print "WARNING: StorageMountHandler not found in this HMI image (OEM=$OEM); the mod's AndroidAuto2Subsystem needs it and the stand-in is only installed on Audi. Continuing (rollback is available)."
fi
# CarPlay beside the parking sensors (carplay_park_sensors, on by default on
# P2711 and P2873 since beta 6). Audi's HighPriorityResourceTracker takes the
# MMI screen from the phone for every parking display, also for the sensors
# alone, which Audi shows as a popup on the right half, and with CarPlay it
# jumps to the main menu, which is what the driver sees after the camera.
# ClusterIntegration_ParkSensors.jar replaces only the class that subscribes
# the tracker to the parking state: sensors alone leave CarPlay on screen,
# camera and park assist take it as before but without the jump, so CarPlay
# is back afterwards. The class was checked against P2711 and P2873 (same
# code there); elsewhere it stays off. Without the jar Audi's class runs
# unchanged.
PARK_SRC="$MOD_PATH/audi/ClusterIntegration_ParkSensors.jar"
PARK_DST="$JAR_DIR/${PARK_SRC##*/}"
PARK_ON=0
if [[ $WANT_PARK -eq 1 ]]; then
    if [[ "$OEM" != "AU" || ( "$SOFTWARE_VERSION" != 2711 && "$SOFTWARE_VERSION" != 2873 ) ]]; then
        print "carplay parking:   ignored (carplay_park_sensors works on Audi software P2711 and P2873 only, this is oem=$OEM sw=$SOFTWARE_VERSION)"
    elif [[ $FULL_JAR -eq 1 ]]; then
        [[ $PARK_ASKED -eq 1 ]] && print "carplay parking:   ignored (needs the Audi JAR; enable_carplay.txt selects the full JAR)"
    elif [[ ! -f "$PARK_SRC" ]]; then
        print "carplay parking:   ignored (${PARK_SRC##*/} is not on the card)"
    else
        PARK_ON=1
    fi
fi
# CarPlay calls in the cockpit (carplay_phone, on by default on Audi P2711 and
# P2873): the phone tab, the cockpit's call popup, the phone key, signal and
# provider. ClusterIntegration_Phone.jar replaces the Audi phone classes this
# needs; they were checked against P2711 and P2873 only, elsewhere it stays
# off. Without the jar Audi's phone runs unchanged. carplay_phone.so adds the
# iPhone's recents and mute through dio_manager; it goes in through the same
# wrapper as the map hook, so it needs the CarPlay map.
PHONE_JAR_SRC="$MOD_PATH/audi/ClusterIntegration_Phone.jar"
PHONE_JAR_DST="$JAR_DIR/${PHONE_JAR_SRC##*/}"
PHONE_SRC="$MOD_PATH/carplay_phone"
PHONE_ON=0
PHONE_NATIVE=0
if [[ $WANT_PHONE -eq 1 ]]; then
    if [[ "$OEM" != "AU" || ( "$SOFTWARE_VERSION" != 2711 && "$SOFTWARE_VERSION" != 2873 ) ]]; then
        print "carplay phone:     ignored (carplay_phone works on Audi software P2711 and P2873 only, this is oem=$OEM sw=$SOFTWARE_VERSION)"
    elif [[ $FULL_JAR -eq 1 ]]; then
        print "carplay phone:     ignored (needs the Audi JAR; enable_carplay.txt selects the full JAR)"
    elif [[ ! -f "$PHONE_JAR_SRC" ]]; then
        print "carplay phone:     ignored (${PHONE_JAR_SRC##*/} is not on the card)"
    else
        PHONE_ON=1
        if [[ $ALTSCREEN -eq 1 ]]; then
            if [[ ! -f "$PHONE_SRC/carplay_phone.so" ]]; then
                print -u2 "ERROR: $PHONE_SRC/carplay_phone.so not found. Aborting before any change."
                print -u2 "       Extract the whole Audi zip to an empty card, or turn the phone off (carplay_phone=0 in settings.txt)."
                exit 4
            fi
            PHONE_NATIVE=1
        fi
    fi
fi
# Two fingers for CarPlay on the MMI screen (carplay_multitouch, on by default
# on Audi P2711 and P2873): multitouch.so in dio_manager tells the iPhone a
# touch screen with two fingers, each with its number, and writes the touch
# reports in that form (the unit's own setting is one finger). It goes in
# through the same wrapper as the map hook, so it needs the CarPlay map. Zoom
# with two fingers ran in an A6 C8 on P2711; what it relies on in libairplay
# was read in the P2711 and P2873 builds. Elsewhere on Audi it stays off until
# carplay_multitouch=1 asks for it; a unit that hands the hook something else
# than expected keeps its own single finger.
MT_SRC="$MOD_PATH/multitouch/multitouch.so"
MT_ON=0
MT_WHY=""
if [[ $WANT_MT -eq 1 ]]; then
    if [[ "$OEM" != "AU" ]]; then
        MT_WHY="carplay_multitouch works on Audi only, this is oem=$OEM"
    elif [[ $ALTSCREEN -ne 1 ]]; then
        MT_WHY="it needs the CarPlay map: carplay_map=1 or enable_carplay_altscreen.txt"
    elif [[ ! -f "$MT_SRC" ]]; then
        MT_WHY="multitouch/${MT_SRC##*/} is not on the card"
    else
        MT_ON=1
    fi
fi
# Wired CarPlay with what wireless has (carplay_wired, on by default on Audi
# P2711 and P2873):
# carplay_wired.so in dio_manager hands wired iAP2, which runs through the
# Cinemo SDK there and not through libesoiap2, to the hooks that are already
# loaded (dio_cluster.so, carplay_phone.so, evroute.so). Audi software P2711
# and P2873 only: that is where dio_manager's two iAP2 services and the Cinemo
# functions the hook takes over were read (src/carplay_wired/check.sh).
# Driven with in an A6 C8 on P2711 (2026-12-29); on P2873 only checked against
# that software's files. 1 = bridge, 2 = measure only.
WIRED_SRC="$MOD_PATH/carplay_wired/carplay_wired.so"
WIRED_ON=0
WIRED_WHY=""
if [[ "$WANT_WIRED" != 0 ]]; then
    if [[ "$OEM" != "AU" || ( "$SOFTWARE_VERSION" != 2711 && "$SOFTWARE_VERSION" != 2873 ) ]]; then
        WIRED_WHY="carplay_wired works on Audi software P2711 and P2873 only, this is oem=$OEM sw=$SOFTWARE_VERSION"
    elif [[ $ALTSCREEN -ne 1 ]]; then
        WIRED_WHY="it needs the CarPlay map: carplay_map=1 or enable_carplay_altscreen.txt"
    elif [[ ! -f "$WIRED_SRC" ]]; then
        WIRED_WHY="carplay_wired/${WIRED_SRC##*/} is not on the card"
    else
        WIRED_ON="$WANT_WIRED"
    fi
fi

# ---- Preflight: what is at gal and dio_manager ------------------------------
# The mod keeps the unit's own program as NAME.real and puts its wrapper at
# NAME. Before a NAME.real counts as the original it is checked against what
# is at NAME now:
#   stock     no NAME.real, NAME is the unit's program (first install)
#   absent    neither is there (nothing to wrap)
#   wrapped   NAME.real is there, NAME is the mod's wrapper
#   resume    NAME.real is there, NAME is missing or the same program (an
#             install that was cut short); the wrapper goes in
#   newer     NAME.real is there, NAME is another program (ELF) and not the
#             wrapper: what a firmware update that replaced NAME leaves
#             behind. The program at NAME is what the unit runs, so it is
#             taken as the original; the old NAME.real goes to the card as
#             Backup/NAME.real.stale.<time> and is never started in its
#             place or put over the new program.
#   conflict  NAME.real is there, NAME differs from it and is neither the
#             wrapper nor a program (another mod's script?). Nobody can say
#             which of the two the unit needs.
#   orphan    NAME is the wrapper and its original is missing (or NAME.real
#             is a wrapper itself). Taking the wrapper for the original would
#             make it start itself and would overwrite the copy on the card.
# conflict and orphan stop the installer before any change; uninstall.sh
# clears an orphan from the card's copy. A wrapper is known by its first line
# (#!/bin/ksh), a program by ELF. Where dd cannot read a file's first bytes
# the check is skipped and NAME.real counts as before.
is_wrapper_script() {
    [[ -f "$1" ]] || return 1
    [[ "$(dd if="$1" bs=1 count=10 2>/dev/null)" == "#!/bin/ksh" ]]
}
wrapped_state() { # NAME
    typeset a r
    a="$APPS_DIR/$1"; r="$APPS_DIR/$1.real"
    if [[ $HEAD_CHECK -eq 0 ]]; then
        if [[ -f "$r" ]]; then print wrapped; elif [[ -f "$a" ]]; then print stock; else print absent; fi
    elif [[ -f "$r" ]] && is_wrapper_script "$r"; then
        # NAME.real is a wrapper, no original
        if is_program "$a"; then
            print newer
        elif [[ -f "$a" ]] && ! is_wrapper_script "$a"; then
            print conflict
        else
            print orphan
        fi
    elif [[ -f "$r" ]]; then
        if [[ ! -f "$a" ]]; then
            print resume
        elif is_wrapper_script "$a"; then
            print wrapped
        else
            files_same "$a" "$r"
            if [[ $? -ne 1 ]]; then
                print resume
            elif is_program "$a"; then
                print newer
            else
                print conflict
            fi
        fi
    elif [[ ! -f "$a" ]]; then
        print absent
    elif is_wrapper_script "$a"; then
        print orphan
    else
        print stock
    fi
}
[[ $HEAD_CHECK -eq 0 ]] && print "wrapper check:     skipped (dd does not read a file's first bytes on this unit; an existing .real counts as the original)"
typeset wname
for wname in gal dio_manager; do
    case "$(wrapped_state "$wname")" in
        newer)
            print "wrapper check:     $APPS_DIR/$wname is a program that differs from $APPS_DIR/$wname.real, the original the mod saved earlier (what a firmware update leaves); the program at $wname counts as the original, the old $wname.real goes to Backup/ on the card"
            ;;
        conflict)
            print -u2 "ERROR: $APPS_DIR/$wname is neither the mod's wrapper nor a program, and it differs from $APPS_DIR/$wname.real, the original the mod saved earlier. Aborting before any change."
            print -u2 "       Both files are left as they are. Another mod's script at $wname? This needs a look by hand: the unit's own program is $wname.real or one of Backup/$wname.original.* on the card."
            [[ -n "$LSD_TAIL" && "$LSD_TAIL" != "$LSD_DIR/lsd.jar" ]] && rm -f "$LSD_TAIL"
            exit 4
            ;;
        orphan)
            print -u2 "ERROR: $APPS_DIR/$wname is the mod's wrapper, but the original it starts ($wname.real) is missing or is a wrapper itself. Aborting before any change."
            print -u2 "       To clear it, put uninstall.txt in Mods/ClusterIntegration/ and run the card once (it puts the original back from Backup/$wname.real on the card it was installed from), then install again."
            [[ -n "$LSD_TAIL" && "$LSD_TAIL" != "$LSD_DIR/lsd.jar" ]] && rm -f "$LSD_TAIL"
            exit 4
            ;;
    esac
done

BACKUP_DIR="$MOD_PATH/Backup"
mkdir -p "$BACKUP_DIR" || {
    print -u2 "ERROR: cannot mkdir $BACKUP_DIR"
    [[ -n "$LSD_TAIL" && "$LSD_TAIL" != "$LSD_DIR/lsd.jar" ]] && rm -f "$LSD_TAIL"
    exit 2
}
mkdir -p "$CLUSTER_DIR"

ts() { date +"%Y%m%d_%H%M%S"; }

# Change manifest: one line per file the installer adds, replaces, swaps or
# removes, with the backup copy it made. Appended on every run so the
# history of the head unit's modifications stays on the SD card.
# Rollback = uninstall.sh (via uninstall.txt + ModKit, or Update/rollback.sh
# over SSH): restores gal/dio_manager from .real (or from Backup/ if .real
# is gone) and removes everything listed as "add".
MANIFEST="$BACKUP_DIR/manifest.txt"
RUN_TS="$(ts)"
note() { print "$RUN_TS $*" >> "$MANIFEST" 2>/dev/null; }
note "run   install $RELEASE_VERSION"

print "Slaying running processes before install..."
for proc in cluster gal gal.real dio_manager dio_manager.real maneuver_render; do
    slay -f "$proc" 2>/dev/null
    if [[ $? -eq 0 ]]; then
        print "slay:              $proc"
    fi
done
print ""

# cmp first; if identical skip. Otherwise backup any existing DST and copy.
install_file() {
    src="$1"; dst="$2"
    if [[ ! -f "$src" ]]; then
        print "missing source:    $src"
        return 1
    fi
    files_identical "$src" "$dst"
    if [[ $? -eq 0 ]]; then
        print "skip identical:    $dst"
        return 0
    fi
    if [[ -f "$dst" ]]; then
        bk="$BACKUP_DIR/${dst##*/}.backup.$(ts)"
        cp -p "$dst" "$bk" || { print -u2 "ERROR: backup failed: $dst"; return 2; }
        # Never overwrite a file whose backup is not a verified copy (the
        # size must match; the content too when this unit can compare it).
        files_same "$dst" "$bk"
        vrc=$?
        [[ $vrc -eq 1 ]] && { print -u2 "ERROR: backup verify failed: $bk"; rm -f "$bk"; return 2; }
        [[ $vrc -eq 2 ]] && print "backup verified:   by size only (no content comparison tool on this unit)"
        [[ $vrc -eq 0 && "$FILE_CMP" == wc ]] && print "backup verified:   by size, line and word counts (no checksum tool on this unit)"
        print "backup target:     $dst -> $bk"
        note "replace $dst backup=$bk"
    else
        note "add $dst"
    fi
    cp -p "$src" "$dst" || { print -u2 "ERROR: copy failed: $src -> $dst"; return 3; }
    print "install:           $dst"
}

# put_staged SRC DST text|file: DST gets SRC's content in one step. The copy
# is made next to DST as DST.new, made executable and compared with SRC (line
# by line for a script, with the unit's comparison for a program); only then
# it is renamed over DST. Both names are in one folder, so the rename swaps
# the name at once: DST is the old file or the new one, never missing and
# never half written. 0 = DST is SRC, 1 = DST is untouched.
put_staged() {
    typeset vrc
    rm -f "$2.new" 2>/dev/null
    if ! cp -p "$1" "$2.new" 2>/dev/null || ! chmod 755 "$2.new" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        return 1
    fi
    if [[ "$3" == text ]]; then
        text_same "$1" "$2.new"; vrc=$?
    else
        files_same "$1" "$2.new"; vrc=$?
    fi
    if [[ $vrc -eq 1 ]] || ! mv -f "$2.new" "$2" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        return 1
    fi
    return 0
}
# keep_original ACTIVE REAL: REAL becomes a verified copy of ACTIVE (content
# as far as this unit can compare, and the same mode, owner and group), made
# as REAL.new and renamed. ACTIVE is not touched, so the unit's program stays
# at its place all the time. 0 = REAL is there, 1 = nothing changed.
keep_original() {
    typeset vrc m1 m2
    rm -f "$2.new" 2>/dev/null
    if ! cp -p "$1" "$2.new" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        print -u2 "ERROR: could not copy $1 to $2.new (is /mnt/app full?); $1 is untouched"
        return 1
    fi
    files_same "$1" "$2.new"; vrc=$?
    if [[ $vrc -eq 1 ]]; then
        rm -f "$2.new" 2>/dev/null
        print -u2 "ERROR: the copy $2.new is not the same as $1; $1 is untouched"
        return 1
    fi
    m1=$(ls -l "$1" 2>/dev/null | awk '{ print $1, $3, $4; exit }')
    m2=$(ls -l "$2.new" 2>/dev/null | awk '{ print $1, $3, $4; exit }')
    if [[ -z "$m1" || "$m1" != "$m2" ]]; then
        rm -f "$2.new" 2>/dev/null
        print -u2 "ERROR: the copy $2.new has another mode or owner than $1 (${m2:-?} instead of ${m1:-?}); $1 is untouched"
        return 1
    fi
    if ! mv -f "$2.new" "$2" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        print -u2 "ERROR: could not rename $2.new to $2; $1 is untouched"
        return 1
    fi
    [[ $vrc -eq 2 ]] && print "copy verified:     by size only (no content comparison tool on this unit)"
    [[ $vrc -eq 0 && "$FILE_CMP" == wc ]] && print "copy verified:     by size, line and word counts (no checksum tool on this unit)"
    return 0
}

# retire_stale_real NAME: for the state "newer". The old NAME.real goes to
# the card as a verified copy and is removed from the unit; NAME, the program
# the unit runs, is not touched. 0 = NAME.real is gone, 1 = both left as they are.
retire_stale_real() {
    typeset real stale
    real="$APPS_DIR/$1.real"
    stale="$BACKUP_DIR/$1.real.stale.$(ts)"
    # the copy has to be this run's: a file left at that name from before
    # must not stand in for a cp that failed
    if ! cp -p "$real" "$stale" 2>/dev/null; then
        print -u2 "ERROR: could not copy the old $real to $stale; $APPS_DIR/$1 and $real left as they are"
        return 1
    fi
    files_same "$real" "$stale"
    if [[ $? -eq 1 ]]; then
        rm -f "$stale" 2>/dev/null
        print -u2 "ERROR: could not copy the old $real to $stale (the copy differs); $APPS_DIR/$1 and $real left as they are"
        return 1
    fi
    rm -f "$real" || return 1
    print "remove:            $real -> $stale (the older program; $APPS_DIR/$1 is the unit's program now)"
    note "remove $real backup=$stale (stale, $APPS_DIR/$1 kept)"
    return 0
}

# Put the wrapper script from $MOD_PATH/NAME in place of $APPS_DIR/NAME and
# keep the unit's program as $APPS_DIR/NAME.real, which the wrapper starts and
# uninstall.sh puts back. What is there is looked at first (wrapped_state, see
# the preflight). The unit's program never leaves its place: until beta 6 it
# was moved to NAME.real and the wrapper copied in afterwards, which left a
# moment with nothing at NAME. Now NAME.real is a verified copy made next to
# it, and the wrapper is made as NAME.new and renamed over NAME, so NAME is
# the program or the complete wrapper at every moment. Idempotent.
swap_binary_for_wrapper() {
    typeset state resume_what
    name="$1"
    wrapper_src="$MOD_PATH/$name"
    dst_active="$APPS_DIR/$name"
    dst_real="$APPS_DIR/${name}.real"
    local_real_backup="$BACKUP_DIR/${name}.real"

    if [[ ! -f "$wrapper_src" ]]; then
        print "missing wrapper:   $wrapper_src"
        return 1
    fi
    state="$(wrapped_state "$name")"
    case "$state" in
        absent)
            print -u2 "WARN: $dst_active not present — nothing to swap"
            return 0
            ;;
        conflict|orphan)
            # the preflight stops on these; here only if the files changed since
            print -u2 "ERROR: $dst_active and $dst_real do not fit together ($state); both left as they are, wrapper not installed"
            return 5
            ;;
        newer)
            # the program at NAME is the original now: a first install from here
            retire_stale_real "$name" || return 5
            state=stock
            ;;
    esac

    if [[ "$state" != stock ]]; then
        # wrapped, or an install that was cut short: the original is at .real
        # on the unit, never overwritten. Always refresh BOTH local backups
        # (stable-name + new timestamped) from it so the modkit Backup folder
        # always has a current copy of the real binary.
        cp -p "$dst_real" "$local_real_backup" && \
            print "backup .real:      $dst_real -> $local_real_backup"
        bk="$BACKUP_DIR/${name}.original.$(ts)"
        cp -p "$dst_real" "$bk" && \
            print "backup .real (ts): $dst_real -> $bk"
        if [[ "$state" == resume ]]; then
            resume_what="missing"
            [[ -f "$dst_active" ]] && resume_what="still the same program"
            print "resume install:    $dst_real is the unit's program already ($dst_active is $resume_what), the wrapper goes in"
        else
            files_identical "$wrapper_src" "$dst_active"
            if [[ $? -eq 0 ]]; then
                print "skip identical:    $dst_active (wrapper already current)"
                return 0
            fi
            bk="$BACKUP_DIR/${name}.wrapper.backup.$(ts)"
            cp -p "$dst_active" "$bk" 2>/dev/null && print "backup wrapper:    $dst_active -> $bk"
        fi
        if ! put_staged "$wrapper_src" "$dst_active" text; then
            print -u2 "ERROR: wrapper copy failed; $dst_active is as it was"
            return 2
        fi
        if [[ "$state" == resume ]]; then
            note "swap $dst_active original=$dst_real (resumed)"
            print "install wrapper:   $dst_active"
        else
            print "refresh wrapper:   $dst_active"
        fi
        return 0
    fi

    # first install: $dst_active is the unit's program.
    # Timestamped historical backup (each run gets its own).
    bk="$BACKUP_DIR/${name}.original.$(ts)"
    cp -p "$dst_active" "$bk" || { print -u2 "ERROR: backup of original $name failed"; return 2; }
    files_same "$dst_active" "$bk"
    vrc=$?
    [[ $vrc -eq 1 ]] && { print -u2 "ERROR: backup verify failed: $bk"; rm -f "$bk"; return 2; }
    [[ $vrc -eq 2 ]] && print "backup verified:   by size only (no content comparison tool on this unit)"
    [[ $vrc -eq 0 && "$FILE_CMP" == wc ]] && print "backup verified:   by size, line and word counts (no checksum tool on this unit)"
    print "backup original:   $dst_active -> $bk"
    # Stable-name local backup (always reflects the original binary content).
    cp -p "$dst_active" "$local_real_backup" && \
        print "backup .real:      $dst_active -> $local_real_backup"
    files_same "$dst_active" "$local_real_backup"
    [[ $? -eq 1 ]] && { print -u2 "ERROR: backup verify failed: $local_real_backup"; return 2; }
    # The original under its second name, while it stays where it is.
    keep_original "$dst_active" "$dst_real" || return 3
    print "preserve original: $dst_active -> $dst_real (a verified copy; $dst_active stays until the wrapper is renamed over it)"
    if ! put_staged "$wrapper_src" "$dst_active" text; then
        # back to a stock unit: the copy goes, the program never moved
        if [[ -f "$dst_active" ]] && ! is_wrapper_script "$dst_active"; then
            rm -f "$dst_real" 2>/dev/null
        fi
        print -u2 "ERROR: install wrapper failed; $dst_active is still the unit's program, nothing changed"
        return 4
    fi
    note "swap $dst_active original=$dst_real backup=$bk"
    print "install wrapper:   $dst_active"
}

# Java classes: on Audi without enable_carplay.txt install the Audi JAR
# (Update/aa_only/ClusterIntegration_Navigation.jar, built by modkit/build_sd_package.sh, presence
# checked in the preflight). It lacks the CarPlay DSI manager classes, so the
# stock CarPlayDSIManager stays in charge of CarPlay and only
# AndroidAuto2Subsystem is shadowed; that class also starts the CarPlay
# cluster integration (turn-by-turn over BAP, fed by the dio_manager hook
# when enable_carplay_hook.txt is set). The full JAR is used on Porsche and
# on Audi with enable_carplay.txt.
if [[ $FULL_JAR -eq 0 ]]; then
    NEW_JAR="$AA_JAR"
    if [[ $CARPLAY_HOOK -eq 1 ]]; then
        print "java classes:      Audi JAR (${NEW_JAR##*/}; CarPlay cluster integration started from AndroidAuto2Subsystem, stock CarPlayDSIManager kept)"
    else
        print "java classes:      Audi JAR (${NEW_JAR##*/}; CarPlay DSI manager not shadowed)"
    fi
else
    print "java classes:      full JAR (${NEW_JAR##*/})"
fi

# Remove any older versions of our jar so only the new one remains (the
# stand-in jar is handled separately below).
typeset j
for j in "$JAR_DIR"/ClusterIntegration_* "$JAR_DIR"/AndroidAutoCluster_*; do
    if [[ -f "$j" && "${j##*/}" != "${NEW_JAR##*/}" && "${j##*/}" != "${STUB_DST##*/}" && "${j##*/}" != "${PARK_DST##*/}" && "${j##*/}" != "${PHONE_JAR_DST##*/}" ]]; then
        bk="$BACKUP_DIR/${j##*/}.backup.$(ts)"
        cp -p "$j" "$bk" && rm -f "$j" && print "remove old jar:    $j -> $bk" && note "remove $j backup=$bk"
    fi
done

install_file "$NEW_JAR"                  "$JAR_DIR/${NEW_JAR##*/}"
if [[ $INSTALL_STUB -eq 1 ]]; then
    install_file "$STUB_SRC" "$STUB_DST"
elif [[ $INSTALL_STUB -eq 0 && -f "$STUB_DST" ]]; then
    bk="$BACKUP_DIR/${STUB_DST##*/}.backup.$(ts)"
    if cp -p "$STUB_DST" "$bk"; then
        rm -f "$STUB_DST" && print "remove stand-in:   $STUB_DST -> $bk" && note "remove $STUB_DST backup=$bk"
    else
        print -u2 "ERROR: could not back up $STUB_DST to $bk; stand-in left in place"
    fi
fi
if [[ $PARK_ON -eq 1 ]]; then
    install_file "$PARK_SRC" "$PARK_DST"
    print "carplay parking:   ON (CarPlay stays beside Audi's sensor popup and is back after the camera, no jump to the main menu; carplay_park_sensors=0 turns it off; active after the next MMI start, PARK: lines in cluster.log)"
elif [[ -f "$PARK_DST" ]]; then
    bk="$BACKUP_DIR/${PARK_DST##*/}.backup.$(ts)"
    if cp -p "$PARK_DST" "$bk"; then
        rm -f "$PARK_DST" && print "carplay parking:   removed $PARK_DST -> $bk (Audi's rule after the next MMI start)" && note "remove $PARK_DST backup=$bk"
    else
        print -u2 "ERROR: could not back up $PARK_DST to $bk; left in place"
    fi
elif [[ $WANT_PARK -eq 0 && $NAV_DEFAULT -eq 1 ]]; then
    print "carplay parking:   OFF (carplay_park_sensors=0; Audi's rule: the sensor popup takes the screen from CarPlay, the main menu after the camera)"
elif [[ $WANT_PARK -eq 0 ]]; then
    print "carplay parking:   OFF (works on Audi software P2711 and P2873 only)"
fi
if [[ $PHONE_ON -eq 1 ]]; then
    install_file "$PHONE_JAR_SRC" "$PHONE_JAR_DST"
    print "carplay phone:     ON (CarPlay calls in the cockpit: phone tab, call popup, phone key, signal; active after the next MMI start)"
elif [[ -f "$PHONE_JAR_DST" ]]; then
    bk="$BACKUP_DIR/${PHONE_JAR_DST##*/}.backup.$(ts)"
    if cp -p "$PHONE_JAR_DST" "$bk"; then
        rm -f "$PHONE_JAR_DST" && print "carplay phone:     removed $PHONE_JAR_DST -> $bk (Audi's phone after the next MMI start)" && note "remove $PHONE_JAR_DST backup=$bk"
    else
        print -u2 "ERROR: could not back up $PHONE_JAR_DST to $bk; left in place"
    fi
elif [[ $WANT_PHONE -eq 0 && "$OEM" == "AU" && ( "$SOFTWARE_VERSION" == 2711 || "$SOFTWARE_VERSION" == 2873 ) ]]; then
    print "carplay phone:     OFF (carplay_phone=0; without the line CarPlay calls show in the cockpit)"
fi
# Cluster daemon: with the Audi JAR the build next to it, which posts the
# video on displayable 62 (checked in the preflight); else the release daemon.
if [[ $FULL_JAR -eq 0 ]]; then
    CLUSTER_SRC="$MOD_PATH/aa_only/cluster"
    print "cluster daemon:    aa_only/cluster (video on displayable 62, for the Audi JAR)"
else
    CLUSTER_SRC="$MOD_PATH/cluster"
fi
install_file "$CLUSTER_SRC"              "$CLUSTER_DIR/cluster"
install_file "$MOD_PATH/gal_cluster.so"  "$CLUSTER_DIR/gal_cluster.so"
install_file "$MOD_PATH/dio_cluster.so"  "$CLUSTER_DIR/dio_cluster.so"

# cluster_config.json — read by Java (AA + CarPlay), cluster daemon, and
# gal_cluster.so at init time. Single source of truth for per-car settings.
# SD-card override path (/fs/sda0/cluster_config.json) takes precedence
# over this installed copy; readers fall through to defaults if neither
# exists. No longer embedded in the JAR.
install_file "$MOD_PATH/cluster_config.json" "$CLUSTER_DIR/cluster_config.json"

chmod 755 "$CLUSTER_DIR/cluster"        2>/dev/null
chmod 755 "$CLUSTER_DIR/gal_cluster.so" 2>/dev/null
chmod 755 "$CLUSTER_DIR/dio_cluster.so" 2>/dev/null
chmod 644 "$CLUSTER_DIR/cluster_config.json" 2>/dev/null

# apply_override KEY VALUE: set KEY in the top-level "config" block of the
# installed cluster_config.json. A plain KEY must start its own line inside
# that block (scalars such as forceRHD). BLOCK.KEY (mirror.mode,
# gal_h264.codecRes, gal_h264.zoomY, ...) sets a scalar inside the inline
# "mirror" / "gal_h264" object of the config block, which is what the
# readers use when carConfig has no entry for the car. carConfig,
# dynamicThresholds and countries are never touched here. The shipped file has
# CRLF line endings; they are dropped on rewrite so the block tracking and
# the JSON stay consistent. Returns 1 if the key was not found (file
# unchanged).
apply_override() {
    typeset cfg blk key
    cfg="$CLUSTER_DIR/cluster_config.json"
    case "$1" in
        *.*) blk="${1%%.*}"; key="${1#*.}" ;;
        *)   blk=""; key="$1" ;;
    esac
    if awk -v blk="$blk" -v key="$1" -v sub_key="$key" -v val="$2" '
        BEGIN { inblk = 0; done = 0 }
        { sub(/\r$/, "") }
        /^[ \t]*"config"[ \t]*:[ \t]*\{[ \t]*$/ { inblk = 1 }
        inblk && !done && blk == "" {
            pat = "^[ \t]*\"" key "\"[ \t]*:[ \t]*"
            if (match($0, pat)) {
                rest = substr($0, RLENGTH + 1)
                if (rest !~ /^[\[{]/) {
                    tail = rest
                    sub(/^[^,]*/, "", tail)
                    $0 = substr($0, 1, RLENGTH) val tail
                    done = 1
                }
            }
        }
        inblk && !done && blk != "" {
            pat = "^[ \t]*\"" blk "\"[ \t]*:[ \t]*[{]"
            if (match($0, pat)) {
                pat2 = "\"" sub_key "\"[ \t]*:[ \t]*"
                if (match($0, pat2)) {
                    pre = substr($0, 1, RSTART + RLENGTH - 1)
                    rest = substr($0, RSTART + RLENGTH)
                    if (rest !~ /^[\[{]/ && match(rest, /[,}]/)) {
                        $0 = pre val substr(rest, RSTART)
                        done = 1
                    }
                }
            }
        }
        inblk && /^[ \t]*\},?[ \t]*$/ { inblk = 0 }
        { print }
        END { if (!done) exit 3 }
    ' "$cfg" > "$cfg.ovr"; then
        mv -f "$cfg.ovr" "$cfg" && chmod 644 "$cfg" 2>/dev/null
        return 0
    fi
    rm -f "$cfg.ovr"
    return 1
}

# Audi: put the release's Porsche entries in carConfig out of reach. The JAR
# looks its settings up by "carClass_generation" and does not check the brand,
# so an Audi with the numbers of a Porsche got that car's settings instead of
# the Audi defaults below (gal_h264.mode "letter": the map only 1283 of 1920
# points wide). The entries stay in the file under another name; an entry that
# does not carry the release's Porsche name is an owner's own and is kept.
if [[ "$OEM" == "AU" ]]; then
    PCFG="$CLUSTER_DIR/cluster_config.json"
    if awk '
        BEGIN { n = 0; held = 0 }
        { sub(/\r$/, "") }
        held {
            if ($0 ~ /"name"[ \t]*:[ \t]*"(Cayenne E3|911 992|Panamera G2|Macan)"/) { sub(/"/, "\"porsche_", hold); n++ }
            print hold; held = 0
        }
        /^[ \t]*"(5_3|6_8|6_2|4_1)"[ \t]*:[ \t]*[{][ \t]*$/ { hold = $0; held = 1; next }
        { print }
        END { if (held) print hold; if (n == 0) exit 3 }
    ' "$PCFG" > "$PCFG.ovr"; then
        mv -f "$PCFG.ovr" "$PCFG" && chmod 644 "$PCFG" 2>/dev/null
        print "audi default:      Porsche entries in cluster_config.json set aside, the global values apply"
        note "override $PCFG carConfig Porsche entries renamed (audi default)"
    else
        rm -f "$PCFG.ovr"
        print "audi default:      no Porsche entries in cluster_config.json"
    fi
fi

# CarPlay map video in the cockpit (enable_carplay_altscreen.txt, checked in
# the preflight). The hook goes next to the daemon, the dio_manager wrapper
# preloads it whenever it is there, and the Persist script starts the packet
# filter script at every boot. With mirror.mode "fill capture=h264" the daemon
# decodes the hook's H.264 stream when CarPlay starts instead of mirroring the
# MMI screen. Without the marker, files left by an earlier run are removed, so
# the wrapper falls back to dio_cluster.so.
if [[ $ALTSCREEN -eq 1 ]]; then
    install_file "$ALT_SRC/altscreen.so"    "$CLUSTER_DIR/altscreen.so"
    install_file "$ALT_SRC/altscreen_pf.sh" "$CLUSTER_DIR/altscreen_pf.sh"
    chmod 755 "$CLUSTER_DIR/altscreen.so" "$CLUSTER_DIR/altscreen_pf.sh" 2>/dev/null
    if apply_override mirror.mode '"fill capture=h264"'; then
        note "override $CLUSTER_DIR/cluster_config.json mirror.mode=\"fill capture=h264\" (altscreen)"
        print "carplay altscreen: ON (altscreen.so in dio_manager, TCP 6031 opened at boot, mirror.mode \"fill capture=h264\")"
    else
        print "carplay altscreen: WARN could not set mirror.mode in cluster_config.json; the JAR sets it before every start anyway"
    fi
    [[ -f "$CLUSTER_DIR/altscreen_off" ]] && print "carplay altscreen: WARN $CLUSTER_DIR/altscreen_off exists, the hook stays passive until it is deleted"
    # Per-car tuning of the CarPlay cockpit map without a shell on the unit.
    # Two sources on the card: the map_* and zoom_* keys of settings.txt (under
    # the hook's own names here) and, as before, Mods/ClusterIntegration/
    # altscreen_conf.txt with key=value lines for the hook (see
    # altscreen_conf.example.txt). Together they become
    # $CLUSTER_DIR/altscreen.conf, which the hook reads at every connection; a
    # key in settings.txt wins over the same key in altscreen_conf.txt. When
    # the files on the card hold no setting for the map, an installed
    # altscreen.conf is removed, so the hook's defaults apply again. With
    # neither file on the card nothing is touched: an altscreen.conf made by
    # hand on the unit stays.
    ALT_CONF_SRC="$MOD_ROOT/altscreen_conf.txt"
    ALT_CONF_DST="$CLUSTER_DIR/altscreen.conf"
    ALT_CONF_STAGE="/tmp/cluster_altscreen_conf.$$"
    ALT_CONF_WHO=""
    rm -f "$ALT_CONF_STAGE" "$ALT_CONF_STAGE.2"
    if [[ -f "$ALT_CONF_SRC" ]]; then
        ALT_CONF_WHO="altscreen_conf.txt"
        awk '{ sub(/\r$/, ""); sub(/[ \t]*#.*$/, ""); gsub(/^[ \t]+|[ \t]+$/, "") }
             /^(phys|large|small|sport_large|sport_small|sport_wide|zoom_invert|zoom_restore|zoom_per_view|zoom_max|zoom_step_ms|speedlimit|eta|turncard|ports|keyframe_ms|max_fps|view_anim_ms|view_adjacent)=[0-9]+(,[0-9]+)*$/ { print; next }
             /./ { bad++ }
             END { exit (bad > 0 ? 1 : 0) }' "$ALT_CONF_SRC" > "$ALT_CONF_STAGE" 2>/dev/null
        [[ $? -ne 0 ]] && print "altscreen conf:    WARN altscreen_conf.txt has lines that are not key=numbers with a known key; they are ignored"
    fi
    if [[ -f "$SETTINGS_SRC" ]]; then
        ALT_CONF_WHO="${ALT_CONF_WHO:+$ALT_CONF_WHO and }settings.txt"
        for kv in $SETTINGS_LIST; do
            case "${kv%%=*}" in
                map_area_large)       print "large=${kv#*=}" ;;
                map_area_small)       print "small=${kv#*=}" ;;
                map_area_sport_large) print "sport_large=${kv#*=}" ;;
                map_area_sport_small) print "sport_small=${kv#*=}" ;;
                map_area_sport_wide)  print "sport_wide=${kv#*=}" ;;
                map_size_mm)          print "phys=${kv#*=}" ;;
                map_turn_card)        print "turncard=${kv#*=}" ;;
                map_arrival_line)     print "eta=${kv#*=}" ;;
                map_speed_limit)      print "speedlimit=${kv#*=}" ;;
                map_ports)            print "ports=${kv#*=}" ;;
                map_keyframe_ms)      print "keyframe_ms=${kv#*=}" ;;
                map_max_fps)          print "max_fps=${kv#*=}" ;;
                map_view_anim_ms)     print "view_anim_ms=${kv#*=}" ;;
                map_view_adjacent)    print "view_adjacent=${kv#*=}" ;;
                zoom_*)               print "$kv" ;;
            esac
        done >> "$ALT_CONF_STAGE"
        # one line per key: the last one wins, at the place of the first
        awk -F= '{ if (!($1 in v)) order[++n] = $1; v[$1] = $0 }
                 END { for (i = 1; i <= n; i++) print v[order[i]] }' "$ALT_CONF_STAGE" > "$ALT_CONF_STAGE.2" 2>/dev/null \
            && mv "$ALT_CONF_STAGE.2" "$ALT_CONF_STAGE"
    fi
    if [[ -n "$ALT_CONF_WHO" ]]; then
        if [[ -s "$ALT_CONF_STAGE" ]]; then
            # the staged file is new every run, so compare by content, not time
            text_same "$ALT_CONF_STAGE" "$ALT_CONF_DST"
            if [[ $? -eq 0 ]]; then
                print "skip identical:    $ALT_CONF_DST"
            else
                install_file "$ALT_CONF_STAGE" "$ALT_CONF_DST" && chmod 644 "$ALT_CONF_DST" 2>/dev/null
            fi
            awk '{ printf "altscreen conf:    %s\n", $0 }' "$ALT_CONF_DST"
        elif [[ -f "$ALT_CONF_DST" ]]; then
            bk="$BACKUP_DIR/altscreen.conf.backup.$(ts)"
            cp -p "$ALT_CONF_DST" "$bk" && rm -f "$ALT_CONF_DST" && print "altscreen conf:    $ALT_CONF_WHO has no setting, removed $ALT_CONF_DST -> $bk" && note "remove $ALT_CONF_DST backup=$bk"
        else
            print "altscreen conf:    $ALT_CONF_WHO has no setting, the hook uses its defaults"
        fi
    elif [[ -f "$ALT_CONF_DST" ]]; then
        awk '{ printf "altscreen conf:    %s (installed file, kept)\n", $0 }' "$ALT_CONF_DST"
    fi
    rm -f "$ALT_CONF_STAGE.2"
    rm -f "$ALT_CONF_STAGE"
else
    typeset af
    for af in altscreen.so altscreen_pf.sh; do
        if [[ -f "$CLUSTER_DIR/$af" ]]; then
            bk="$BACKUP_DIR/$af.backup.$(ts)"
            cp -p "$CLUSTER_DIR/$af" "$bk" && rm -f "$CLUSTER_DIR/$af" && print "remove altscreen:  $CLUSTER_DIR/$af -> $bk" && note "remove $CLUSTER_DIR/$af backup=$bk"
            # The map was on the car and the card says nothing about it (no carplay_map line, no
            # enable_carplay_altscreen.txt): said once more at the end of the log. A tester deleted the file,
            # left the line out and found map, turn hints and recent calls gone (S6 C8, 2026-12-09).
            [[ $af == altscreen.so && -z "${SET_carplay_map:-}" && $BOOT_PART -ne 0 ]] && MAP_TAKEN_OUT=1
        fi
    done
    if [[ "$OEM" == "AU" && $BOOT_PART -eq 0 ]]; then
        print "carplay altscreen: OFF (the ModKit has no start at boot on this unit)"
    elif [[ "$OEM" == "AU" ]]; then
        print "carplay altscreen: OFF (carplay_map=1 in Mods/ClusterIntegration/settings.txt turns on the CarPlay map video in the cockpit)"
    fi
fi

# Audi defaults for the Android Auto map video. The cluster entry built into
# gal_cluster.so (modkit/template/template.txt) lays the phone's UI out for a
# 1920x1080 frame of which the cockpit shows the centre rows, so the daemon
# has to fill and the hook has to ask the phone for 1080 (gal env below).
# With the shipped 720 / letter the map is a band with black bars and a hard
# right edge (seen on an A6 C8; an e-tron owner had set these by hand).
# config_overrides.txt is applied after this and wins.
if [[ "$OEM" == "AU" ]]; then
    for kv in 'gal_h264.codecRes=1080' 'gal_h264.mode="fill"' 'gal_h264.panY=0.0'; do
        if apply_override "${kv%%=*}" "${kv#*=}"; then
            print "audi default:      ${kv%%=*} = ${kv#*=}"
            note "override $CLUSTER_DIR/cluster_config.json $kv (audi default)"
        else
            print "audi default:      WARN could not set ${kv%%=*} in cluster_config.json"
        fi
    done
fi

# Per-car config overrides. Mods/ClusterIntegration/config_overrides.txt on
# the SD card holds "key=value" lines (value written as JSON: true, false,
# a number, or "a string"; '#' starts a comment). Each key is applied with
# apply_override above (scalar keys of the "config" block such as forceRHD,
# forceImperial, imperialSmallUnit, bargraphMode, enableMapRender,
# aaClusterMode, heartbeatInterval). Nested objects (mirror, gal_h264) and
# carConfig entries are not touched; use a carConfig entry in the installed
# file for those. Re-running without the file reinstalls the shipped config.
OVERRIDES="$MOD_ROOT/config_overrides.txt"
if [[ -f "$OVERRIDES" ]]; then
    # strip CR and '#' comments, keep key=value lines (awk only: no tr/grep)
    awk '{ sub(/\r$/, ""); sub(/[ \t]*#.*$/, ""); if (index($0, "=") > 0) print }' "$OVERRIDES" | while IFS='=' read -r k v; do
        k="$(print -r -- "$k" | sed -e 's/^[ 	]*//' -e 's/[ 	]*$//')"
        v="$(print -r -- "$v" | sed -e 's/^[ 	]*//' -e 's/[ 	]*$//')"
        [[ -z "$k" || -z "$v" ]] && continue
        case "$k" in
            +([A-Za-z0-9_])|+([A-Za-z0-9_]).+([A-Za-z0-9_])) ;;
            *) print "config override:   WARN '$k' is not a key name (letters, digits, _ and one dot), ignored"; continue ;;
        esac
        # value must be a JSON scalar: true, false, a number, or a quoted string
        vok=0
        case "$v" in
            true|false) vok=1 ;;
            +([0-9])|-+([0-9])|+([0-9]).+([0-9])|-+([0-9]).+([0-9])) vok=1 ;;
            \"*\")
                inner="${v#\"}"; inner="${inner%\"}"
                [[ "$inner" != *\"* ]] && vok=1
                ;;
        esac
        if [[ $vok -eq 0 ]]; then
            print "config override:   WARN '$k' value $v is not true/false, a number or a double-quoted string, ignored"
            continue
        fi
        if apply_override "$k" "$v"; then
            print "config override:   $k = $v"
            note "override $CLUSTER_DIR/cluster_config.json $k=$v"
        else
            print "config override:   WARN '$k' is not a scalar key of the config block (or of its mirror / gal_h264 object), ignored"
        fi
    done
fi

# Environment for the Android Auto hook. Mods/ClusterIntegration/gal_env.txt
# on the SD card holds GAL_CLUSTER_*=value lines (insets in codec-frame
# pixels, GAL_CLUSTER_LOG=1 for live logging, ...); the installer copies the
# valid lines to $CLUSTER_DIR/gal_env and the gal wrapper exports them before
# starting gal.real. On Audi GAL_CLUSTER_RES=1080 is added unless the file
# sets GAL_CLUSTER_RES itself (it goes with the gal_h264 defaults above).
# With nothing to install an installed gal_env is removed.
GAL_ENV_SRC="$MOD_ROOT/gal_env.txt"
GAL_ENV_DST="$CLUSTER_DIR/gal_env"
GAL_ENV_STAGE="/tmp/cluster_gal_env.$$"
rm -f "$GAL_ENV_STAGE"
if [[ -f "$GAL_ENV_SRC" ]]; then
    awk '{ sub(/\r$/, ""); sub(/[ \t]*#.*$/, ""); gsub(/^[ \t]+|[ \t]+$/, "") }
         /^GAL_CLUSTER_[A-Z0-9_]+=[A-Za-z0-9_.:\/-]*$/ { print; n++ }
         END { exit (n > 0 ? 0 : 1) }' "$GAL_ENV_SRC" > "$GAL_ENV_STAGE" 2>/dev/null
    [[ -s "$GAL_ENV_STAGE" ]] || print "gal env:           WARN gal_env.txt has no valid GAL_CLUSTER_NAME=value line, ignored"
fi
if [[ "$OEM" == "AU" ]]; then
    galres=0
    [[ -s "$GAL_ENV_STAGE" ]] && awk '/^GAL_CLUSTER_RES=/ { f = 1 } END { exit (f ? 0 : 1) }' "$GAL_ENV_STAGE" && galres=1
    if [[ $galres -eq 0 ]]; then
        print "GAL_CLUSTER_RES=1080" >> "$GAL_ENV_STAGE"
        print "audi default:      GAL_CLUSTER_RES=1080 (gal env)"
    fi
fi
if [[ -s "$GAL_ENV_STAGE" ]]; then
    # the staged file is new every run, so compare by content, not time
    text_same "$GAL_ENV_STAGE" "$GAL_ENV_DST"
    if [[ $? -eq 0 ]]; then
        print "skip identical:    $GAL_ENV_DST"
    else
        install_file "$GAL_ENV_STAGE" "$GAL_ENV_DST" && chmod 644 "$GAL_ENV_DST" 2>/dev/null
    fi
    awk '{ printf "gal env:           %s\n", $0 }' "$GAL_ENV_DST"
elif [[ -f "$GAL_ENV_DST" ]]; then
    bk="$BACKUP_DIR/gal_env.backup.$(ts)"
    cp -p "$GAL_ENV_DST" "$bk" && rm -f "$GAL_ENV_DST" && print "remove gal env:    $GAL_ENV_DST -> $bk" && note "remove $GAL_ENV_DST backup=$bk"
fi
rm -f "$GAL_ENV_STAGE"

# Daemon log. Mods/ClusterIntegration/daemon_log.txt on the card installs the
# marker $CLUSTER_DIR/daemon_verbose; the Persist script and the gal wrapper
# then start the cluster daemon with verbose=2 (cluster_daemon.log on the
# first writable USB stick, else /tmp, capped at 1 MB). Without the file the
# daemon runs quiet and an installed marker is removed.
DAEMON_LOG_DST="$CLUSTER_DIR/daemon_verbose"
if [[ $WANT_DLOG -eq 1 ]]; then
    if [[ ! -f "$DAEMON_LOG_DST" ]]; then
        : > "$DAEMON_LOG_DST" && note "add $DAEMON_LOG_DST"
    fi
    print "daemon log:        ON ($DAEMON_LOG_DST; cluster_daemon.log on USB or /tmp)"
elif [[ -f "$DAEMON_LOG_DST" ]]; then
    rm -f "$DAEMON_LOG_DST" && print "daemon log:        OFF (removed $DAEMON_LOG_DST)" && note "remove $DAEMON_LOG_DST"
else
    print "daemon log:        OFF (daemon_log=1 in settings.txt turns it on)"
fi

# Camera instead of the sensor popup (option, park_auto_camera=1). When the
# parking sensors come on by themselves while driving slowly, the class in
# ClusterIntegration_ParkSensors.jar presses Audi's camera button of the
# popup once (the same request to the parking control unit; the control
# unit decides). It looks for the marker $CLUSTER_DIR/park_auto_camera at
# every such moment, so it needs the parking jar (carplay_park_sensors).
AUTOCAM_DST="$CLUSTER_DIR/park_auto_camera"
if [[ $WANT_AUTOCAM -eq 1 && $PARK_ON -eq 1 ]]; then
    if [[ ! -f "$AUTOCAM_DST" ]]; then
        : > "$AUTOCAM_DST" && note "add $AUTOCAM_DST"
    fi
    print "park camera:       ON (camera instead of the sensor popup when the sensors come by themselves, like Audi's button in the popup; PARK: autocam lines in cluster.log)"
else
    [[ $WANT_AUTOCAM -eq 1 ]] && print "park camera:       ignored (park_auto_camera needs carplay_park_sensors=1 and its jar)"
    if [[ -f "$AUTOCAM_DST" ]]; then
        rm -f "$AUTOCAM_DST" && print "park camera:       OFF (removed $AUTOCAM_DST)" && note "remove $AUTOCAM_DST"
    elif [[ $WANT_AUTOCAM -eq 0 ]]; then
        print "park camera:       OFF (park_auto_camera=1 brings the camera instead of the sensor popup when the sensors come by themselves)"
    fi
fi

# Rear view in reverse gear (option, park_reverse_view=1, and always with the
# automatic camera). When the camera was opened by its button in the sensor
# popup (or by the automatic camera), the control unit keeps the front view
# in reverse gear. The class in ClusterIntegration_ParkSensors.jar then
# presses Audi's rear view button of the camera view once (the control unit
# decides); without either switch it only logs what it would do. It looks for
# $CLUSTER_DIR/park_reverse_view and the automatic camera's switch (marker or
# cockpit menu) at every such moment, so it needs the parking jar
# (carplay_park_sensors).
REVVIEW_DST="$CLUSTER_DIR/park_reverse_view"
if [[ $WANT_REVVIEW -eq 1 && $PARK_ON -eq 1 ]]; then
    if [[ ! -f "$REVVIEW_DST" ]]; then
        : > "$REVVIEW_DST" && note "add $REVVIEW_DST"
    fi
    print "park rear view:    ON (rear view when reverse gear is engaged while the camera shows the front view, like Audi's button in the camera view; PARK: reverse lines in cluster.log)"
elif [[ $WANT_AUTOCAM -eq 1 && $PARK_ON -eq 1 ]]; then
    [[ -f "$REVVIEW_DST" ]] && rm -f "$REVVIEW_DST" && note "remove $REVVIEW_DST"
    print "park rear view:    ON with the automatic camera (rear view when reverse gear is engaged while the camera shows the front view)"
else
    [[ $WANT_REVVIEW -eq 1 ]] && print "park rear view:    ignored (park_reverse_view needs carplay_park_sensors=1 and its jar)"
    if [[ -f "$REVVIEW_DST" ]]; then
        rm -f "$REVVIEW_DST" && print "park rear view:    OFF (removed $REVVIEW_DST)" && note "remove $REVVIEW_DST"
    elif [[ $WANT_REVVIEW -eq 0 ]]; then
        print "park rear view:    OFF (park_reverse_view=1 switches to the rear view when reverse gear is engaged with the camera on the front view; on anyway with the automatic camera, also from the cockpit menu)"
    fi
fi

# Cockpit size. The cluster daemon finds the size of the cockpit display by
# itself, and on some cars it takes the MMI screen instead (Audi Q3 with the
# Virtual Cockpit Plus: 1540x720 instead of 1920x722, so the picture ends at
# 1540 and the rest of the cockpit stays black). Mods/ClusterIntegration/
# cockpit_size.txt on the card holds WIDTHxHEIGHT (e.g. 1920x722); the
# installer writes it to $CLUSTER_DIR/daemon_size as "xres=W yres=H", and the
# Persist script and the gal wrapper start the daemon with that, which hands
# it to every picture process ("display size: WxH (from args, auto-detect
# skipped)" in cluster_daemon.log). Without a valid file an installed
# daemon_size is removed and the daemon detects the size again.
# Audi Q3 (software MH2p_.._AU_P...., every other Audi so far is ..AUG3x..):
# the daemon takes the narrower of the two displays, and on the Q3 that is the
# MMI (1540x720, the cockpit is 1920x722 in every Q3 log; A6: MMI 2820x720,
# cockpit 1920x722, so it is right there). Without a size from the card the
# installer therefore writes 1920x722 on a Q3; cockpit_size=auto in
# settings.txt keeps the daemon's own detection.
SIZE_SRC="$MOD_ROOT/cockpit_size.txt"
SIZE_DST="$CLUSTER_DIR/daemon_size"
SIZE_STAGE="/tmp/cluster_size.$$"
rm -f "$SIZE_STAGE"
SIZE_AWK='{ sub(/\r$/, ""); sub(/[ \t]*#.*$/, ""); gsub(/[ \t]/, "") }
         /^[0-9]+[xX][0-9]+$/ && !n {
             split(tolower($0), a, "x"); w = a[1] + 0; h = a[2] + 0
             if (w >= 64 && w <= 4096 && h >= 64 && h <= 4096) { printf "xres=%d yres=%d\n", w, h; n = 1 }
         }
         END { exit (n ? 0 : 1) }'
SIZE_FROM="cockpit_size.txt"
SIZE_AUTO=0
if [[ -n "${SET_cockpit_size:-}" ]]; then
    # settings.txt decides: a size, or "auto" for the daemon's own detection
    SIZE_FROM="cockpit_size in settings.txt"
    [[ "$SET_cockpit_size" == auto ]] && SIZE_AUTO=1
    if [[ "$SET_cockpit_size" != auto ]]; then
        print "$SET_cockpit_size" | awk "$SIZE_AWK" > "$SIZE_STAGE" 2>/dev/null
        [[ -s "$SIZE_STAGE" ]] || print "cockpit size:      WARN cockpit_size=$SET_cockpit_size in settings.txt is out of range (64 to 4096 each), ignored"
    fi
elif [[ -f "$SIZE_SRC" ]]; then
    awk "$SIZE_AWK" "$SIZE_SRC" > "$SIZE_STAGE" 2>/dev/null
    [[ -s "$SIZE_STAGE" ]] || print "cockpit size:      WARN cockpit_size.txt has no line like 1920x722 (64 to 4096 each), ignored"
fi
if [[ ! -s "$SIZE_STAGE" && $SIZE_AUTO -eq 0 ]]; then
    case "$RELEASE_VERSION" in
    MH2p_*_AU_P*)
        print "xres=1920 yres=722" > "$SIZE_STAGE" 2>/dev/null
        SIZE_FROM="Audi Q3 by its software $RELEASE_VERSION, cockpit_size=auto in settings.txt turns this off"
        ;;
    esac
fi
if [[ -s "$SIZE_STAGE" ]]; then
    # the staged file is new every run, so compare by content, not time
    text_same "$SIZE_STAGE" "$SIZE_DST"
    if [[ $? -eq 0 ]]; then
        print "skip identical:    $SIZE_DST"
    else
        install_file "$SIZE_STAGE" "$SIZE_DST" && chmod 644 "$SIZE_DST" 2>/dev/null
    fi
    awk -v from="$SIZE_FROM" '{ printf "cockpit size:      %s (%s; the daemon skips its own detection)\n", $0, from }' "$SIZE_DST"
elif [[ -f "$SIZE_DST" ]]; then
    rm -f "$SIZE_DST" && print "cockpit size:      detected by the daemon (removed $SIZE_DST)" && note "remove $SIZE_DST"
else
    print "cockpit size:      detected by the daemon (cockpit_size=1920x722 in settings.txt sets it)"
fi
rm -f "$SIZE_STAGE"

# Head-up display trial. Mods/ClusterIntegration/hud_arrows.txt on the card
# installs $CLUSTER_DIR/hud_feed; the Audi JAR's nav/HudTurnFeed then hands
# the phone's next turn (Android Auto, or CarPlay with the turn-by-turn hook)
# to the navigation's head-up display handler as well and writes hud-feed.log
# to the ModKit log folder. The file holds the level: 1 = arrow, distance and
# road, 2 = side streets too (a "2" as the first character of hud_arrows.txt).
# The JAR looks for the file when the MMI starts. Without hud_arrows.txt an
# installed hud_feed is removed and the JAR does nothing of this.
HUD_DST="$CLUSTER_DIR/hud_feed"
HUD_STAGE="/tmp/cluster_hud.$$"
rm -f "$HUD_STAGE"
if [[ $WANT_HUD -gt 0 ]]; then
    HUD_LEVEL=$WANT_HUD
    print "$HUD_LEVEL" > "$HUD_STAGE"
    text_same "$HUD_STAGE" "$HUD_DST"
    if [[ $? -eq 0 ]]; then
        print "skip identical:    $HUD_DST"
    else
        install_file "$HUD_STAGE" "$HUD_DST" && chmod 644 "$HUD_DST" 2>/dev/null
    fi
    print "hud arrows:        ON, level $HUD_LEVEL (trial; hud-feed.log in the ModKit log folder, active after the next MMI start)"
elif [[ -f "$HUD_DST" ]]; then
    rm -f "$HUD_DST" && print "hud arrows:        OFF (removed $HUD_DST)" && note "remove $HUD_DST"
else
    print "hud arrows:        OFF (trial; hud_navigation=1 in settings.txt turns it on)"
fi
rm -f "$HUD_STAGE"

# Turn animation in Audi's box and on the head-up display (turn_animation in
# settings.txt). On without a word from the card since beta 6, where the box
# or the head-up display's arrow is on by default (NAV_DEFAULT) and one of the
# two is wanted: it ran on an A6 C8 and a Q8 (P2711) and an S6 C8 (P2873), and
# without the box and without the head-up display nothing would show it.
# turn_animation=0 turns it off. maneuver_render (luka-dev's renderer, src/maneuver_render) holds
# the box's window, mirrors Audi's box and shows its animation while the JAR
# (nav/TurnAnimation) sends it the phone's turn, from the marker's distance on.
# turn_anim.sh, started by the Persist script at every boot, keeps it running.
# Audi only, and only where Audi's navigation brings libarcore.so (the box's
# annotation comes from it), or on the Asian firmware (ALPINE's navigation,
# lib/navi_hmi_t.so, no libarcore.so): there the renderer copies ALPINE's
# annotation (turn_anim.sh sets CR_BOX_AS), for the box only, and only with the
# box (turn_box) and the build of the navigation the hook blog.so knows (the
# same size check as navhook/navhook.sh). BoxAsTest showed a picture of ours in
# ALPINE's box on brian06100227's A6 (MH2p_AS_AUG35_P2873, 2026-12-15).
ANIM_SRC="$MOD_PATH/maneuver_render"
ANIM_DST="$CLUSTER_DIR/turn_anim"
ANIM_STAGE="/tmp/cluster_anim.$$"
rm -f "$ANIM_STAGE"
WANT_ANIM=0
ANIM_M=300
ANIM_ASKED=0
if [[ -n "${SET_turn_animation:-}" ]]; then
    ANIM_ASKED=1
    case "$SET_turn_animation" in
        0) ;;
        1) WANT_ANIM=1 ;;
        *) WANT_ANIM=1; ANIM_M=$SET_turn_animation ;;
    esac
elif [[ $NAV_DEFAULT -eq 1 && ( $WANT_BOX -eq 1 || $WANT_HUD -gt 0 ) ]]; then
    WANT_ANIM=1
fi
ANIM_WHY=""
ANIM_AS=0
ANIM_AS_SIZE=""
if [[ ! -f /mnt/app/navigation/libarcore.so && ! -f /mnt/app/navigation/libwatchdog.so && -f /mnt/app/navigation/lib/navi_hmi_t.so ]]; then
    ANIM_AS=1
    ANIM_AS_SIZE=$(ls -l /mnt/app/navigation/lib/navi_hmi_t.so 2>/dev/null | awk '{ print $5; exit }')
fi
if [[ $WANT_ANIM -eq 1 && ( $ANIM_M -lt 20 || $ANIM_M -gt 5000 ) ]]; then
    print "turn animation:    WARN turn_animation=$ANIM_M is not 1 or 20 to 5000 metres, 300 taken"
    ANIM_M=300
fi
if [[ $WANT_ANIM -eq 1 && "$OEM" != "AU" ]]; then
    print "turn animation:    ignored (Audi only)"
    WANT_ANIM=0
elif [[ $WANT_ANIM -eq 1 && $BOOT_PART -eq 0 ]]; then
    # turn_anim.sh is started by the boot part only
    if [[ $ANIM_ASKED -eq 1 ]]; then
        print "turn animation:    ignored (the ModKit has no start at boot on this unit, see the modkit boot lines: nothing would start the renderer)"
    else
        ANIM_WHY="the ModKit has no start at boot on this unit: nothing would start the renderer"
    fi
    WANT_ANIM=0
elif [[ $WANT_ANIM -eq 1 && $ANIM_AS -eq 1 && $WANT_BOX -ne 1 ]]; then
    if [[ $ANIM_ASKED -eq 1 ]]; then
        print "turn animation:    ignored (Asian firmware: the animation is shown in the cockpit box only, and turn_box=0)"
    else
        ANIM_WHY="Asian firmware: the animation is shown in the cockpit box only, and turn_box=0"
    fi
    WANT_ANIM=0
elif [[ $WANT_ANIM -eq 1 && $ANIM_AS -eq 1 && "$ANIM_AS_SIZE" != 2690244 ]]; then
    if [[ $ANIM_ASKED -eq 1 ]]; then
        print "turn animation:    ignored (Asian firmware: the navigation is not the build the hook was written for, ${ANIM_AS_SIZE:-?} bytes)"
    else
        ANIM_WHY="Asian firmware: the navigation is not the build the hook was written for, ${ANIM_AS_SIZE:-?} bytes"
    fi
    WANT_ANIM=0
elif [[ $WANT_ANIM -eq 1 && $ANIM_AS -eq 0 && ! -f /mnt/app/navigation/libarcore.so ]]; then
    # asked for: say that it cannot be; on by default only: simply not there
    if [[ $ANIM_ASKED -eq 1 ]]; then
        print "turn animation:    ignored (no Audi navigation on this unit: /mnt/app/navigation/libarcore.so is missing)"
    else
        ANIM_WHY="no Audi navigation on this unit: /mnt/app/navigation/libarcore.so is missing"
    fi
    WANT_ANIM=0
fi
if [[ $WANT_ANIM -eq 1 ]]; then
    install_file "$ANIM_SRC/maneuver_render" "$CLUSTER_DIR/maneuver_render"
    install_file "$ANIM_SRC/flag_atlas.rgba" "$CLUSTER_DIR/flag_atlas.rgba"
    install_file "$ANIM_SRC/turn_anim.sh" "$CLUSTER_DIR/turn_anim.sh"
    chmod 755 "$CLUSTER_DIR/maneuver_render" "$CLUSTER_DIR/turn_anim.sh" 2>/dev/null
    print "$ANIM_M" > "$ANIM_STAGE"
    text_same "$ANIM_STAGE" "$ANIM_DST"
    if [[ $? -eq 0 ]]; then
        print "skip identical:    $ANIM_DST"
    else
        install_file "$ANIM_STAGE" "$ANIM_DST" && chmod 644 "$ANIM_DST" 2>/dev/null
    fi
    if [[ $ANIM_AS -eq 1 ]]; then
        print "turn animation:    ON from $ANIM_M m (trial, Asian firmware: in the cockpit box, not on the head-up display; ALPINE's box mirrored otherwise, active after the next restart; /tmp/maneuver_render.log)"
    elif [[ $ANIM_ASKED -eq 1 ]]; then
        print "turn animation:    ON from $ANIM_M m (Audi's box mirrored otherwise, active after the next restart; /tmp/maneuver_render.log)"
    else
        print "turn animation:    ON from $ANIM_M m (on by default, turn_animation=0 in settings.txt turns it off; Audi's box mirrored otherwise, active after the next restart; /tmp/maneuver_render.log)"
    fi
else
    typeset an
    for an in maneuver_render flag_atlas.rgba turn_anim.sh; do
        if [[ -f "$CLUSTER_DIR/$an" ]]; then
            bk="$BACKUP_DIR/$an.backup.$(ts)"
            cp -p "$CLUSTER_DIR/$an" "$bk" && rm -f "$CLUSTER_DIR/$an" && print "remove animation:  $CLUSTER_DIR/$an -> $bk" && note "remove $CLUSTER_DIR/$an backup=$bk"
        fi
    done
    [[ -f "$ANIM_DST" ]] && rm -f "$ANIM_DST" && print "turn animation:    OFF (removed $ANIM_DST)" && note "remove $ANIM_DST"
    if [[ -n "$ANIM_WHY" ]]; then
        print "turn animation:    OFF ($ANIM_WHY)"
    elif [[ "${SET_turn_animation:-}" == 0 && "$OEM" == "AU" ]]; then
        print "turn animation:    OFF (turn_animation=0 in settings.txt)"
    elif [[ $ANIM_ASKED -eq 0 && "$OEM" == "AU" ]]; then
        print "turn animation:    OFF (on by default with turn_box or hud_navigation on Audi software P2711 and P2873; turn_animation=1 in settings.txt asks for it)"
    fi
fi
rm -f "$ANIM_STAGE"

# The iPhone's recents and mute for CarPlay calls (checked in the preflight).
# The dio_manager wrapper preloads carplay_phone.so after altscreen.so
# whenever it is there and cluster/carplay_phone_off is not.
PHONE_DST="$CLUSTER_DIR/carplay_phone.so"
if [[ $PHONE_NATIVE -eq 1 ]]; then
    install_file "$PHONE_SRC/carplay_phone.so" "$PHONE_DST"
    chmod 755 "$PHONE_DST" 2>/dev/null
    print "carplay phone:     recents and mute ON (carplay_phone.so in dio_manager, active after the next MMI start)"
    [[ -f "$CLUSTER_DIR/carplay_phone_off" ]] && print "carplay phone:     WARN $CLUSTER_DIR/carplay_phone_off exists, the hook stays passive until it is deleted"
else
    if [[ -f "$PHONE_DST" ]]; then
        bk="$BACKUP_DIR/carplay_phone.so.backup.$(ts)"
        cp -p "$PHONE_DST" "$bk" && rm -f "$PHONE_DST" && print "remove phone:      $PHONE_DST -> $bk" && note "remove $PHONE_DST backup=$bk"
    fi
    [[ $PHONE_ON -eq 1 ]] && print "carplay phone:     recents and mute OFF (they need the CarPlay map: carplay_map=1 or enable_carplay_altscreen.txt)"
fi
# Two fingers for CarPlay on the MMI screen (decided in the preflight). The
# dio_manager wrapper preloads multitouch.so next to altscreen.so whenever it
# is there and cluster/multitouch_off is not.
MT_DST="$CLUSTER_DIR/multitouch.so"
if [[ $MT_ON -eq 1 ]]; then
    install_file "$MT_SRC" "$MT_DST"
    chmod 755 "$MT_DST" 2>/dev/null
    print "multitouch:        ON (two fingers for CarPlay on the MMI screen, multitouch.so in dio_manager; active after the next MMI start)"
    [[ -f "$CLUSTER_DIR/multitouch_off" ]] && print "multitouch:        WARN $CLUSTER_DIR/multitouch_off exists, the hook is not loaded until it is deleted"
else
    if [[ -f "$MT_DST" ]]; then
        bk="$BACKUP_DIR/multitouch.so.backup.$(ts)"
        cp -p "$MT_DST" "$bk" && rm -f "$MT_DST" && print "remove multitouch: $MT_DST -> $bk" && note "remove $MT_DST backup=$bk"
    fi
    if [[ -n "$MT_WHY" ]]; then
        print "multitouch:        OFF ($MT_WHY)"
    elif [[ "${SET_carplay_multitouch:-}" == 0 ]]; then
        print "multitouch:        OFF (carplay_multitouch=0 in settings.txt)"
    elif [[ "$OEM" == "AU" && $ALTSCREEN -eq 1 ]]; then
        print "multitouch:        OFF (on by default on Audi software P2711 and P2873; carplay_multitouch=1 in settings.txt asks for it)"
    fi
fi
# Wired CarPlay (decided in the preflight). The dio_manager wrapper preloads
# carplay_wired.so as the last hook whenever it is there and
# cluster/carplay_wired_off is not; cluster/carplay_wired_active makes it
# bridge instead of measure.
WIRED_DST="$CLUSTER_DIR/carplay_wired.so"
WIRED_ACTIVE="$CLUSTER_DIR/carplay_wired_active"
if [[ "$WIRED_ON" != 0 ]]; then
    install_file "$WIRED_SRC" "$WIRED_DST"
    chmod 755 "$WIRED_DST" 2>/dev/null
    if [[ "$WIRED_ON" == 1 ]]; then
        [[ -f "$WIRED_ACTIVE" ]] || { : > "$WIRED_ACTIVE" && note "add $WIRED_ACTIVE"; }
        print "carplay wired:     ON (turns, recents, favourites, mute and EV routing by cable too; carplay_wired.so in dio_manager, active after the next MMI start; carplay_wired=0 in settings.txt turns it off)"
    else
        [[ -f "$WIRED_ACTIVE" ]] && rm -f "$WIRED_ACTIVE" && note "remove $WIRED_ACTIVE"
        print "carplay wired:     MEASURE (carplay_wired=2: reads wired iAP2 along and logs, changes nothing; carplay_wired.so in dio_manager, active after the next MMI start)"
    fi
    print "carplay wired:     logs /tmp/carplay_wired.log and carplay-wired.log in the ModKit log folder; off over SSH: touch $CLUSTER_DIR/carplay_wired_off"
    [[ -f "$CLUSTER_DIR/carplay_wired_off" ]] && print "carplay wired:     WARN $CLUSTER_DIR/carplay_wired_off exists, the hook is not loaded until it is deleted"
else
    if [[ -f "$WIRED_DST" ]]; then
        bk="$BACKUP_DIR/carplay_wired.so.backup.$(ts)"
        cp -p "$WIRED_DST" "$bk" && rm -f "$WIRED_DST" && print "remove wired:      $WIRED_DST -> $bk" && note "remove $WIRED_DST backup=$bk"
    fi
    [[ -f "$WIRED_ACTIVE" ]] && rm -f "$WIRED_ACTIVE" && note "remove $WIRED_ACTIVE"
    if [[ -n "$WIRED_WHY" ]]; then
        print "carplay wired:     OFF ($WIRED_WHY)"
    elif [[ "$OEM" == "AU" && ( "$SOFTWARE_VERSION" == 2711 || "$SOFTWARE_VERSION" == 2873 ) && $ALTSCREEN -eq 1 ]]; then
        print "carplay wired:     OFF (carplay_wired=0: no turns, recents, favourites or mute by cable)"
    fi
fi
# The phone's logs (carplay-phone.log in the ModKit log folder from the JAR,
# /tmp/carplay_phone.log from carplay_phone.so): only while this marker is
# there, set by carplay_phone_log=1 or diag.txt.
PHONE_LOG="$CLUSTER_DIR/carplay_phone_log"
if [[ $PHONE_ON -eq 1 && ( $WANT_PLOG -eq 1 || -e "$MOD_ROOT/diag.txt" ) ]]; then
    if [[ ! -f "$PHONE_LOG" ]]; then
        : > "$PHONE_LOG" && chmod 644 "$PHONE_LOG" && note "add $PHONE_LOG"
    fi
    print "carplay phone:     log ON (carplay-phone.log in the ModKit log folder, /tmp/carplay_phone.log; active after the next MMI start)"
elif [[ -f "$PHONE_LOG" ]]; then
    rm -f "$PHONE_LOG" && print "carplay phone:     log OFF (removed $PHONE_LOG)" && note "remove $PHONE_LOG"
fi

# The "Smartphone Cockpit" submenu of the cockpit's navigation menu (the Audi
# JAR's CarPlayMapMenu): its rows switch what is installed off and on while
# the car runs and store that in /mnt/ota/modkit/cockpit_menu.txt (ModSettings).
# cockpit_menu=0 leaves this marker: no submenu, and nothing stored counts.
# What was switched in the car is written down here, so that a log shows why
# a line of settings.txt has no effect at the moment.
MENU_OFF="$CLUSTER_DIR/cockpit_menu_off"
if [[ "${SET_cockpit_menu:-1}" == 0 && -d "$CLUSTER_DIR" ]]; then
    if [[ ! -f "$MENU_OFF" ]]; then
        : > "$MENU_OFF" && chmod 644 "$MENU_OFF" && note "add $MENU_OFF"
    fi
    print "cockpit menu:      OFF (cockpit_menu=0: no Smartphone Cockpit submenu, what its rows stored does not count; active after the next MMI start)"
elif [[ -f "$MENU_OFF" ]]; then
    rm -f "$MENU_OFF" && print "cockpit menu:      ON (removed $MENU_OFF)" && note "remove $MENU_OFF"
fi
MENU_SET=""
if [[ -f /mnt/ota/modkit/cockpit_menu.txt ]]; then
    while IFS= read -r MENU_LINE; do
        case "$MENU_LINE" in
            *=0|*=1) MENU_SET="$MENU_SET $MENU_LINE" ;;
        esac
    done < /mnt/ota/modkit/cockpit_menu.txt
fi
for MENU_KEY in carplay_map turn_box_on_map; do
    if [[ -f "/mnt/ota/modkit/$MENU_KEY.txt" ]]; then
        MENU_LINE=""
        read -r MENU_LINE < "/mnt/ota/modkit/$MENU_KEY.txt"
        case "$MENU_LINE" in
            0|1) [[ $MENU_KEY == carplay_map ]] && MENU_KEY="smartphone_map"; MENU_SET="$MENU_SET $MENU_KEY=$MENU_LINE" ;;
        esac
    fi
done
if [[ -n "$MENU_SET" ]]; then
    if [[ -f "$MENU_OFF" ]]; then
        print "cockpit menu:      switched in the car:$MENU_SET (cockpit_menu=0: only smartphone_map and turn_box_on_map count, they have rows in the navigation menu itself)"
    else
        print "cockpit menu:      switched in the car:$MENU_SET (these count until they are switched back in the cockpit menu; settings.txt decides what is installed)"
    fi
fi

# CarPlay turn data next to the cockpit map, trial. With the map hook
# installed the dio_manager wrapper preloads only altscreen.so, so the
# iPhone's route guidance never reaches the JAR. Mods/ClusterIntegration/
# carplay_turns.txt installs the marker $CLUSTER_DIR/carplay_turns, and the
# wrapper then preloads dio_cluster.so as well (the hooks take over different
# functions). Only with enable_carplay_altscreen.txt: without the map hook
# the wrapper loads dio_cluster.so alone anyway.
TURNS_DST="$CLUSTER_DIR/carplay_turns"
if [[ $WANT_TURNS -eq 1 && $ALTSCREEN -eq 1 ]]; then
    if [[ ! -f "$TURNS_DST" ]]; then
        : > "$TURNS_DST" && note "add $TURNS_DST"
    fi
    print "carplay turns:     ON (trial; dio_cluster.so is loaded next to altscreen.so, wireless CarPlay, active after the next MMI start)"
else
    [[ -f "$TURNS_DST" ]] && rm -f "$TURNS_DST" && print "carplay turns:     removed $TURNS_DST" && note "remove $TURNS_DST"
    if [[ $TURNS_ASKED -eq 1 ]]; then
        print "carplay turns:     ignored (carplay_turns needs the CarPlay map: carplay_map=1 or enable_carplay_altscreen.txt)"
    else
        print "carplay turns:     OFF (trial; comes with turn_box or hud_navigation next to the CarPlay map)"
    fi
fi

# The phone's next turn in Audi's own cockpit box (the picture next to the
# right dial) and on the head-up display, trial, Audi software P2711 and P2873
# (the two builds of the navigation program the hook knows; P2873 was read from
# a dump on 2026-11-27 and first ran on a car, an S6 C8, on 2026-11-28).
# Mods/ClusterIntegration/nav_box.txt installs the navigation hook (dog.so and
# one more dependency in the navigation's libwatchdog.so, see
# navhook/navhook.sh) and the three switches the Audi JAR's nav/HudTurnFeed and
# the hook read: komo_feed (the phone's turn goes to the navigation's
# renderer), komo_show (the box is shown without an Audi route) and komo_hook
# (the hook is armed). With CarPlay the turn data needs carplay_turns.txt as
# well. Without nav_box.txt and hud_arrows.txt, or where the hook cannot be
# installed, all of it is taken out again.
# The arrow on the head-up display (hud_arrows.txt above) comes from the same
# renderer and needs the hook as well, but not the box: with hud_arrows.txt
# alone the hook and komo_hook are installed and the two box switches are not.
# The JAR then asks for the scene in the head-up display's view only.
if [[ -f "$MOD_PATH/navhook/navhook.sh" ]]; then
    . "$MOD_PATH/navhook/navhook.sh"
    NAVBOX_ON=0
    NAVHOOK_ON=0
    NAVBOX_FW=0
    [[ "$OEM" == "AU" && ( "$SOFTWARE_VERSION" == 2711 || "$SOFTWARE_VERSION" == 2873 ) ]] && NAVBOX_FW=1
    if [[ ( $WANT_BOX -eq 1 || $WANT_HUD -gt 0 ) && $NAVBOX_FW -eq 1 ]]; then
        navhook_install && NAVHOOK_ON=1
    fi
    [[ $NAVHOOK_ON -eq 1 && $WANT_BOX -eq 1 ]] && NAVBOX_ON=1
    if [[ $NAVHOOK_ON -eq 1 ]]; then
        if [[ ! -f "$CLUSTER_DIR/komo_hook" ]]; then
            : > "$CLUSTER_DIR/komo_hook" && note "add $CLUSTER_DIR/komo_hook"
        fi
        rm -f "$NAVHOOK_FAILS" 2>/dev/null
    else
        [[ -f "$CLUSTER_DIR/komo_hook" ]] && rm -f "$CLUSTER_DIR/komo_hook" && print "nav box:           removed $CLUSTER_DIR/komo_hook" && note "remove $CLUSTER_DIR/komo_hook"
        navhook_remove
    fi
    if [[ $NAVBOX_ON -eq 1 ]]; then
        for NAVBOX_SW in komo_feed komo_show; do
            if [[ ! -f "$CLUSTER_DIR/$NAVBOX_SW" ]]; then
                : > "$CLUSTER_DIR/$NAVBOX_SW" && note "add $CLUSTER_DIR/$NAVBOX_SW"
            fi
        done
        print "nav box:           ON (trial; the phone's turn in Audi's cockpit box, active after the next MMI start; komo_hook.log in the ModKit log folder)"
    else
        for NAVBOX_SW in komo_feed komo_show; do
            [[ -f "$CLUSTER_DIR/$NAVBOX_SW" ]] && rm -f "$CLUSTER_DIR/$NAVBOX_SW" && print "nav box:           removed $CLUSTER_DIR/$NAVBOX_SW" && note "remove $CLUSTER_DIR/$NAVBOX_SW"
        done
        if [[ $WANT_BOX -eq 0 ]]; then
            print "nav box:           OFF (trial, Audi P2711 and P2873; turn_box=1 in settings.txt puts the phone's turn in Audi's cockpit box)"
        elif [[ $NAVBOX_FW -eq 0 ]]; then
            print "nav box:           ignored (turn_box works on Audi software P2711 and P2873 only, this is oem=$OEM sw=$SOFTWARE_VERSION)"
        fi
    fi
    # Two more switches, which the JAR looks at while it runs. komo_tab: the box
    # is taken away while the cockpit shows the phone's map and comes back in
    # the other tabs (nav_box_tabs.txt, needs the box). komo_dest: the
    # destination scene, Audi's picture with the flag, once the phone's next
    # manoeuvre is the arrival and 200 m away or nearer (nav_flag.txt, needs
    # the hook, so the box or the head-up display's arrow). A switch that is
    # there is left as it is: its content may be a setting made by hand.
    if [[ $WANT_TABS -eq 1 && $NAVBOX_ON -eq 1 ]]; then
        if [[ ! -f "$CLUSTER_DIR/komo_tab" ]]; then
            : > "$CLUSTER_DIR/komo_tab" && note "add $CLUSTER_DIR/komo_tab"
        fi
        print "nav box tabs:      ON (trial; no box while the cockpit shows the phone's map, the box in the other tabs)"
    else
        [[ -f "$CLUSTER_DIR/komo_tab" ]] && rm -f "$CLUSTER_DIR/komo_tab" && print "nav box tabs:      removed $CLUSTER_DIR/komo_tab" && note "remove $CLUSTER_DIR/komo_tab"
        if [[ $WANT_TABS -eq 1 && -n "${SET_turn_box_on_map:-}" ]]; then
            print "nav box tabs:      ignored (turn_box_on_map=0 needs the box in the cockpit, see the nav box line above)"
        elif [[ $NAVBOX_ON -eq 1 ]]; then
            print "nav box tabs:      OFF (turn_box_on_map=1: the box stays over the phone's map)"
        fi
    fi
    if [[ $WANT_FLAG -eq 1 && $NAVHOOK_ON -eq 1 ]]; then
        if [[ ! -f "$CLUSTER_DIR/komo_dest" ]]; then
            : > "$CLUSTER_DIR/komo_dest" && note "add $CLUSTER_DIR/komo_dest"
        fi
        print "nav flag:          ON (trial; Audi's picture with the flag for the last 200 m before the destination)"
    else
        [[ -f "$CLUSTER_DIR/komo_dest" ]] && rm -f "$CLUSTER_DIR/komo_dest" && print "nav flag:          removed $CLUSTER_DIR/komo_dest" && note "remove $CLUSTER_DIR/komo_dest"
        if [[ $WANT_FLAG -eq 1 ]]; then
            print "nav flag:          ignored (destination_flag needs the navigation hook: turn_box or hud_navigation on Audi software P2711 or P2873)"
        elif [[ $NAVHOOK_ON -eq 1 ]]; then
            print "nav flag:          OFF (trial; destination_flag=1 in settings.txt shows Audi's picture with the flag near the destination)"
        fi
    fi
    if [[ $WANT_HUD -gt 0 ]]; then
        if [[ $NAVHOOK_ON -eq 1 ]]; then
            NAVHUD_BOX=without
            [[ $NAVBOX_ON -eq 1 ]] && NAVHUD_BOX=with
            if [[ "$NAVHOOK_DEP" == blog.so ]]; then
                print "hud scene:         not yet on the Asian firmware (the hook blog.so handles the cockpit box only; the display keeps the street name)"
            else
                print "hud scene:         ON (the navigation hook draws the arrow on the head-up display, $NAVHUD_BOX the box in the cockpit)"
            fi
        elif [[ $NAVBOX_FW -eq 0 ]]; then
            print "hud scene:         OFF (the arrow on the head-up display needs the navigation hook, Audi software P2711 and P2873 only, this is oem=$OEM sw=$SOFTWARE_VERSION; the display keeps the street name)"
        else
            print "hud scene:         OFF (the navigation hook could not be installed, see the nav box lines above; the display keeps the street name)"
        fi
    fi
    # komo_rename: with the turn animation the hook gives Audi's box and
    # head-up display windows the names "A20" and "A60" (src/navhook/
    # id_rename.h). The display manager takes a window only under a number, so
    # the renderer's windows "20" and "60" are the only ones it shows and
    # Audi's cannot take the place back. Needs the hook and the animation: the
    # hook looks at the marker turn_anim as well and renames nothing without
    # it. turn_animation_rename=0 in settings.txt leaves Audi's names.
    if [[ $NAVHOOK_ON -eq 1 && $WANT_ANIM -eq 1 && "${SET_turn_animation_rename:-1}" != 0 ]]; then
        if [[ ! -f "$CLUSTER_DIR/komo_rename" ]]; then
            : > "$CLUSTER_DIR/komo_rename" && note "add $CLUSTER_DIR/komo_rename"
        fi
        if [[ "$NAVHOOK_DEP" == blog.so ]]; then
            print "window names:      ON (trial; ALPINE's box window is named A20, the animation's window stays in place; active after the next MMI start)"
        else
            print "window names:      ON (trial; Audi's box and head-up display windows are named A20 and A60, the animation's windows stay in place; active after the next MMI start)"
        fi
    else
        [[ -f "$CLUSTER_DIR/komo_rename" ]] && rm -f "$CLUSTER_DIR/komo_rename" && print "window names:      removed $CLUSTER_DIR/komo_rename" && note "remove $CLUSTER_DIR/komo_rename"
        if [[ $NAVHOOK_ON -eq 1 && $WANT_ANIM -eq 1 ]]; then
            print "window names:      OFF (turn_animation_rename=0: Audi's windows keep their names, the animation takes its place back when Audi's window returns)"
        fi
    fi
else
    [[ -f "$CLUSTER_DIR/komo_rename" ]] && rm -f "$CLUSTER_DIR/komo_rename" && print "window names:      removed $CLUSTER_DIR/komo_rename" && note "remove $CLUSTER_DIR/komo_rename"
fi

# The wrappers go in last. A swap that did not go through is named again at
# the end of the log (INSTALL_FAILED), so the run does not close with a bare
# "Done." over it.
INSTALL_FAILED=""
swap_binary_for_wrapper gal || INSTALL_FAILED="$INSTALL_FAILED gal"

# Android Auto additions in gal (aa_nav.so): the cockpit map follows the
# cockpit view (aa_view_insets, on by default) and Android Auto's arrival
# time in Audi's box (aa_arrival, on by default since 2026-12-14). The gal wrapper
# preloads the library after the hook; its two switches are the markers
# cluster/aa_insets_off and cluster/aa_arrival. A package without the library,
# or both parts off, takes it away. The measuring library of the test packages
# navprobe (aa_navprobe.so) goes in any case: it hooks the same functions.
AANAV_SRC="$MOD_PATH/aa_nav/aa_nav.so"
AANAV_DST="$CLUSTER_DIR/aa_nav.so"
AANAV_OFF="$CLUSTER_DIR/aa_insets_off"
AANAV_ETA="$CLUSTER_DIR/aa_arrival"
AANAV_LINE_OFF="$CLUSTER_DIR/aa_arrival_line_off"
AANAV_LINE_OLD="$CLUSTER_DIR/aa_arrival_line"     # aanav8 (test packages): the marker for the line kept
if [[ -f "$CLUSTER_DIR/aa_navprobe.so" ]]; then
    bk="$BACKUP_DIR/aa_navprobe.so.backup.$(ts)"
    cp -p "$CLUSTER_DIR/aa_navprobe.so" "$bk" && rm -f "$CLUSTER_DIR/aa_navprobe.so" && print "aa navprobe:       removed $CLUSTER_DIR/aa_navprobe.so -> $bk (aa_nav.so does its work)" && note "remove $CLUSTER_DIR/aa_navprobe.so backup=$bk"
fi
for f in aa_navprobe_off aa_navprobe_version; do
    [[ -f "$CLUSTER_DIR/$f" ]] && rm -f "$CLUSTER_DIR/$f" && print "aa navprobe:       removed $CLUSTER_DIR/$f" && note "remove $CLUSTER_DIR/$f"
done
if [[ -f "$AANAV_SRC" && ( $WANT_AA_INSETS -eq 1 || $WANT_AA_ARRIVAL -eq 1 ) ]]; then
    install_file "$AANAV_SRC" "$AANAV_DST"
    chmod 755 "$AANAV_DST" 2>/dev/null
    if [[ $WANT_AA_INSETS -eq 1 ]]; then
        [[ -f "$AANAV_OFF" ]] && rm -f "$AANAV_OFF" && note "remove $AANAV_OFF"
        print "aa view insets:    ON (aa_view_insets=1, the default: Android Auto's cockpit map follows the cockpit view; if Android Auto freezes after view changes, aa_view_insets=0; active after the next MMI start)"
    else
        [[ -f "$AANAV_OFF" ]] || { : > "$AANAV_OFF" && chmod 644 "$AANAV_OFF" && note "add $AANAV_OFF"; }
        print "aa view insets:    OFF (aa_view_insets=0: the map keeps the margins of the connection, as in beta 6)"
    fi
    if [[ $WANT_AA_ARRIVAL -eq 1 ]]; then
        [[ -f "$AANAV_ETA" ]] || { : > "$AANAV_ETA" && chmod 644 "$AANAV_ETA" && note "add $AANAV_ETA"; }
        print "aa arrival:        ON (Android Auto asked as protocol 4.3, its arrival time in Audi's box; active after the next MMI start)"
    else
        [[ -f "$AANAV_ETA" ]] && rm -f "$AANAV_ETA" && note "remove $AANAV_ETA"
        print "aa arrival:        OFF (aa_arrival=0)"
    fi
    [[ -f "$AANAV_LINE_OLD" ]] && rm -f "$AANAV_LINE_OLD" && note "remove $AANAV_LINE_OLD"
    if [[ $WANT_AA_LINE -eq 1 ]]; then
        [[ -f "$AANAV_LINE_OFF" ]] && rm -f "$AANAV_LINE_OFF" && note "remove $AANAV_LINE_OFF"
        print "aa arrival line:   KEPT with Audi Only (Google's arrival line at the bottom of the map; aa_arrival_line=0 pushes it below the cockpit)"
    else
        [[ -f "$AANAV_LINE_OFF" ]] || { : > "$AANAV_LINE_OFF" && chmod 644 "$AANAV_LINE_OFF" && note "add $AANAV_LINE_OFF"; }
        print "aa arrival line:   OFF with Audi Only (aa_arrival_line=0: Google's arrival line below the cockpit, the car lower)"
    fi
else
    if [[ -f "$AANAV_DST" ]]; then
        bk="$BACKUP_DIR/aa_nav.so.backup.$(ts)"
        cp -p "$AANAV_DST" "$bk" && rm -f "$AANAV_DST" && print "aa nav:            removed $AANAV_DST -> $bk" && note "remove $AANAV_DST backup=$bk"
    fi
    for f in "$AANAV_OFF" "$AANAV_ETA" "$AANAV_LINE_OFF" "$AANAV_LINE_OLD"; do
        [[ -f "$f" ]] && rm -f "$f" && note "remove $f"
    done
    if [[ -f "$AANAV_SRC" ]]; then
        print "aa nav:            OFF (aa_view_insets=0 and aa_arrival=0)"
    fi
fi

# CarPlay hook (dio_manager wrapper + dio_cluster.so). On Porsche it is always
# installed. On Audi it is opt-in via Mods/ClusterIntegration/enable_carplay.txt:
# the hook patches every iAP2 Identify inside the wireless-CarPlay process with
# Porsche-derived object layouts, so on an untested unit it is risk without
# benefit for an Android Auto user. Without the marker any earlier wrapper is
# restored so the unit runs the stock dio_manager.
if [[ $CARPLAY_HOOK -eq 1 ]]; then
    if swap_binary_for_wrapper dio_manager; then
        print "carplay hook:      ON"
    else
        INSTALL_FAILED="$INSTALL_FAILED dio_manager"
        print "carplay hook:      NOT installed (see the lines above)"
    fi
else
    case "$(wrapped_state dio_manager)" in
        wrapped)
            # the rename puts the original over the wrapper in one step
            bk="$BACKUP_DIR/dio_manager.wrapper.removed.$(ts)"
            cp -p "$APPS_DIR/dio_manager" "$bk" 2>/dev/null
            if mv -f "$APPS_DIR/dio_manager.real" "$APPS_DIR/dio_manager"; then
                print "restore original:  $APPS_DIR/dio_manager.real -> $APPS_DIR/dio_manager (carplay hook disabled)"
                note "restore $APPS_DIR/dio_manager from=$APPS_DIR/dio_manager.real"
            else
                print -u2 "ERROR: could not rename $APPS_DIR/dio_manager.real to $APPS_DIR/dio_manager; the wrapper stays and keeps starting dio_manager.real"
                INSTALL_FAILED="$INSTALL_FAILED dio_manager"
            fi
            ;;
        newer)
            retire_stale_real dio_manager || INSTALL_FAILED="$INSTALL_FAILED dio_manager"
            ;;
        resume)
            # an install that was cut short: dio_manager.real is there, the
            # wrapper never went in
            if [[ -f "$APPS_DIR/dio_manager" ]]; then
                rm -f "$APPS_DIR/dio_manager.real" && print "restore original:  $APPS_DIR/dio_manager is the unit's program already, removed the copy $APPS_DIR/dio_manager.real (carplay hook disabled)"
            elif mv -f "$APPS_DIR/dio_manager.real" "$APPS_DIR/dio_manager"; then
                print "restore original:  $APPS_DIR/dio_manager.real -> $APPS_DIR/dio_manager (carplay hook disabled)"
                note "restore $APPS_DIR/dio_manager from=$APPS_DIR/dio_manager.real"
            else
                print -u2 "ERROR: could not rename $APPS_DIR/dio_manager.real to $APPS_DIR/dio_manager"
                INSTALL_FAILED="$INSTALL_FAILED dio_manager"
            fi
            ;;
    esac
    print "carplay hook:      OFF (Audi default; create Mods/ClusterIntegration/enable_carplay_hook.txt to install it with the Audi JAR)"
fi

# Diagnostic mode. If Mods/ClusterIntegration/diag.txt exists on the SD card,
# leave a marker that makes the gal wrapper start the hook with
# GAL_CLUSTER_MERGE=0 (no cluster service injected into the phone's service
# discovery, no endpoint table write) plus full logging, and the dio_manager
# wrapper with DIO_CLUSTER_LOG=1. Android Auto then behaves as stock while
# /tmp/gal_cluster.log shows whether the hook loaded, which symbols resolved
# and what the stock service discovery looks like. Re-run without diag.txt
# (or delete the marker over SSH) to go live.
DIAG_MARKER="$CLUSTER_DIR/diag_mode"
if [[ -e "$MOD_ROOT/diag.txt" ]]; then
    if [[ ! -f "$DIAG_MARKER" ]]; then
        : > "$DIAG_MARKER" && chmod 644 "$DIAG_MARKER" && note "add $DIAG_MARKER"
    fi
    # Also switch the installed config to BAP-only ("enableMapRender": false):
    # with the cluster service not injected there is no video to show, and
    # an empty cluster window must not be posted over the native map. The
    # next non-diag run reinstalls the shipped config (install_file sees the
    # difference, backs this copy up and overwrites it).
    if apply_override enableMapRender false; then
        note "override $CLUSTER_DIR/cluster_config.json enableMapRender=false (diag)"
        print "diag mode:         installed cluster_config.json has enableMapRender=false (turn-by-turn only)"
    else
        print "diag mode:         WARN could not set enableMapRender=false in cluster_config.json; video path left enabled"
    fi
    print "diag mode:         ON  ($DIAG_MARKER) - hook logs only, cluster service NOT injected"
    # Stage the small stock jars that contain the classes this mod shadows,
    # so constructor signatures can be compared on a PC with javap
    # (modkit/check_hmi_signatures.sh) before going live. lsd.jar is too
    # big to copy here; its location is printed instead.
    REF_DIR="$BACKUP_DIR/hmi_reference"
    mkdir -p "$REF_DIR" 2>/dev/null
    typeset refjar refn w cp_where
    cp_where="$(find_stock_class de/audi/app/terminalmode/smartphone/carplay/CarPlayDSIManager)"
    for w in $aa_where $cp_where; do
        case "$w" in
            lsd/jars/*)
                refjar="$JAR_DIR/${w#lsd/jars/}"
                if [[ -f "$refjar" && ! -f "$REF_DIR/${refjar##*/}" ]]; then
                    cp -p "$refjar" "$REF_DIR/${refjar##*/}" && print "hmi reference:     ${refjar##*/} -> Backup/hmi_reference/"
                fi
                ;;
            lsd/lsd.jar)
                print "hmi reference:     the shadowed classes are in $LSD_DIR/lsd.jar ($(file_size "$LSD_DIR/lsd.jar") bytes, not copied); copy it to the card over SSH for modkit/check_hmi_signatures.sh"
                ;;
        esac
    done
    refn=0
    for refjar in "$REF_DIR"/*; do [[ -f "$refjar" ]] && refn=$((refn + 1)); done
    print "hmi reference:     $refn stock jar(s) staged for modkit/check_hmi_signatures.sh"
else
    if [[ -f "$DIAG_MARKER" ]]; then
        rm -f "$DIAG_MARKER" && note "remove $DIAG_MARKER"
        print "diag mode:         OFF (marker removed)"
    else
        print "diag mode:         OFF"
    fi
fi

# Informational: does this unit's Android Auto receiver export the symbols
# gal_cluster.so interposes? A missing symbol means that hook is a silent
# pass-through (cluster stays blank), never a crash. Object layouts cannot
# be checked here. Output goes to the ModKit log for the first-boot review.
check_hook_symbols() {
    typeset lib sym present missing cand
    if [[ -z "$BIN_SEARCH" ]]; then
        print "hook symbols:      skipped (no command on this unit finds a name inside a binary file)"
        return 0
    fi
    lib=""
    if have find; then
        lib="$(find /mnt/app/eso /mnt/app/armle -name 'libautoreceiver*' 2>/dev/null | head -1)"
        [[ -z "$lib" ]] && lib="$(find /mnt/app -name 'libautoreceiver*' 2>/dev/null | head -1)"
    else
        for cand in /mnt/app/eso/lib/libautoreceiver* /mnt/app/eso/lib/*/libautoreceiver* /mnt/app/armle/lib/libautoreceiver* \
                    /mnt/app/armle/usr/lib/libautoreceiver* /mnt/app/eso/bin/apps/libautoreceiver* /mnt/app/eso/bin/apps/*/libautoreceiver* \
                    /mnt/app/*/lib/libautoreceiver* /mnt/app/*/*/lib/libautoreceiver*; do
            if [[ -f "$cand" ]]; then lib="$cand"; break; fi
        done
    fi
    if [[ -z "$lib" ]]; then
        print "hook symbols:      libautoreceiver not found under /mnt/app (check skipped$(have find || print ', no find on this unit'))"
        return 0
    fi
    set -A HOOK_SYMS \
        _ZN13MessageRouter32populateServiceDiscoveryResponseEP24ServiceDiscoveryResponse \
        _ZN13MessageRouter13queueOutgoingEhPvj \
        _ZN13MessageRouter19sendChannelOpenRespEhi \
        _ZN13MessageRouter20handleChannelOpenReqEhRK18ChannelOpenRequest \
        _ZN13MessageRouter12routeMessageEhRK10shared_ptrI8IoBufferE \
        _ZN10Controller12routeMessageEhtRK10shared_ptrI8IoBufferE \
        _ZN13MediaSinkBase12routeMessageEhtRK10shared_ptrI8IoBufferE \
        _ZN24NavigationStatusEndpoint16addDiscoveryInfoEP24ServiceDiscoveryResponse \
        _ZN24NavigationStatusEndpoint22handleNavigationStatusERK16NavigationStatus \
        _ZN24NavigationStatusEndpoint29handleNavigationDistanceEventERK31NavigationNextTurnDistanceEvent \
        _ZN24NavigationStatusEndpoint29handleNavigationNextTurnEventERK23NavigationNextTurnEvent \
        _ZN24NavigationStatusEndpoint4stopEv \
        _ZN24NavigationStatusEndpoint5startEv \
        _ZN27NavFocusRequestNotification27MergePartialFromCodedStreamEPN6google8protobuf2io16CodedInputStreamE
    present=0; missing=""
    for sym in "${HOOK_SYMS[@]}"; do
        if bin_search "$sym" "$lib"; then
            present=$((present + 1))
        else
            missing="$missing $sym"
        fi
    done
    print "hook symbols:      $present/14 present in $lib"
    [[ -n "$missing" ]] && print "hook symbols:      missing:$missing"
    return 0
}
check_hook_symbols
[[ -n "$LSD_TAIL" && "$LSD_TAIL" != "$LSD_DIR/lsd.jar" ]] && rm -f "$LSD_TAIL"

# Persist script: the ModKit copies Mods/<mod>/Persist with "cp -rf" after this
# script. On a card written by macOS (FAT32) the QNX driver sees a bogus "..."
# directory entry and that copy fails with "Filename too long", so the cluster
# daemon would never be started at boot. Copy the one file by explicit path
# here; the ModKit's own attempt afterwards may still fail and does no harm.
PERSIST_SRC="$MOD_ROOT/Persist/install.sh"
PERSIST_DST="/mnt/ota/modkit/Mods/${MOD_ROOT##*/}/Persist"
if [[ -f "$PERSIST_SRC" ]]; then
    if [[ ! -e /mnt/ota ]]; then mount -t qnx6 /dev/mnanda0t177.16 /mnt/ota 2>/dev/null; fi
    mount -uw /mnt/ota 2>/dev/null
    if mkdir -p "$PERSIST_DST" 2>/dev/null && cp -f "$PERSIST_SRC" "$PERSIST_DST/install.sh" 2>/dev/null; then
        chmod 755 "$PERSIST_DST/install.sh" 2>/dev/null
        print "persist script:    copied to $PERSIST_DST/install.sh (explicit path)"
    else
        print "persist script:    WARN could not copy $PERSIST_SRC to $PERSIST_DST"
    fi
else
    print "persist script:    $PERSIST_SRC not visible to the unit"
fi

sync
print ""
print "Backups:           $BACKUP_DIR (manifest.txt lists every change)"
print "Diagnostics:       put diag.txt in Mods/ClusterIntegration/ and re-run to log without injecting (see README)"
print "Rollback:          put uninstall.txt in Mods/ClusterIntegration/ and re-run the ModKit,"
print "                   or over SSH: ksh $MOD_PATH/rollback.sh"
if [[ ${MAP_TAKEN_OUT:-0} -eq 1 ]]; then
    print "NOTE:              the CarPlay map was installed and this run took it out: the card has neither carplay_map=1"
    print "                   in settings.txt nor the file enable_carplay_altscreen.txt. With the map went the phone's turn"
    print "                   hints in box and head-up display and the recent calls. To get it back: carplay_map=1 in"
    print "                   Mods/ClusterIntegration/settings.txt, then insert the card again."
fi
if [[ -n "$INSTALL_FAILED" ]]; then
    print -u2 "ERROR: install incomplete, the wrapper is not in place for:$INSTALL_FAILED (the ERROR lines above say why)."
    print -u2 "       For each name the unit runs what was at $APPS_DIR/NAME before this run; the rest of the mod is installed."
    print "Done, with errors."
    exit 5
fi
print "Done."

