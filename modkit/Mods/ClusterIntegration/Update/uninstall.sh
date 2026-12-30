#!/bin/ksh
#
# Copyright (c) 2026 fifthBro
# https://fifthbro.github.io
#
# Licensed under CC BY-NC-SA 4.0
# https://creativecommons.org/licenses/by-nc-sa/4.0/
# NOT FOR COMMERCIAL USE
#
# uninstall.sh 
#
# Idempotent uninstaller. Re-runs are safe.
# - Restores original gal binary: removes wrapper at /mnt/app/eso/bin/apps/gal
#   and moves gal.real back to gal.
# - Same for dio_manager.
# - Backs up and removes JAR + native binaries (altscreen.so and its packet
#   filter script included) from their install dirs
#   (every ClusterIntegration_* jar, which includes the Audi stand-in jar
#   ClusterIntegration_StorageMountHandler_stub.jar).
# - If NAME.real is missing but NAME is still our wrapper, restores the
#   original from Backup/NAME.real on the SD card.
# - A NAME.real is put back only over our wrapper (or where NAME is missing):
#   a program at NAME that differs from it, as a firmware update leaves it,
#   stays, and the old NAME.real goes to Backup/ on the card.
# - Appends what it did to Backup/manifest.txt.
# - Ends with "Done." only when everything went back. Otherwise the last lines
#   name what is still on the unit ("Done, with errors.", exit 5).

set -u

export MOD_PATH="${modPath:-${MOD_PATH:-}}"
[[ -z "$MOD_PATH" ]] && { print -u2 "ERROR: MOD_PATH not set"; exit 1; }

[[ ! -e /mnt/app ]] && mount -t qnx6 /dev/mnanda0t177.1 /mnt/app
mount -uw /mnt/app/

# Same PATH extension as install.sh (part of the unit's toolset lives under
# /mnt/app/armle); appended, never prepended.
export PATH="${PATH:-/bin:/usr/bin}:/mnt/app/armle/usr/bin:/mnt/app/armle/bin:/usr/bin:/bin"

export RELEASE_VERSION=`/mnt/app/armle/usr/bin/pc b:46924065:401 | cut -c 61- | sed ':a;N;$!ba;s/\n//g' | sed -e 's/\.//g' | sed -e 's/ //g'`
export OEM="$(echo $RELEASE_VERSION | cut -d'_' -f3 | cut -b -2)"

# No OEM gate on uninstall: every step below only restores or removes files
# this mod created (gal.real / dio_manager.real, our JAR, our cluster dir),
# so it is safe on Porsche, Audi, or any unit where the mod was forced in.
print "Head unit:         release=$RELEASE_VERSION oem=$OEM"

JAR_DIR=/mnt/app/eso/hmi/lsd/jars
CLUSTER_DIR=/mnt/app/eso/bin/apps/cluster
APPS_DIR=/mnt/app/eso/bin/apps

BACKUP_DIR="$MOD_PATH/Backup"
mkdir -p "$BACKUP_DIR" || { print -u2 "ERROR: cannot mkdir $BACKUP_DIR"; exit 2; }

ts() { date +"%Y%m%d_%H%M%S"; }

MANIFEST="$BACKUP_DIR/manifest.txt"
RUN_TS="$(ts)"
note() { print "$RUN_TS $*" >> "$MANIFEST" 2>/dev/null; }
note "run   uninstall $RELEASE_VERSION"

is_wrapper_script() {
    # Our wrappers start with "#!/bin/ksh"; the real binaries are ELF.
    # dd is what the ModKit itself uses for this kind of check on QNX.
    [[ -f "$1" ]] || return 1
    [[ "$(dd if="$1" bs=1 count=10 2>/dev/null)" == "#!/bin/ksh" ]]
}
is_program() {
    [[ -f "$1" ]] || return 1
    [[ "$(dd if="$1" bs=1 skip=1 count=3 2>/dev/null)" == "ELF" ]]
}
# Both look at a file's first bytes with dd. This script starts with
# "#!/bin/ksh" itself: where dd cannot show that, neither answer means
# anything, and a NAME.real is put back as before these checks existed.
HEAD_CHECK=1
is_wrapper_script "$MOD_PATH/uninstall.sh" || HEAD_CHECK=0
[[ $HEAD_CHECK -eq 0 ]] && print "wrapper check:     skipped (dd does not read a file's first bytes on this unit; an existing .real counts as the original)"

