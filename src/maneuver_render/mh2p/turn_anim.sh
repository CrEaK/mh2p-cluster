#!/bin/ksh
#
# turn_anim.sh - keeps maneuver_render running for the cockpit's box
# (turn_animation in settings.txt). Persist/install.sh starts it in the
# background at every boot. The renderer waits for Audi's box window, takes
# the box over and mirrors it, and shows the turn animation the JAR
# (nav/TurnAnimation) sends it. When the renderer ends, the box stays grey
# until a renderer runs again (A6, 2026-11-30), so it is started again: after
# 5 s, doubling up to 5 min while it keeps ending within a minute.
#
# On the Asian firmware (ALPINE's navigation: lib/navi_hmi_t.so, no
# libarcore.so) the renderer runs with CR_BOX_AS=1, ALPINE's box format and
# annotation (box_output.c), and leaves the head-up display alone.
#
# Log keeper: the logs in /tmp are gone after the next restart. Every minute,
# when they changed, this start's logs are copied to the ModKit log folder as
# maneuver_render-start<n>.log (the next stick run takes them along); the
# files of the last 10 starts are kept (with 5, three short starts without
# navigation pushed out the start with an empty box: A6, 2026-12-13).
#
# Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.

DIR=/eso/bin/apps/cluster
LOG=/tmp/maneuver_render.log
START_LOG=/tmp/turn_anim_start.log
PIDF=/tmp/turn_anim.pid
KEEP_DIR=/mnt/ota/modkit/Logs
KEEP_COUNT=/mnt/ota/modkit/turn_anim_starts

[[ -f "$DIR/turn_anim" && -x "$DIR/maneuver_render" ]] || exit 0
if { read p < "$PIDF" && [[ -n "$p" && -d "/proc/$p" ]]; } 2>/dev/null; then
        print "turn_anim: already running, pid $p" >> "$START_LOG" 2>/dev/null
        exit 0
fi
print $$ > "$PIDF" 2>/dev/null

b=0
[[ -f "$KEEP_COUNT" ]] && read b < "$KEEP_COUNT" 2>/dev/null
case "$b" in ''|*[!0-9]*) b=0 ;; esac
b=$((b + 1))
print "$b" > "$KEEP_COUNT" 2>/dev/null
if [[ -d "$KEEP_DIR" ]]; then
        KEEP="$KEEP_DIR/maneuver_render-start$b.log"
        rm -f "$KEEP_DIR/maneuver_render-start$((b - 10)).log" 2>/dev/null
        (
                last=""
                while [[ -f "$DIR/turn_anim" ]]; do
                        sleep 60
                        now=$(ls -l "$START_LOG" "$LOG.old" "$LOG" 2>/dev/null)
                        [[ "$now" == "$last" ]] && continue
                        {
                                print "== start $b: $START_LOG"
                                cat "$START_LOG"
                                print "== $LOG.old"
                                cat "$LOG.old"
                                print "== $LOG"
                                cat "$LOG"
                        } > "$KEEP.tmp" 2>/dev/null && mv -f "$KEEP.tmp" "$KEEP"
                        last="$now"
                done
        ) >/dev/null 2>&1 &
fi

as=0
[[ -f /mnt/app/navigation/lib/navi_hmi_t.so && ! -f /mnt/app/navigation/libarcore.so ]] && as=1

n=0
pause=5
while [[ -f "$DIR/turn_anim" ]]; do
        n=$((n + 1))
        mv -f "$LOG" "$LOG.old" 2>/dev/null
        print "turn_anim: start $n$( [[ $as -eq 1 ]] && print ' (Asian firmware)')" >> "$START_LOG" 2>/dev/null
        t0=$SECONDS
        # the head-up display's picture as well, on cars that have one; the file
        # turn_anim_nohud next to this script leaves the head-up display to Audi
        hud=1
        [[ -f "$DIR/turn_anim_nohud" ]] && hud=0
        [[ -f "$DIR/turn_anim_hudtest" ]] && hud=2    # test on a car without the display, see hud_output.h
        [[ $as -eq 1 ]] && hud=0
        CR_BOX_AS=$as CR_HUD=$hud CR_BOX=1 "$DIR/maneuver_render" --size=294x265 --bar --sweep --header --view=0.74,-0.15,-0.03 --flag="$DIR/flag_atlas.rgba" > "$LOG" 2>&1
        rc=$?
        up=$((SECONDS - t0))
        print "turn_anim: ended with $rc after $up s" >> "$START_LOG" 2>/dev/null
        if [[ $up -ge 60 ]]; then
                pause=5
        else
                pause=$((pause * 2))
                [[ $pause -gt 300 ]] && pause=300
        fi
        sleep $pause
done
print "turn_anim: switched off" >> "$START_LOG" 2>/dev/null
rm -f "$PIDF"