# Size and content with what this unit offers, as in install.sh but short:
# the size always, the content with cmp where there is one, else the byte,
# line and word counts of wc. same_file A B: 0 = same, 1 = different,
# 2 = same size and nothing to compare the content with.
file_size() {
    typeset sz
    sz=""
    if whence wc >/dev/null 2>&1; then sz=$(wc -c < "$1" 2>/dev/null | awk '{print $1}'); fi
    [[ "$sz" == +([0-9]) ]] || sz=$(ls -l "$1" 2>/dev/null | awk '{print $5}')
    [[ "$sz" == +([0-9]) ]] || sz=""
    print -r -- "$sz"
}
same_file() {
    typeset s1 s2 h1 h2
    [[ -f "$1" && -f "$2" ]] || return 1
    s1=$(file_size "$1"); s2=$(file_size "$2")
    [[ -n "$s1" && "$s1" == "$s2" ]] || return 1
    if whence cmp >/dev/null 2>&1; then
        cmp -s "$1" "$2" >/dev/null 2>&1
        case $? in 0) return 0 ;; 1) return 1 ;; esac
    fi
    if whence wc >/dev/null 2>&1; then
        h1=$(wc -l -w -c < "$1" 2>/dev/null | awk 'NF == 3 { print $1 "/" $2 "/" $3 }')
        h2=$(wc -l -w -c < "$2" 2>/dev/null | awk 'NF == 3 { print $1 "/" $2 "/" $3 }')
        if [[ -n "$h1" && -n "$h2" ]]; then
            [[ "$h1" == "$h2" ]] && return 0
            return 1
        fi
    fi
    return 2
}
# put_staged SRC DST: DST gets SRC's content in one step. The copy is made
# next to DST as DST.new, made executable and compared with SRC, then renamed
# over DST (same folder): DST is the old file or the new one, never missing
# and never half written. 0 = DST is SRC, 1 = DST is untouched.
put_staged() {
    rm -f "$2.new" 2>/dev/null
    if ! cp -p "$1" "$2.new" 2>/dev/null || ! chmod 755 "$2.new" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        return 1
    fi
    same_file "$1" "$2.new"
    if [[ $? -eq 1 ]] || ! mv -f "$2.new" "$2" 2>/dev/null; then
        rm -f "$2.new" 2>/dev/null
        return 1
    fi
    return 0
}

print "Slaying running processes before uninstall..."
for proc in cluster gal gal.real dio_manager dio_manager.real; do
    slay -f "$proc" 2>/dev/null
    if [[ $? -eq 0 ]]; then
        print "slay:              $proc"
    fi
done

# Persisted copy of Mods/ClusterIntegration/Persist under /mnt/ota (placed there by
# the ModKit, or by install.sh's explicit copy on cards written by macOS). Without
# this the boot-time script would keep looking for a daemon that no longer exists.
PERSIST_DIR="/mnt/ota/modkit/Mods/${MOD_PATH%/*}"
PERSIST_DIR="/mnt/ota/modkit/Mods/${PERSIST_DIR##*/}"
if [[ -d "$PERSIST_DIR" ]]; then
    mount -uw /mnt/ota 2>/dev/null
    rm -rf "$PERSIST_DIR" 2>/dev/null && print "remove persist:    $PERSIST_DIR" || print "WARN: could not remove $PERSIST_DIR"
fi
# The "Carplay Map" setting of the cockpit navigation menu (CarPlayMapSetting).
if [[ -f /mnt/ota/modkit/carplay_map.txt ]]; then
    mount -uw /mnt/ota 2>/dev/null
    rm -f /mnt/ota/modkit/carplay_map.txt && print "remove:            /mnt/ota/modkit/carplay_map.txt"
fi
# The "Turn Box on Map" setting of the same menu (TurnBoxSetting).
if [[ -f /mnt/ota/modkit/turn_box_on_map.txt ]]; then
    mount -uw /mnt/ota 2>/dev/null
    rm -f /mnt/ota/modkit/turn_box_on_map.txt && print "remove:            /mnt/ota/modkit/turn_box_on_map.txt"
fi
# What the cockpit menu's "Smartphone Cockpit" submenu stored (ModSettings), and
# its off switch set by hand.
for MENU_FILE in /mnt/ota/modkit/cockpit_menu.txt /mnt/ota/modkit/menu_off; do
    if [[ -f "$MENU_FILE" ]]; then
        mount -uw /mnt/ota 2>/dev/null
        rm -f "$MENU_FILE" && print "remove:            $MENU_FILE"
    fi
done
# The CarPlay map zoom the altScreen hook keeps across restarts (zoom_restore).
if [[ -f /mnt/ota/modkit/altscreen_zoom.txt ]]; then
    mount -uw /mnt/ota 2>/dev/null
    rm -f /mnt/ota/modkit/altscreen_zoom.txt && print "remove:            /mnt/ota/modkit/altscreen_zoom.txt"
fi
print ""

# Reverse of swap_binary_for_wrapper: NAME.real goes back to NAME, renamed
# over the wrapper in one step, so NAME is the wrapper or the original at
# every moment (until beta 6 the wrapper was removed first, and a rename that
# failed left nothing at NAME). What is at NAME is looked at before:
#   our wrapper, or nothing    NAME.real is renamed to NAME
#   the same program           the install was cut short; the copy NAME.real goes
#   another program (ELF)      a newer one than the saved original, as a
#                              firmware update leaves it: it stays, the old
#                              NAME.real goes to Backup/ on the card
#   anything else              unknown (another mod's script?): both stay,
#                              reported as not restored
# Without NAME.real: our wrapper is replaced by Backup/NAME.real from the
# card; anything else was never swapped. 0 = NAME is the unit's program (or
# was never touched), other = not restored, the reason is printed.
restore_wrapped_binary() {
    typeset rc
    name="$1"
    dst_active="$APPS_DIR/$name"
    dst_real="$APPS_DIR/${name}.real"
    sd_real_backup="$BACKUP_DIR/${name}.real"

    # work files of an install that was cut short
    rm -f "$dst_active.new" "$dst_real.new" 2>/dev/null

    if [[ $HEAD_CHECK -eq 1 && -f "$dst_real" ]] && is_wrapper_script "$dst_real"; then
        # a wrapper under the original's name is no original
        bk="$BACKUP_DIR/${name}.real.notoriginal.$(ts)"
        if cp -p "$dst_real" "$bk" 2>/dev/null; then
            rm -f "$dst_real"
            print "remove:            $dst_real -> $bk (a wrapper script, not the unit's program)"
            note "remove $dst_real backup=$bk"
        else
            print -u2 "ERROR: $dst_real is a wrapper script, not the unit's program, and could not be moved to $bk - cannot restore $name"
            return 5
        fi
    fi

    if [[ ! -f "$dst_real" ]]; then
        # Fallback: .real is gone but our wrapper is still in place and the
        # SD card still holds the stable-name copy of the original binary.
        if is_wrapper_script "$dst_active" && [[ -f "$sd_real_backup" ]] && ! is_wrapper_script "$sd_real_backup"; then
            bk="$BACKUP_DIR/${name}.wrapper.removed.$(ts)"
            cp -p "$dst_active" "$bk" 2>/dev/null && print "backup wrapper:    $dst_active -> $bk"
            if ! put_staged "$sd_real_backup" "$dst_active"; then
                print -u2 "ERROR: restore from $sd_real_backup failed; $dst_active is still the wrapper"
                return 2
            fi
            print "restore original:  $sd_real_backup -> $dst_active (from SD backup)"
            note "restore $dst_active from=$sd_real_backup"
            return 0
        fi
        if is_wrapper_script "$dst_active"; then
            print -u2 "ERROR: $dst_active is our wrapper but neither $dst_real nor $sd_real_backup exists - cannot restore $name"
            return 3
        fi
        print "skip restore:      $name (no $dst_real present)"
        return 0
    fi

    if [[ $HEAD_CHECK -eq 1 && -f "$dst_active" ]] && ! is_wrapper_script "$dst_active"; then
        same_file "$dst_active" "$dst_real"; rc=$?
        if [[ $rc -ne 1 ]]; then
            rm -f "$dst_real"
            print "restore original:  $dst_active is the unit's program already, removed the copy $dst_real"
            note "remove $dst_real (copy of $dst_active)"
            return 0
        fi
        if is_program "$dst_active"; then
            bk="$BACKUP_DIR/${name}.real.stale.$(ts)"
            # the copy has to be this run's: a file left at that name from
            # before must not stand in for a cp that failed
            if ! cp -p "$dst_real" "$bk" 2>/dev/null; then
                print -u2 "ERROR: $dst_active is a program that differs from $dst_real, and $dst_real could not be copied to the card; both left as they are"
                return 4
            fi
            same_file "$dst_real" "$bk"
            if [[ $? -eq 1 ]]; then
                rm -f "$bk" 2>/dev/null
                print -u2 "ERROR: $dst_active is a program that differs from $dst_real, and the copy of $dst_real on the card differs from it; both left as they are"
                return 4
            fi
            rm -f "$dst_real"
            print "keep program:      $dst_active is not our wrapper and differs from $dst_real (a newer program, as a firmware update leaves it); it stays"
            print "remove:            $dst_real -> $bk (the older program)"
            note "remove $dst_real backup=$bk (stale, $dst_active kept)"
            return 0
        fi
        print -u2 "ERROR: $dst_active is neither our wrapper nor a program, and it differs from $dst_real; both left as they are - cannot restore $name"
        return 4
    fi

    if [[ -f "$dst_active" ]]; then
        bk="$BACKUP_DIR/${name}.wrapper.removed.$(ts)"
        cp -p "$dst_active" "$bk" 2>/dev/null && print "backup wrapper:    $dst_active -> $bk"
    fi
    if ! mv -f "$dst_real" "$dst_active"; then
        print -u2 "ERROR: mv $name.real -> $name failed; the wrapper stays and keeps starting $dst_real"
        return 2
    fi
    print "restore original:  $dst_real -> $dst_active"
    note "restore $dst_active from=$dst_real"
}

backup_and_remove() {
    f="$1"
    if [[ ! -f "$f" ]]; then
        print "skip absent:       $f"
        return 0
    fi
    bk="$BACKUP_DIR/${f##*/}.removed.$(ts)"
    cp -p "$f" "$bk" || { print -u2 "ERROR: backup failed: $f"; return 2; }
    rm -f "$f"
    print "remove:            $f -> $bk"
    note "remove $f backup=$bk"
}

# need our .so files until processes restart, but removing them after the
# restore is fine because next gal/dio_manager spawn won't use them). ──
# What could not be put back is collected and named again at the end.
NOT_RESTORED=""
NAV_LEFT=0
restore_wrapped_binary gal || NOT_RESTORED="$NOT_RESTORED gal"
restore_wrapped_binary dio_manager || NOT_RESTORED="$NOT_RESTORED dio_manager"

backup_and_remove "$CLUSTER_DIR/cluster"
backup_and_remove "$CLUSTER_DIR/gal_cluster.so"
backup_and_remove "$CLUSTER_DIR/dio_cluster.so"
backup_and_remove "$CLUSTER_DIR/cluster_config.json"
# CarPlay map video (enable_carplay_altscreen.txt); altscreen.conf is the
# optional per-car tuning file, kept in Backup/ like the rest. The packet
# filter rule for TCP 6031 is gone after the next restart.
backup_and_remove "$CLUSTER_DIR/altscreen.so"
[[ -f "$CLUSTER_DIR/carplay_phone.so" ]] && backup_and_remove "$CLUSTER_DIR/carplay_phone.so"
[[ -f "$CLUSTER_DIR/carplay_phone_off" ]] && rm -f "$CLUSTER_DIR/carplay_phone_off" && print "remove:            $CLUSTER_DIR/carplay_phone_off" && note "remove $CLUSTER_DIR/carplay_phone_off"
[[ -f "$CLUSTER_DIR/carplay_phone_nomute" ]] && rm -f "$CLUSTER_DIR/carplay_phone_nomute" && print "remove:            $CLUSTER_DIR/carplay_phone_nomute" && note "remove $CLUSTER_DIR/carplay_phone_nomute"
[[ -f "$CLUSTER_DIR/carplay_phone_log" ]] && rm -f "$CLUSTER_DIR/carplay_phone_log" && print "remove:            $CLUSTER_DIR/carplay_phone_log" && note "remove $CLUSTER_DIR/carplay_phone_log"
[[ -f "$CLUSTER_DIR/multitouch.so" ]] && backup_and_remove "$CLUSTER_DIR/multitouch.so"
[[ -f "$CLUSTER_DIR/carplay_wired.so" ]] && backup_and_remove "$CLUSTER_DIR/carplay_wired.so"
for wired_m in carplay_wired_active carplay_wired_off; do
    [[ -f "$CLUSTER_DIR/$wired_m" ]] && rm -f "$CLUSTER_DIR/$wired_m" && print "remove:            $CLUSTER_DIR/$wired_m" && note "remove $CLUSTER_DIR/$wired_m"
done
[[ -f "$CLUSTER_DIR/multitouch_off" ]] && rm -f "$CLUSTER_DIR/multitouch_off" && print "remove:            $CLUSTER_DIR/multitouch_off" && note "remove $CLUSTER_DIR/multitouch_off"
[[ -f "$CLUSTER_DIR/cockpit_menu_off" ]] && rm -f "$CLUSTER_DIR/cockpit_menu_off" && print "remove:            $CLUSTER_DIR/cockpit_menu_off" && note "remove $CLUSTER_DIR/cockpit_menu_off"
[[ -f "$CLUSTER_DIR/aa_navprobe.so" ]] && backup_and_remove "$CLUSTER_DIR/aa_navprobe.so"
[[ -f "$CLUSTER_DIR/aa_navprobe_off" ]] && rm -f "$CLUSTER_DIR/aa_navprobe_off" && print "remove:            $CLUSTER_DIR/aa_navprobe_off" && note "remove $CLUSTER_DIR/aa_navprobe_off"
[[ -f "$CLUSTER_DIR/aa_nav.so" ]] && backup_and_remove "$CLUSTER_DIR/aa_nav.so"
for f in aa_insets_off aa_arrival aa_arrival_line aa_arrival_line_off aa_navprobe_version aa_version aa_hide_turncard; do
    [[ -f "$CLUSTER_DIR/$f" ]] && rm -f "$CLUSTER_DIR/$f" && print "remove:            $CLUSTER_DIR/$f" && note "remove $CLUSTER_DIR/$f"
done
backup_and_remove "$CLUSTER_DIR/altscreen_pf.sh"
[[ -f "$CLUSTER_DIR/altscreen.conf" ]] && backup_and_remove "$CLUSTER_DIR/altscreen.conf"
[[ -f "$CLUSTER_DIR/altscreen_off" ]] && rm -f "$CLUSTER_DIR/altscreen_off" && print "remove:            $CLUSTER_DIR/altscreen_off" && note "remove $CLUSTER_DIR/altscreen_off"
[[ -f "$CLUSTER_DIR/diag_mode" ]] && rm -f "$CLUSTER_DIR/diag_mode" && print "remove:            $CLUSTER_DIR/diag_mode" && note "remove $CLUSTER_DIR/diag_mode"
[[ -f "$CLUSTER_DIR/daemon_verbose" ]] && rm -f "$CLUSTER_DIR/daemon_verbose" && print "remove:            $CLUSTER_DIR/daemon_verbose" && note "remove $CLUSTER_DIR/daemon_verbose"
[[ -f "$CLUSTER_DIR/park_auto_camera" ]] && rm -f "$CLUSTER_DIR/park_auto_camera" && print "remove:            $CLUSTER_DIR/park_auto_camera" && note "remove $CLUSTER_DIR/park_auto_camera"
[[ -f "$CLUSTER_DIR/park_reverse_view" ]] && rm -f "$CLUSTER_DIR/park_reverse_view" && print "remove:            $CLUSTER_DIR/park_reverse_view" && note "remove $CLUSTER_DIR/park_reverse_view"
[[ -f "$CLUSTER_DIR/daemon_size" ]] && rm -f "$CLUSTER_DIR/daemon_size" && print "remove:            $CLUSTER_DIR/daemon_size" && note "remove $CLUSTER_DIR/daemon_size"
[[ -f "$CLUSTER_DIR/carplay_turns" ]] && rm -f "$CLUSTER_DIR/carplay_turns" && print "remove:            $CLUSTER_DIR/carplay_turns" && note "remove $CLUSTER_DIR/carplay_turns"
[[ -f "$CLUSTER_DIR/hud_feed" ]] && rm -f "$CLUSTER_DIR/hud_feed" && print "remove:            $CLUSTER_DIR/hud_feed" && note "remove $CLUSTER_DIR/hud_feed"
# Turn animation (turn_animation): the marker first, so turn_anim.sh does not
# start the renderer again, then the renderer and its files.
[[ -f "$CLUSTER_DIR/turn_anim" ]] && rm -f "$CLUSTER_DIR/turn_anim" && print "remove:            $CLUSTER_DIR/turn_anim" && note "remove $CLUSTER_DIR/turn_anim"
slay -f maneuver_render 2>/dev/null
[[ -f "$CLUSTER_DIR/maneuver_render" ]] && backup_and_remove "$CLUSTER_DIR/maneuver_render"
[[ -f "$CLUSTER_DIR/flag_atlas.rgba" ]] && backup_and_remove "$CLUSTER_DIR/flag_atlas.rgba"
[[ -f "$CLUSTER_DIR/turn_anim.sh" ]] && backup_and_remove "$CLUSTER_DIR/turn_anim.sh"
# The navigation hook (nav_box.txt): the dependency comes out of the
# navigation's libwatchdog.so first, then dog.so goes (navhook/navhook.sh).
if [[ -f "$MOD_PATH/navhook/navhook.sh" ]]; then
    . "$MOD_PATH/navhook/navhook.sh"
    navhook_remove || NAV_LEFT=1
elif [[ -f /mnt/app/navigation/dog.so ]]; then
    print "nav box:           WARN navhook/navhook.sh is missing on the card; /mnt/app/navigation/dog.so and libwatchdog.so are left as they are (the hook does nothing without its switch)"
fi
[[ -f "$CLUSTER_DIR/komo_feed" ]] && rm -f "$CLUSTER_DIR/komo_feed" && print "remove:            $CLUSTER_DIR/komo_feed" && note "remove $CLUSTER_DIR/komo_feed"
[[ -f "$CLUSTER_DIR/komo_show" ]] && rm -f "$CLUSTER_DIR/komo_show" && print "remove:            $CLUSTER_DIR/komo_show" && note "remove $CLUSTER_DIR/komo_show"
[[ -f "$CLUSTER_DIR/komo_hook" ]] && rm -f "$CLUSTER_DIR/komo_hook" && print "remove:            $CLUSTER_DIR/komo_hook" && note "remove $CLUSTER_DIR/komo_hook"
[[ -f "$CLUSTER_DIR/komo_tab" ]] && rm -f "$CLUSTER_DIR/komo_tab" && print "remove:            $CLUSTER_DIR/komo_tab" && note "remove $CLUSTER_DIR/komo_tab"
[[ -f "$CLUSTER_DIR/komo_dest" ]] && rm -f "$CLUSTER_DIR/komo_dest" && print "remove:            $CLUSTER_DIR/komo_dest" && note "remove $CLUSTER_DIR/komo_dest"
[[ -f "$CLUSTER_DIR/komo_rename" ]] && rm -f "$CLUSTER_DIR/komo_rename" && print "remove:            $CLUSTER_DIR/komo_rename" && note "remove $CLUSTER_DIR/komo_rename"
[[ -f "$CLUSTER_DIR/komo_hook.so" ]] && rm -f "$CLUSTER_DIR/komo_hook.so" && print "remove:            $CLUSTER_DIR/komo_hook.so" && note "remove $CLUSTER_DIR/komo_hook.so"

typeset j
for j in "$JAR_DIR"/ClusterIntegration_* "$JAR_DIR"/AndroidAutoCluster_*; do
    [[ -f "$j" ]] && backup_and_remove "$j"
done

# Anything else the installer recorded as "add" under the mod's own
# directories (future files this fixed list does not know about). Only
# paths inside $CLUSTER_DIR or our jar name pattern are considered, so a
# stale or edited manifest cannot make this remove stock files.
if [[ -f "$MANIFEST" ]]; then
    typeset addf
    awk '$2 == "add" && !seen[$3]++ { print $3 }' "$MANIFEST" 2>/dev/null | while read -r addf; do
        case "$addf" in
            "$CLUSTER_DIR"/*|"$JAR_DIR"/ClusterIntegration_*)
                [[ -f "$addf" ]] && backup_and_remove "$addf"
                ;;
        esac
    done
fi

if [[ -d "$CLUSTER_DIR" ]] && [[ -z "$(ls -A "$CLUSTER_DIR" 2>/dev/null)" ]]; then
    rmdir "$CLUSTER_DIR" 2>/dev/null && print "rmdir empty:       $CLUSTER_DIR"
fi

sync
print ""
if [[ -n "$NOT_RESTORED" || $NAV_LEFT -eq 1 ]]; then
    if [[ -n "$NOT_RESTORED" ]]; then
        print -u2 "ERROR: uninstall incomplete, not restored:$NOT_RESTORED (the ERROR lines above say why)."
        print -u2 "       Where $APPS_DIR/NAME is still the mod's wrapper with NAME.real next to it, it keeps starting the unit's program, now without"
        print -u2 "       the mod's library. Without NAME.real the program cannot start until the original is back: the copies are Backup/NAME.real"
        print -u2 "       and Backup/NAME.original.* on the card the mod was installed from. The mod's other files are removed."
    fi
    if [[ $NAV_LEFT -eq 1 ]]; then
        print -u2 "ERROR: uninstall incomplete, the navigation hook is still on the unit (the nav box line above says why)."
    fi
    print "Done, with errors."
    exit 5
fi
print "Done."

