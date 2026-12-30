/*
 * TurnAnimation - the phone's next turn as an animation in the cockpit's box.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Off unless the installer wrote /mnt/app/eso/bin/apps/cluster/turn_anim. Its
 * first line is the distance in metres from which on the animation is shown
 * (empty or not a number: 300), the cockpit menu can choose another one
 * (ModSettings.distance). That is the least: a faster car gets it earlier
 * (limitFor), and a turn once shown stays to its end.
 *
 * The drawing is done by maneuver_render (luka-dev's renderer, src/maneuver_render
 * in this fork), started by the boot script with CR_BOX=1: it holds the cockpit's
 * box window, mirrors Audi's own box and shows its animation only while it has a
 * turn (stage 2 of the turn animation, A6 2026-11-30). The renderer connects to
 * 127.0.0.1:19800 as a client and takes 48-byte packets (protocol.h there); this
 * class is the other end. HudTurnFeed hands it the phone's guidance as it sends it
 * to CombiBAPServiceNavi (update(), called with HudTurnFeed's lock held, so it only
 * stores and wakes the writer thread).
 *
 * What is sent:
 *   - the phone guides, the turn is one the renderer draws, its distance is known
 *     and at most the threshold: CMD_MANEUVER (icon, exit angle and side streets
 *     from the BAP descriptor, in half degrees), then CMD_PROGRESS while the
 *     distance goes down (fill level 16 where the turn came up to 0 at the turn,
 *     see barFrom()) and
 *     CMD_TEXT with the distance ("300 m"), centred in the renderer's header;
 *   - otherwise CMD_CLEAR: the renderer shows Audi's box again. Hidden again only
 *     20 m beyond the threshold, so a distance that jitters at the threshold does
 *     not make the box flicker.
 *
 * A turn that follows at once (a Q8's driver, 2026-12-04: after a turn with the
 * next one within the threshold the picture stayed and only the bar started
 * anew). The distance of a manoeuvre only goes down, so a distance more than
 * 30 m above the one sent last is another manoeuvre, also when it looks the
 * same (two left turns in a row had the same packet key and got no new
 * picture at all). With 60 m or more to go, the renderer gets CMD_CLEAR first:
 * Audi's box and arrow show for GAP_MS, then the new turn comes like a first
 * one, faded in and with its arrow running through. Nearer than that there is
 * no time for it and the new manoeuvre is sent at once. The file
 * <marker>_nogap turns the pause off.
 *
 * BAP directions (descriptor direction and side street bytes) count 256 steps a
 * full turn, counter-clockwise from straight ahead (64 left, 192 right); the
 * renderer counts degrees clockwise (-90 left, 90 right).
 *
 * The roads of the junction. With CarPlay the BAP descriptor's side streets
 * stayed empty on every turn of a drive (A6, 2026-11-30). The iPhone's own
 * angles are in the state file of the dio_manager hook (/tmp/cluster_cp.state,
 * "slot_<n>_junction_angles" of the current slot, signed degrees, negative to
 * the left, as the renderer counts them). When CarPlay guides and the file has
 * them for a turn or a roundabout, they go to the renderer as they are
 * (luka-dev's renderer was made for them), the exit angle too; the file's
 * values are written to the log once per manoeuvre, without names.
 *
 * The lanes. The same file holds the lane set the iPhone points at
 * ("lane_active", "lane_count", "lane_<i>_pos", "_status", "_dir", "_angles",
 * and "lane_guidance_showing"). While the animation is shown they go to the
 * renderer's lane row (CMD_LANES_BEGIN / _LANE / _COMMIT, the iPhone's values
 * as they are: status 2 = recommended, directions in signed degrees), and to
 * the log when they change. CMD_CLEAR takes the row away with the picture.
 *
 * Lane diagnosis (lanediag1, 2026-12-15, log only). Apple Maps shows lanes at
 * junctions where the car only goes straight on ("keep straight", 50 m); for
 * the iPhone these are no manoeuvres, so the animation does not run there and
 * the lanes were neither shown nor logged (Issue 23, an A6 on Asian
 * firmware). laneWatch() reads the same lane set while CarPlay guides and the
 * animation is not shown, from send() and every round of HudTurnFeed's
 * watcher (2 s), and logs each change with the prefix "lane diag (no
 * animation": showing, lane_active, lane_count, the lanes, the distance to the
 * phone's turn and the state file's dist_to_maneuver. dio_cluster.so writes no
 * distance or text of its own for the lane set (its strings: lane_active,
 * lane_count, lane_<i>_pos/_dir/_status/_angles, lane_guidance_showing).
 * Nothing is sent to the renderer for it.
 *
 * The bar with a phone that counts in steps (an S6's driver, 2026-12-03: with
 * Google Maps over CarPlay the bar jumped at 300, 200 and 100 m). Above 100 m
 * Google Maps gives the distance every 100 m only, below that every 10 m; the
 * bar's 16 boxes stand for the threshold, so it lost about five at once. Such a
 * phone is known by its distances, not by its name: a distance at least
 * STEP_MIN below the one before, both under 1000 m, the new one a hundred
 * (or 90 above one: 299 m cut to tens) and 100 m or more. From then on, until
 * the guidance ends, the bar runs on between two distances at the speed the
 * last two gave, and waits where the next one is expected.
 *
 * Google rounds (A6, 2026-12-09: from "100 m" to "90 m" took half as long as
 * from "200 m" to "100 m", so "100 m" comes at about 150 m): a hundred that
 * follows the hundred above it is taken as ROUND_UP more ("300 m" is 349 m, the
 * moment the rounded distance changed), and the bar runs on from there to
 * ROUND_DOWN below the hundred, where the next one comes (249 m: "200 m"), and
 * from 149 m to 100 m, where the 10 m steps begin. So the bar follows the way
 * to the turn, not the rounded number, and does not stand at 100 m. A hundred
 * that does not follow the one above it (after a manoeuvre's first distance,
 * which is exact: 220, then a late "200") is taken as it is. The speed is the
 * 100 m between two such hundreds by the time between them, or the way from
 * the manoeuvre's exact first distance; only from 20 m and 0.3 s on, only
 * between 1 and 70 m/s, none at a new manoeuvre. It is measured, not the car's:
 * a car that stops at a light between two distances has a bar that runs to
 * where the next distance is expected and waits there.
 *
 * A phone that counts finely (Apple Maps: every 10 m) never gets there and its
 * bar is drawn from its distances alone, as before; one that goes back to fine
 * steps above 100 m is taken at its word again. Only the bar: the number in the
 * header and what shows and hides the picture stay the phone's. CarPlay only.
 * The file <marker>_nosmooth turns it off. Every distance of such a phone from
 * 400 m down to the first under 100 m goes to the log with the time since the
 * one before, what it was taken as and where the bar was.
 *
 * What a full bar stands for (tester-02's S6, 2026-12-27). It was the distance
 * from which the turn may be shown; a turn that follows another one comes up
 * much nearer, and its bar was mostly grey from the start (200 m with 500 m in
 * the menu: 6 of 16 boxes; an exit counted from 2100 m and first shown at
 * 1300 m: 4 of 16 at 600 m). barFrom() settles it once for each turn, when it
 * comes up.
 *
 * Java 1.4 source level.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;

public final class TurnAnimation implements Runnable {
    static final String MARKER = "/mnt/app/eso/bin/apps/cluster/turn_anim";
    static final String BUILD = "tempo2";  /* in the log's first line of this class */
    static final int PORT = 19800;
    static final int DEFAULT_METERS = 300;
    static final int HIDE_MARGIN = 20;
    static final int JUMP_METERS = 30;      /* a distance this much above the last one: another manoeuvre */
    static final int GAP_MIN_METERS = 60;   /* the pause only with at least this far to go */
    static final long GAP_MS = 1200L;       /* Audi's picture between two turns that follow at once */
    static final int STEP_MIN = 50;         /* a distance this much below the one before: the phone counts in steps */
    static final int STEP_BELOW = 1000;     /* looked at under this distance only (above it everyone counts in 100 m) */
    static final int STEP_FINE = 100;       /* at this distance and below such a phone counts finely as well */
    static final int ROUND_UP = 49;         /* a hundred that follows the one above came this far before it */
    static final int ROUND_DOWN = 51;       /* ... and the next one comes this far below it */
    static final int SPEED_MIN_METERS = 20; /* a speed only from two distances at least this far apart */
    static final long SPEED_MIN_MS = 300L;  /* ... and this long apart */
    static final int SPEED_MIN = 1000;      /* mm/s: slower than walking is no speed to run on with */
    static final int SPEED_MAX = 70000;     /* mm/s, 252 km/h */
    static final long BAR_TICK_MS = 100L;   /* how often the running bar is looked at */
    static final int BAR_LOG_FROM = 400;    /* the log has such a phone's distances from here down */
    static final int BAR_LOG_MAX = 400;     /* lines a run */

    /*
     * How far before the turn the animation starts (limitFor): the menu's or settings.txt's distance at least, at
     * speed LEAD_S seconds before the turn, at most LEAD_MAX metres; exits and forks on a motorway from EXIT_METERS
     * (that rule is fantao888's, issue 23). The speed is the car's own (CarSpeed) or, without it, the one the phone's
     * distances give.
     */
    static final int LEAD_S = 22;           /* 300 m at 50 km/h */
    static final int LEAD_MAX = 1500;
    static final int EXIT_METERS = 2100;
    static final int EXIT_SPEED = 26667;    /* mm/s, 96 km/h */
    static final long CAR_SPEED_MS = 10000L;    /* the car's own speed counts for this long */
    static final int BAR_S = 15;            /* a full bar stands for at least this many seconds at the car's speed */
    static final int BAR_LEAST = 100;       /* a full bar stands for at least this many metres */
    static final int GUESS_FROM = 5000;     /* a speed from the phone's distances only this near */
    static final int GUESS_MIN_METERS = 100;
    static final long GUESS_MIN_MS = 1500L;
    static final long GUESS_MS = 30000L;    /* ... and it counts for this long */

    /* protocol.h / mh2p/text.h of the renderer */
    static final int CMD_MANEUVER = 0x01;
    static final int CMD_PROGRESS = 0x06;
    static final int CMD_CLEAR = 0x07;
    /** mh2p-cluster: payload[0] 1 = our turn pictures on the head-up display too, 0 = Audi's picture only there. */
    static final int CMD_HUD_TURNS = 0x11;
    /**
     * mh2p-cluster: payload[0] = the navigation's last setKomoViewStyle (1|2 the cockpit's large view, 3|4 the
     * small view of the Performance layout). On the Asian firmware the renderer's picture follows it at once:
     * ALPINE's own box changes only 1 to 2 s later (fantao888's A6, issue23-6, 2026-12-16).
     */
    static final int CMD_BOX_VIEW = 0x12;
    static final int CMD_TEXT = 0x10;
    static final int FLAG_PROGRESS = 0x02;
    static final int FLAG_BAP_GEOMETRY = 0x04;
    static final int FLAG_PROGRESS_EXT = 0x20;
    static final int FLAG_SNAP_TO_ROAD = 0x10;
    static final String CP_STATE = "/tmp/cluster_cp.state";
    static final int CMD_LANES_BEGIN = 0x0c;
    static final int CMD_LANES_LANE = 0x0d;
    static final int CMD_LANES_COMMIT = 0x0e;
    static final int MAX_LANES = 8;
    static final int MAX_LANE_ANGLES = 16;
    static final int MAX_SIDES = 18;

    /* maneuver.h of the renderer */
    static final int ICON_TURN = 2;
    static final int ICON_UTURN = 3;
    static final int ICON_EXIT = 5;
    static final int ICON_ROUNDABOUT = 6;
    static final int ICON_ARRIVED = 7;
    static final int ICON_LANE_CHANGE = 8;
    static final int ICON_ROUNDABOUT_EXIT = 9;

    /* the distance in the renderer's header, as Audi's (navigation's dtm.svg: centred at x 147,
     * baseline 37, 32 px): centred, cap height 23, capitals from row 14 */
    static final int TEXT_ALIGN = 1;
    static final int TEXT_CAP = 23;
    static final int TEXT_X = 147;
    static final int TEXT_Y = 14;

    private static final Object STATE = new Object();
    private static boolean started;
    private static int threshold = DEFAULT_METERS;
    /* the phone's guidance as last handed over */
    private static boolean guiding;
    /* what HudTurnFeed said last, before the cockpit menu's row "Turn Animation" (ModSettings) */
    private static boolean phoneGuides;
    private static int element = -1;
    private static int direction;
    private static byte[] sides;
    private static int meters = -1;
    private static String distance = "";
    private static boolean carplay;
    private static boolean dirty;
    /* what the renderer was told about the head-up display (CMD_HUD_TURNS); -1 = nothing yet */
    private static int sentHud = -1;
    /* the navigation's last setKomoViewStyle (0 = none yet), and whether the renderer still has to be told */
    private static int view;
    private static boolean viewDirty;
    private static boolean connectedNew;
    /* the bar between two distances, see track() */
    private static boolean barSteps;        /* the phone counts in steps */
    private static int barMeters = -1;      /* this manoeuvre's distance as last given, -1 = none */
    private static long barAt;              /* when it came */
    private static int barSpeed;            /* mm/s from the last two distances, 0 = not known */
    private static int barBase = -1;        /* what barMeters is taken as: the way to the turn when it came */
    private static int barFloor;            /* where the next distance is expected: the bar waits there */
    private static int barKnown = -1;       /* the last distance that was the way itself, for the speed; -1 = none */
    private static long barKnownAt;
    private static int barElement = -1;
    private static int barDirection;
    private static StringBuffer barNotes;   /* lines for the log, written by the writer thread */
    private static int barLogged;

    /* the speed for limitFor(). The car's own: written by CarSpeed, on its own lock */
    private static final Object SPEED = new Object();
    private static int carSpeed = -1;       /* mm/s, -1 = none */
    private static long carSpeedAt;
    /* the one from the phone's distances, see guess(); STATE held */
    private static int guessSpeed = -1;     /* mm/s, -1 = none */
    private static long guessSpeedAt;
    private static int guessMeters = -1;    /* the distance it is measured from, -1 = none */
    private static long guessAt;
    private static boolean guessExact;      /* guessMeters is where the car was then, not a rounded one it was in already */
    private static int guessElement = -1;
    private static boolean relimit;         /* the menu's distance changed: a turn that is shown is looked at anew */

    private static OutputStream out;        /* the renderer's connection, guarded by STATE */
    private static Socket socket;

    /* what the renderer has, writer thread only */
    private static boolean sentShown;
    private static String sentKey = "";
    private static int sentLevel = -1;
    private static int sentMeters = -1;
    private static int shownFull;           /* the metres a full bar stands for, for the turn that is shown */
    private static int shownLimit;          /* the distance the turn that is shown started from; it keeps it to its end */
    private static long gapUntil;
    private static String sentText = "";
    private static String lastLog = "";
    private static String sentLaneKey = "";
    private static final Object LANE_DIAG = new Object();
    private static String idleLaneKey = "";     /* lanediag1: the lane set last logged outside the animation */
    private static int laneToken;
    private static int laneEvent;
    private static boolean barTick;         /* the bar is running on: look at it every BAR_TICK_MS */
    private static boolean barOff;          /* <marker>_nosmooth is there */

    private final boolean acceptor;

    private TurnAnimation(boolean acceptor) {
        this.acceptor = acceptor;
    }

    static boolean on() {
        try {
            return new File(MARKER).exists();
        } catch (Throwable t) {
            return false;
        }
    }

    /** Starts the listener and the writer once, if the marker is there. Never throws. */
    static void start() {
        synchronized (STATE) {
            if (started || !on()) {
                return;
            }
            started = true;
            threshold = menuDistance();
        }
        try {
            Thread a = new Thread(new TurnAnimation(true), "TurnAnimation-accept");
            a.setDaemon(true);
            a.start();
            Thread w = new Thread(new TurnAnimation(false), "TurnAnimation-write");
            w.setDaemon(true);
            w.start();
            HudTurnFeed.log("turn animation: on, from " + threshold + " m, waiting for the renderer on 127.0.0.1:"
                    + PORT + " (" + BUILD + ")");
        } catch (Throwable t) {
            HudTurnFeed.log("turn animation: could not start: " + t);
        }
    }

    /** The least distance: chosen in the cockpit menu, else as installed. Never throws. */
    public static int menuDistance() {
        int installed = readThreshold();
        try {
            return ModSettings.distance(installed);
        } catch (Throwable t) {
            return installed;
        }
    }

    /** The car's own speed in mm/s, -1 = not known now (CarSpeed, often: store only). */
    static void carSpeed(int mms) {
        synchronized (SPEED) {
            carSpeed = mms;
            carSpeedAt = System.currentTimeMillis();
        }
    }

    /**
     * The metres a full bar stands for, settled when a turn comes up: the way that is left then, at least what the
     * car covers in BAR_S seconds (so a turn that comes up very near is not drawn as a long way), at least BAR_LEAST;
     * never more than the distance the turn may be shown from. toTurn is the bar's own distance (barDistance()).
     */
    static int barFrom(int toTurn, int mms, int limit) {
        long far = mms > 0 ? (long) mms * BAR_S / 1000L : 0L;
        int full = Math.max(Math.max(toTurn, BAR_LEAST), (int) Math.min(far, (long) limit));
        return Math.min(full, limit);
    }

    private static int carSpeedNow(long now) {
        synchronized (SPEED) {
            return carSpeed >= 0 && now - carSpeedAt <= CAR_SPEED_MS ? carSpeed : -1;
        }
    }

    static boolean exitOrFork(int el) {
        return el >= 15 && el <= 20;            /* exits, service roads, forks */
    }

    /** From how many metres on the manoeuvre is shown: least is the menu's distance, mms the speed (-1 = not known). */
    static int limitFor(int el, int least, int mms) {
        int limit = least;
        if (mms > 0) {
            long far = (long) mms * LEAD_S / 1000L;
            limit = Math.max(limit, (int) Math.min(far, (long) LEAD_MAX));
            if (mms >= EXIT_SPEED && exitOrFork(el)) {
                limit = Math.max(limit, EXIT_METERS);
            }
        }
        return limit;
    }

    /**
     * STATE held (update()). The speed from the phone's distances: over at least GUESS_MIN_METERS and GUESS_MIN_MS
     * of one manoeuvre. A phone that rounds to hundreds is somewhere within its first one, so the way is measured
     * from the next one on: from the first one on, 100 m in 2 s would come out at 180 km/h.
     */
    static void guess(boolean guides, int el, int toTurn, long now) {
        synchronized (STATE) {
            if (!guides || toTurn < 0 || toTurn > GUESS_FROM || el != guessElement || guessMeters < 0
                    || toTurn > guessMeters) {
                /* nothing to go by, or another manoeuvre: its way starts here, the speed stays for GUESS_MS */
                guessElement = el;
                guessMeters = guides && toTurn >= 0 && toTurn <= GUESS_FROM ? toTurn : -1;
                guessAt = now;
                guessExact = !hundred(toTurn);
                if (!guides) {
                    guessSpeed = -1;
                }
                return;
            }
            if (toTurn == guessMeters) {
                return;
            }
            if (!guessExact) {
                guessMeters = toTurn;
                guessAt = now;
                guessExact = true;
                return;
            }
            int way = guessMeters - toTurn;
            long ms = now - guessAt;
            if (way < GUESS_MIN_METERS || ms < GUESS_MIN_MS) {
                return;
            }
            long v = way * 1000000L / ms;
            if (v <= SPEED_MAX) {
                guessSpeed = (int) v;
                guessSpeedAt = now;
            }
            guessMeters = toTurn;
            guessAt = now;
        }
    }

    /* The cockpit menu's row: off, the renderer is told that nobody guides, and Audi's own picture stays. */
    private static boolean allowed() {
        try {
            return ModSettings.on(ModSettings.ANIMATION, true);
        } catch (Throwable t) {
            return true;
        }
    }

    /** The row was switched (HudTurnFeed.settingChanged): takes effect at once, not at the phone's next word. */
    static void settingChanged() {
        synchronized (STATE) {
            if (!started) {
                return;
            }
            int least = menuDistance();
            if (least != threshold) {
                threshold = least;
                relimit = true;
            }
            boolean g = phoneGuides && allowed();
            /* also when only the Head-up Display row changed: send() tells the renderer (CMD_HUD_TURNS) */
            guiding = g;
            dirty = true;
            STATE.notifyAll();
        }
    }

    /**
     * The navigation's setKomoViewStyle (HudTurnFeed.viewCall, on the navigation's thread inside KOMOCaller's
     * monitor): store and wake only, the writer sends it before anything else.
     */
    static void viewStyle(int v) {
        synchronized (STATE) {
            if (v == view) {
                return;
            }
            view = v;
            viewDirty = true;
            STATE.notifyAll();
        }
    }

    /** The phone's guidance as HudTurnFeed has it now (its lock held: store and wake only). */
    static void update(boolean guides, int mainElement, int dir, byte[] sideStreets, int toTurn, String text,
            boolean fromCarPlay) {
        synchronized (STATE) {
            if (!started) {
                return;
            }
            long now = System.currentTimeMillis();
            track(guides, mainElement, dir, toTurn, fromCarPlay, now);
            guess(guides, mainElement, toTurn, now);
            phoneGuides = guides;
            guiding = guides && allowed();
            element = mainElement;
            direction = dir;
            sides = sideStreets;
            meters = toTurn;
            distance = text != null ? text : "";
            carplay = fromCarPlay;
            dirty = true;
            STATE.notifyAll();
        }
    }

    public void run() {
        if (this.acceptor) {
            accept();
        } else {
            write();
        }
    }

    /* ---- the renderer's connection ---- */

    private static void accept() {
        ServerSocket server = null;
        while (true) {
            try {
                if (server == null) {
                    server = new ServerSocket(PORT, 1, InetAddress.getByName("127.0.0.1"));
                }
                Socket s = server.accept();
                s.setTcpNoDelay(true);
                OutputStream o = s.getOutputStream();
                final InputStream in = s.getInputStream();
                synchronized (STATE) {
                    closeLocked();
                    socket = s;
                    out = o;
                    connectedNew = true;
                    dirty = true;
                    viewDirty = view > 0;
                    STATE.notifyAll();
                }
                HudTurnFeed.log("turn animation: renderer connected");
                /* the renderer's heartbeats and events: read and dropped, so its sends never block */
                Thread r = new Thread(new Runnable() {
                    public void run() {
                        byte[] b = new byte[512];
                        try {
                            while (in.read(b) >= 0) {
                            }
                        } catch (Throwable t) {
                        }
                    }
                }, "TurnAnimation-read");
                r.setDaemon(true);
                r.start();
            } catch (Throwable t) {
                HudTurnFeed.log("turn animation: listening failed: " + t);
                try {
                    if (server != null) {
                        server.close();
                    }
                } catch (Throwable u) {
                }
                server = null;
                sleep(5000L);
            }
        }
    }

    /* STATE held */
    private static void closeLocked() {
        try {
            if (socket != null) {
                socket.close();
            }
        } catch (Throwable t) {
        }
        socket = null;
        out = null;
    }

    private static void write() {
        while (true) {
            boolean guides, fresh, cp, anew;
            int el, dir, m, limit, least, speed;
            String from;
            byte[] sd;
            String text;
            OutputStream o;
            String notes = null;
            boolean tick = false;
            OutputStream vo = null;
            int v = 0;
            synchronized (STATE) {
                while (!dirty && !tick && !viewDirty) {
                    try {
                        if (barTick) {
                            STATE.wait(BAR_TICK_MS);
                            tick = !dirty && !viewDirty;
                        } else {
                            STATE.wait();
                        }
                    } catch (InterruptedException e) {
                    }
                }
                if (barNotes != null) {
                    notes = barNotes.toString();
                    barNotes = null;
                }
                if (viewDirty) {
                    viewDirty = false;
                    vo = out;
                    v = view;
                }
                if (tick) {
                    o = out;
                } else {
                    o = null;
                }
            }
            if (vo != null) {
                /* the cockpit's view first: the renderer's style follows it at once (CMD_BOX_VIEW) */
                try {
                    byte[] p = simple(CMD_BOX_VIEW);
                    p[2] = (byte) v;
                    vo.write(p);
                    vo.flush();
                } catch (Throwable t) {
                    barTick = false;
                    HudTurnFeed.log("turn animation: renderer gone (" + t + ")");
                    synchronized (STATE) {
                        if (out == vo) {
                            closeLocked();
                        }
                    }
                }
            }
            if (notes != null) {
                logNotes(notes);
            }
            if (tick) {
                /* nothing new from the phone: only the bar, where it has run on to */
                if (o == null) {
                    barTick = false;
                    continue;
                }
                try {
                    runBar(o);
                } catch (Throwable t) {
                    barTick = false;
                    HudTurnFeed.log("turn animation: renderer gone (" + t + ")");
                    synchronized (STATE) {
                        if (out == o) {
                            closeLocked();
                        }
                    }
                }
                continue;
            }
            synchronized (STATE) {
                if (!dirty) {
                    continue;
                }
                dirty = false;
                guides = guiding;
                el = element;
                dir = direction;
                sd = sides;
                m = meters;
                text = distance;
                cp = carplay;
                least = threshold;
                anew = relimit;
                relimit = false;
                long now = System.currentTimeMillis();
                speed = carSpeedNow(now);
                from = "the car's";
                if (speed < 0) {
                    speed = guessSpeed >= 0 && now - guessSpeedAt <= GUESS_MS ? guessSpeed : -1;
                    from = "from the phone's distances";
                }
                limit = limitFor(el, least, speed);
                fresh = connectedNew;
                connectedNew = false;
                o = out;
            }
            if (o == null) {
                barTick = false;
                continue;
            }
            String why = "at least " + least + " m, " + (speed < 0 ? "speed not known"
                    : (int) ((speed * 36L + 5000L) / 10000L) + " km/h, " + from);
            long left = gapUntil - System.currentTimeMillis();
            if (left > 0L && !fresh) {
                /* between two turns that follow at once: Audi's picture stays for the rest of the pause */
                synchronized (STATE) {
                    try {
                        STATE.wait(left);
                    } catch (InterruptedException e) {
                    }
                    dirty = true;
                }
                continue;
            }
            if (sentShown && !fresh && guides && m < 0 && icon(el) >= 0) {
                /*
                 * At a new manoeuvre the phone integrations hand over the manoeuvre first and its distance
                 * right after (HudTurnFeed takes the old distance back in between): wait a little for it
                 * rather than showing Audi's box for a moment.
                 */
                boolean newer;
                synchronized (STATE) {
                    if (!dirty && !viewDirty) {
                        try {
                            STATE.wait(1500L);
                        } catch (InterruptedException e) {
                        }
                    }
                    newer = dirty || viewDirty;
                    if (viewDirty) {
                        dirty = true;   /* the view goes out first, then this turn is looked at again */
                    }
                }
                if (newer) {
                    continue;
                }
            }
            try {
                send(o, fresh, guides, el, dir, sd, m, text, limit, speed, anew, why, cp);
            } catch (Throwable t) {
                barTick = false;
                HudTurnFeed.log("turn animation: renderer gone (" + t + ")");
                synchronized (STATE) {
                    if (out == o) {
                        closeLocked();
                    }
                }
            }
        }
    }

    private static void send(OutputStream o, boolean fresh, boolean guides, int el, int dir, byte[] sd, int m,
            String text, int limit, int speed, boolean anew, String why, boolean cp) throws Exception {
        int hud = hudOn() ? 1 : 0;
        if (fresh || hud != sentHud) {
            /*
             * The cockpit menu's Head-up Display row: off, HudTurnFeed gives the display back to Audi's
             * navigation, and the renderer has to stop drawing our turn there as well (tester-02, S6, dev9,
             * 2026-12-13: the arrow stayed on the display after the row was switched off).
             */
            byte[] p = simple(CMD_HUD_TURNS);
            p[2] = (byte) hud;
            o.write(p);
            o.flush();
            if (!fresh || hud == 0) {
                say("turn animation: head-up display " + (hud == 1 ? "with our turn pictures" : "with Audi's picture only")
                        + " (cockpit menu)");
            }
            sentHud = hud;
        }
        if (fresh) {
            sentShown = false;
            sentKey = "";
            sentLevel = -1;
            sentMeters = -1;
            gapUntil = 0L;
            sentText = "";
            sentLaneKey = "";
        }
        byte[] turn = guides ? maneuver(el, dir, sd, 16) : null;
        boolean another = sentShown && sentMeters >= 0 && m > sentMeters + JUMP_METERS;
        /* a turn that is shown keeps the distance it started from: it does not go away when the car slows down */
        boolean keep = sentShown && !another && !anew;
        if (keep) {
            limit = shownLimit;
        }
        int hideAt = sentShown && !anew ? limit + HIDE_MARGIN : limit;
        boolean show = turn != null && m >= 0 && m <= hideAt;
        if (!show) {
            if (sentShown || fresh) {
                o.write(simple(CMD_CLEAR));
                o.flush();
                say("turn animation: Audi's box (" + (!guides ? "the phone does not guide"
                        : turn == null ? "element " + el + " is not drawn"
                        : m < 0 ? "no distance" : m + " m to the turn") + ")");
            }
            sentShown = false;
            sentKey = "";
            sentLevel = -1;
            sentMeters = -1;
            sentText = "";
            sentLaneKey = "";
            barTick = false;
            laneWatch("turn update");
            return;
        }
        if (another && m >= GAP_MIN_METERS && !new File(MARKER + "_nogap").exists()) {
            o.write(simple(CMD_CLEAR));
            o.flush();
            say("turn animation: another turn follows at once (" + m + " m after " + sentMeters + " m): Audi's box for "
                    + GAP_MS + " ms, then the new turn");
            sentShown = false;
            sentKey = "";
            sentLevel = -1;
            sentMeters = -1;
            sentText = "";
            sentLaneKey = "";
            gapUntil = System.currentTimeMillis() + GAP_MS;
            barTick = false;
            synchronized (STATE) {
                dirty = true;
                STATE.notifyAll();
            }
            return;
        }
        shownLimit = limit;
        barOff = new File(MARKER + "_nosmooth").exists();
        long now = System.currentTimeMillis();
        int bar = barOff ? m : barDistance(m, now);
        if (!sentShown || another) {
            shownFull = barFrom(bar, speed, limit);     /* the menu's distance changed meanwhile: the bar stays */
        }
        if (!keep) {
            say("turn animation: shown from " + limit + " m on (" + why + "), now " + m + " m, a full bar is "
                    + shownFull + " m");
        }
        int lv = level(bar, shownFull);
        String body = cp ? readFile(CP_STATE, 16384) : null;
        int[] raw = body != null ? readRaw(body) : null;
        String key = el + "/" + dir + "/" + hex(sd) + "/" + (raw != null ? csv(raw) : "");
        sentMeters = m;
        if (!sentShown || another || !key.equals(sentKey)) {
            byte[] p = raw != null ? withRaw(maneuver(el, dir, sd, lv), raw) : maneuver(el, dir, sd, lv);
            o.write(p);
            sentKey = key;
            sentLevel = lv;
            say("turn animation: element " + el + " direction " + dir + " (" + degrees(dir) + " deg), side streets "
                    + (sd != null ? sd.length : 0) + " [" + hex(sd) + "], " + m + " m"
                    + (raw != null ? ", CarPlay's roads used: exit " + raw[0] + " deg, roads [" + csv(raw, 1) + "]" : ""));
        } else if (lv != sentLevel) {
            o.write(progress(lv));
            sentLevel = lv;
        }
        String t = text;
        if (!t.equals(sentText) || !sentShown) {
            o.write(text(t));
            sentText = t;
        }
        int[][] lanes = body != null ? readLanes(body) : null;
        int showing = body != null ? intValue(body, "lane_guidance_showing", 1) : 1;
        String lk = lanes != null ? showing + ":" + laneText(lanes) : "";
        if (!lk.equals(sentLaneKey)) {
            if (lanes != null) {
                o.write(laneSet(++laneToken, ++laneEvent, lanes, showing != 0));
                say("turn animation: CarPlay lanes (showing " + showing + "): " + laneText(lanes));
            } else {
                o.write(laneSet(++laneToken, ++laneEvent, new int[0][], false));
                say("turn animation: CarPlay lanes gone");
            }
            sentLaneKey = lk;
        }
        o.flush();
        sentShown = true;
        barTick = !barOff && barRuns(m, now);
    }

    /* ---- the bar between two distances of a phone that counts in steps ---- */

    /**
     * STATE held (update()). Follows the distances of one manoeuvre as the phone gives them: whether it
     * counts in steps, and how fast the car was between the last two.
     */
    static void track(boolean guides, int el, int dir, int toTurn, boolean cp, long now) {
        synchronized (STATE) {
            if (!guides || !cp) {
                barSteps = false;
            }
            if (!guides || !cp || toTurn < 0 || el != barElement || dir != barDirection) {
                /* no distance, or another manoeuvre: nothing of the one before counts */
                barElement = el;
                barDirection = dir;
                first(guides && cp ? toTurn : -1, now);
                return;
            }
            if (toTurn == barMeters) {
                return;
            }
            if (barMeters < 0 || toTurn > barMeters) {
                /* the first distance, another manoeuvre with the same arrow, or the distance went up a little */
                first(toTurn, now);
                return;
            }
            int before = barMeters;
            int step = before - toTurn;
            long ms = now - barAt;
            int ran = barSteps && !barOff ? ranOn(barBase, barSpeed, ms, barFloor) : before;
            boolean was = barSteps;
            boolean hundred = hundred(toTurn);
            if (before < STEP_BELOW) {
                if (step >= STEP_MIN && hundred) {
                    barSteps = true;
                } else if (toTurn > STEP_FINE && !hundred) {
                    /* a distance between two hundreds that is not a manoeuvre's first: it counts finely */
                    barSteps = false;
                }
            }
            /* the hundred after the one above it: the rounded distance changed just now */
            boolean next = barSteps && hundred && hundred(before) && meant(before) == meant(toTurn) + 100;
            int base = next ? meant(toTurn) + ROUND_UP : toTurn;
            if (next) {
                /* 100 m since the hundred above, or the way since the manoeuvre's exact first distance */
                long way = barKnown >= 0 ? barKnown - base : 100L;
                long time = barKnown >= 0 ? now - barKnownAt : ms;
                long v = way >= SPEED_MIN_METERS && time >= SPEED_MIN_MS ? way * 1000000L / time : 0L;
                barSpeed = v >= SPEED_MIN && v <= SPEED_MAX ? (int) v : 0;
            } else if (!hundred) {
                if (step >= SPEED_MIN_METERS && ms >= SPEED_MIN_MS) {
                    long v = (long) step * 1000000L / ms;
                    barSpeed = v >= SPEED_MIN && v <= SPEED_MAX ? (int) v : 0;
                } else if (step >= SPEED_MIN_METERS) {
                    barSpeed = 0;
                }
            }
            /* a hundred that came late (after an exact distance) says nothing new about the speed */
            if (next || !hundred) {
                barKnown = base;
                barKnownAt = now;
            }
            barMeters = toTurn;
            barAt = now;
            barBase = base;
            barFloor = floor(toTurn);
            if (barSteps != was) {
                note(barSteps ? "turn animation: bar: the phone counts in steps (" + toTurn + " m after " + before
                        + " m): the bar runs on between its distances"
                        : "turn animation: bar: the phone counts finely again (" + toTurn + " m after " + before
                                + " m): the bar follows its distances alone");
            }
            if (barSteps && before >= STEP_FINE && before <= BAR_LOG_FROM) {
                note("turn animation: bar: " + toTurn + " m from the phone" + (base != toTurn ? ", taken as " + base + " m" : "")
                        + ", " + tenths(ms) + " s after " + before + " m ("
                        + (barSpeed > 0 ? barSpeed * 36 / 10000 + " km/h" : "no speed from that")
                        + "), the bar was at " + ran + " m");
            }
        }
    }

    /* STATE held. A manoeuvre's first distance (or none): exact when it is no hundred, no speed yet. */
    private static void first(int toTurn, long now) {
        barMeters = toTurn;
        barAt = now;
        barSpeed = 0;
        barBase = toTurn;
        barFloor = toTurn >= 0 ? floor(toTurn) : 0;
        if (toTurn >= 0 && !hundred(toTurn)) {
            barKnown = toTurn;
            barKnownAt = now;
        } else {
            barKnown = -1;
        }
    }

    /** A hundred from 100 m on, or the 90 above one that 299 m cut to tens makes. */
    static boolean hundred(int m) {
        return m >= STEP_FINE && (m % 100 == 0 || m % 100 == 90);
    }

    /** The hundred such a distance stands for (290: 300). */
    static int meant(int m) {
        return (m + 10) / 100 * 100;
    }

    /**
     * Where the distance after m is expected, for a phone that rounds to hundreds: ROUND_DOWN below the
     * hundred m rounds to (300 and 320: 249, where "200 m" comes), but not below 100 m, where its
     * 10 m steps begin.
     */
    static int floor(int m) {
        int f = (hundred(m) ? meant(m) : (m + 50) / 100 * 100) - ROUND_DOWN;
        return f < STEP_FINE ? STEP_FINE : f;
    }

    /* STATE held */
    private static void note(String line) {
        if (barLogged >= BAR_LOG_MAX) {
            return;
        }
        ++barLogged;
        if (barNotes == null) {
            barNotes = new StringBuffer();
        } else {
            barNotes.append('\n');
        }
        barNotes.append(line);
    }

    private static void logNotes(String notes) {
        java.util.StringTokenizer t = new java.util.StringTokenizer(notes, "\n");
        while (t.hasMoreTokens()) {
            HudTurnFeed.log(t.nextToken());
        }
    }

    private static String tenths(long ms) {
        long t = (ms + 50L) / 100L;
        return t / 10L + "." + t % 10L;
    }

    /**
     * Where a distance has run on to: m metres it was, ms milliseconds ago, at mms millimetres a
     * second. Never below floor (where the next distance is expected), and at or below it and
     * without a speed it is the distance itself.
     */
    static int ranOn(int m, int mms, long ms, int floor) {
        if (m <= floor || mms <= 0 || ms <= 0L) {
            return m;
        }
        long left = m - (long) mms * ms / 1000000L;
        return left < floor ? floor : (int) left;
    }

    /** The distance the bar is drawn for: the phone's m, run on when the phone counts in steps. */
    static int barDistance(int m, long now) {
        synchronized (STATE) {
            if (!barSteps || m != barMeters) {
                return m;
            }
            return ranOn(barBase, barSpeed, now - barAt, barFloor);
        }
    }

    /** Is the bar still on its way to where the next distance is expected? */
    static boolean barRuns(int m, long now) {
        synchronized (STATE) {
            return barSteps && m == barMeters && barSpeed > 0 && barBase > barFloor
                    && ranOn(barBase, barSpeed, now - barAt, barFloor) > barFloor;
        }
    }

    /* Writer thread, between two words of the phone: the bar where it has run on to. It only goes down here. */
    private static void runBar(OutputStream o) throws Exception {
        int m;
        synchronized (STATE) {
            m = guiding ? meters : -1;
        }
        if (!sentShown || barOff || m < 0 || m != sentMeters) {
            barTick = false;
            return;
        }
        long now = System.currentTimeMillis();
        int lv = level(barDistance(m, now), shownFull);
        if (lv < sentLevel) {
            o.write(progress(lv));
            o.flush();
            sentLevel = lv;
        }
        barTick = barRuns(m, now);
    }

    private static void say(String line) {
        if (!line.equals(lastLog)) {
            lastLog = line;
            HudTurnFeed.log(line);
        }
    }

    /* ---- CarPlay's own junction (the dio_manager hook's state file) ---- */

    private static String lastRaw = "";

    /**
     * The current slot's exit angle and junction angles from the state file, as
     * { exit, angle, angle, ... } in signed degrees; null when the file has none
     * (or no usable exit angle). Logs the slot's junction values when they change.
     */
    static int[] readRaw(String body) {
        String cur = value(body, "current_slot");
        if (cur == null || cur.length() == 0 || cur.charAt(0) == '-') {
            return null;
        }
        String pre = "slot_" + cur + "_";
        String type = value(body, pre + "type");
        String jtype = value(body, pre + "junction_type");
        String exit = value(body, pre + "exit_angle");
        String angles = value(body, pre + "junction_angles");
        String line = "turn animation: CarPlay slot " + cur + ": type " + type + ", junction type " + jtype
                + ", exit angle " + exit + ", junction angles [" + (angles != null ? angles : "") + "]";
        if (!line.equals(lastRaw)) {
            lastRaw = line;
            HudTurnFeed.log(line);
        }
        int[] a = parseInts(angles);
        int e;
        try {
            e = Integer.parseInt(exit != null ? exit.trim() : "");
        } catch (NumberFormatException x) {
            return null;
        }
        if (a == null || a.length == 0 || e < -180 || e > 180) {
            return null;
        }
        int n = Math.min(a.length, MAX_SIDES);
        int[] out = new int[1 + n];
        out[0] = e;
        int k = 1;
        for (int i = 0; i < n; ++i) {
            if (a[i] >= -180 && a[i] <= 180) {
                out[k++] = a[i];
            }
        }
        if (k == 1) {
            return null;
        }
        if (k < out.length) {
            int[] t = new int[k];
            System.arraycopy(out, 0, t, 0, k);
            out = t;
        }
        return out;
    }

    /** CMD_MANEUVER with CarPlay's exit angle and roads in place of the BAP ones (turns and roundabouts). */
    static byte[] withRaw(byte[] p, int[] raw) {
        if (p == null || raw == null || raw.length < 2) {
            return p;
        }
        int ic = p[2];
        if (ic != ICON_TURN && ic != ICON_ROUNDABOUT) {
            return p;
        }
        int ex = raw[0] * 2;
        p[4] = (byte) (ex >> 8);
        p[5] = (byte) ex;
        int n = Math.min(raw.length - 1, MAX_SIDES);
        for (int i = 0; i < MAX_SIDES; ++i) {
            int a = i < n ? raw[1 + i] * 2 : 0;
            p[8 + 2 * i] = (byte) (a >> 8);
            p[9 + 2 * i] = (byte) a;
        }
        p[7] = (byte) n;
        if (ic == ICON_ROUNDABOUT) {
            p[1] = (byte) (p[1] | FLAG_SNAP_TO_ROAD);   /* the roads include the exit: let it snap */
        }
        return p;
    }

    /**
     * The lane set of the state file as { position, status, direction, angle, ... } per lane,
     * at most 8 lanes and 16 angles; null when "lane_active" is not set or there are none.
     */
    static int[][] readLanes(String body) {
        String act = value(body, "lane_active");
        if (act == null || !(act.equals("true") || act.equals("1"))) {
            return null;
        }
        int n = intValue(body, "lane_count", 0);
        if (n <= 0) {
            return null;
        }
        if (n > MAX_LANES) {
            n = MAX_LANES;
        }
        int[][] out = new int[n][];
        for (int i = 0; i < n; ++i) {
            String pre = "lane_" + i + "_";
            int[] a = parseInts(value(body, pre + "angles"));
            int k = a != null ? Math.min(a.length, MAX_LANE_ANGLES) : 0;
            int[] l = new int[3 + k];
            l[0] = intValue(body, pre + "pos", 65535);
            l[1] = intValue(body, pre + "status", 255);
            l[2] = intValue(body, pre + "dir", 1000);
            for (int j = 0; j < k; ++j) {
                l[3 + j] = a[j];
            }
            out[i] = l;
        }
        return out;
    }

    /**
     * lanediag1, log only: the state file's lane set while CarPlay guides and the animation is not shown,
     * each change once. From send() outside the animation and from HudTurnFeed's watcher. Never throws.
     */
    static void laneWatch(String why) {
        try {
            boolean cp, guides, shown;
            int m;
            synchronized (STATE) {
                if (!started) {
                    return;
                }
                cp = carplay;
                guides = phoneGuides;
                m = meters;
                shown = sentShown;
            }
            if (!cp || !guides || shown) {
                synchronized (LANE_DIAG) {
                    idleLaneKey = "";       /* the next look outside the animation logs anew */
                }
                return;
            }
            String body = readFile(CP_STATE, 16384);
            String line;
            String key;
            if (body == null) {
                key = "no file";
                line = "no " + CP_STATE;
            } else {
                int[][] lanes = readLanes(body);
                int showing = intValue(body, "lane_guidance_showing", -1);
                String act = value(body, "lane_active");
                int count = intValue(body, "lane_count", -1);
                key = showing + "/" + act + "/" + count + "/" + (lanes != null ? laneText(lanes) : "");
                line = "showing " + showing + ", lane_active " + act + ", lane_count " + count
                        + (lanes != null ? ": " + laneText(lanes) : ", no lane set") + "; phone's turn " + m
                        + " m, state file dist_to_maneuver " + value(body, "dist_to_maneuver") + " units "
                        + value(body, "dist_to_maneuver_units");
            }
            synchronized (LANE_DIAG) {
                if (key.equals(idleLaneKey)) {
                    return;
                }
                idleLaneKey = key;
            }
            HudTurnFeed.log("lane diag (no animation, " + why + "): " + line);
        } catch (Throwable t) {
        }
    }

    /** One lane transaction for the renderer: BEGIN, a LANE per lane, COMMIT (48 bytes each). */
    static byte[] laneSet(int token, int event, int[][] lanes, boolean showing) {
        int n = Math.min(lanes.length, MAX_LANES);
        byte[] out = new byte[48 * (n + 2)];
        byte[] p = new byte[48];
        p[0] = (byte) CMD_LANES_BEGIN;
        be32(p, 2, token);
        p[6] = (byte) n;
        p[7] = 1;                                   /* complete */
        p[8] = (byte) (showing ? 1 : 0);
        be32(p, 10, event);
        System.arraycopy(p, 0, out, 0, 48);
        for (int i = 0; i < n; ++i) {
            int[] l = lanes[i];
            int k = Math.min(l.length - 3, MAX_LANE_ANGLES);
            p = new byte[48];
            p[0] = (byte) CMD_LANES_LANE;
            be32(p, 2, token);
            p[6] = (byte) i;
            p[7] = (byte) (l[0] >> 8);
            p[8] = (byte) l[0];
            p[9] = (byte) l[1];
            p[10] = (byte) k;
            p[11] = (byte) (l[2] >> 8);
            p[12] = (byte) l[2];
            for (int j = 0; j < k; ++j) {
                p[13 + 2 * j] = (byte) (l[3 + j] >> 8);
                p[14 + 2 * j] = (byte) l[3 + j];
            }
            System.arraycopy(p, 0, out, 48 * (i + 1), 48);
        }
        p = new byte[48];
        p[0] = (byte) CMD_LANES_COMMIT;
        be32(p, 2, token);
        System.arraycopy(p, 0, out, 48 * (n + 1), 48);
        return out;
    }

    private static void be32(byte[] p, int at, int v) {
        p[at] = (byte) (v >> 24);
        p[at + 1] = (byte) (v >> 16);
        p[at + 2] = (byte) (v >> 8);
        p[at + 3] = (byte) v;
    }

    private static String laneText(int[][] lanes) {
        StringBuffer s = new StringBuffer();
        for (int i = 0; i < lanes.length; ++i) {
            if (i > 0) {
                s.append("; ");
            }
            s.append("pos ").append(lanes[i][0]).append(" status ").append(lanes[i][1]).append(" dir ")
                    .append(lanes[i][2]).append(" [").append(csv(lanes[i], 3)).append(']');
        }
        return s.toString();
    }

    private static int intValue(String body, String key, int dflt) {
        String v = value(body, key);
        if (v == null) {
            return dflt;
        }
        try {
            return Integer.parseInt(v.trim());
        } catch (NumberFormatException e) {
            return dflt;
        }
    }

    /* "key:type:value" lines of the hook's state file */
    private static String value(String body, String key) {
        int at = 0;
        while (at < body.length()) {
            int end = body.indexOf('\n', at);
            if (end < 0) {
                end = body.length();
            }
            if (body.startsWith(key + ":", at)) {
                int c2 = body.indexOf(':', at + key.length() + 1);
                if (c2 >= 0 && c2 < end) {
                    return body.substring(c2 + 1, end).trim();
                }
            }
            at = end + 1;
        }
        return null;
    }

    private static int[] parseInts(String csv) {
        if (csv == null || csv.length() == 0) {
            return null;
        }
        java.util.StringTokenizer t = new java.util.StringTokenizer(csv, ", ");
        int[] v = new int[t.countTokens()];
        int n = 0;
        while (t.hasMoreTokens()) {
            try {
                v[n] = Integer.parseInt(t.nextToken());
                ++n;
            } catch (NumberFormatException e) {
            }
        }
        if (n < v.length) {
            int[] s = new int[n];
            System.arraycopy(v, 0, s, 0, n);
            return s;
        }
        return v;
    }

    private static String csv(int[] v) {
        return csv(v, 0);
    }

    private static String csv(int[] v, int from) {
        StringBuffer s = new StringBuffer();
        for (int i = from; i < v.length; ++i) {
            if (i > from) {
                s.append(' ');
            }
            s.append(v[i]);
        }
        return s.toString();
    }

    private static String readFile(String path, int max) {
        FileInputStream in = null;
        try {
            File f = new File(path);
            if (!f.exists()) {
                return null;
            }
            in = new FileInputStream(f);
            byte[] b = new byte[max];
            int n = 0;
            while (n < max) {
                int r = in.read(b, n, max - n);
                if (r < 0) {
                    break;
                }
                n += r;
            }
            return new String(b, 0, n, "ISO-8859-1");
        } catch (Throwable t) {
            return null;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                }
            }
        }
    }

    /* ---- packets (static and pure, for the tests) ---- */

    /** Fill level of the arrow: 16 at full metres (and beyond), 0 at the turn. */
    static int level(int toTurn, int full) {
        if (full <= 0 || toTurn >= full) {
            return 16;
        }
        if (toTurn <= 0) {
            return 0;
        }
        return (toTurn * 16 + full / 2) / full;
    }

    /** A BAP direction (256 steps, counter-clockwise) as the renderer's degrees (clockwise, -180 < d <= 180). */
    static int degrees(int bap) {
        int d = -((bap & 0xFF) * 360 / 256);
        while (d <= -180) {
            d += 360;
        }
        return d;
    }

    static int halfDegrees(int bap) {
        int h = -((bap & 0xFF) * 720 + 128) / 256;
        while (h <= -360) {
            h += 720;
        }
        return h;
    }

    /** The renderer's icon for a BAP main element, -1 = not drawn (Audi's box stays). */
    static int icon(int mainElement) {
        switch (mainElement) {
            case 3: case 4: case 5:                 /* arrived, near the destination, arrived off map */
                return ICON_ARRIVED;
            case 11: case 13: case 14: case 19: case 20: case 28: case 34: case 35:
                /* follow street, turn, turn on main road, forks, prepare turn, Michigan, double turn */
                return ICON_TURN;
            case 12:                                /* change lane */
                return ICON_LANE_CHANGE;
            case 15: case 16: case 17: case 18:     /* exits and service roads */
                return ICON_EXIT;
            case 21: case 22: case 23: case 24: case 29:    /* roundabouts, squares, prepare roundabout */
                return ICON_ROUNDABOUT;
            case 26: case 27:                       /* leave the roundabout */
                return ICON_ROUNDABOUT_EXIT;
            case 25: case 31:                       /* U-turn, prepare U-turn */
                return ICON_UTURN;
            default:
                return -1;
        }
    }

    /** CMD_MANEUVER for the BAP descriptor, or null when the renderer does not draw it. */
    static byte[] maneuver(int mainElement, int dir, byte[] sideStreets, int lv) {
        int ic = icon(mainElement);
        if (ic < 0) {
            return null;
        }
        byte[] p = new byte[48];
        p[0] = (byte) CMD_MANEUVER;
        p[1] = (byte) (FLAG_PROGRESS | FLAG_PROGRESS_EXT | FLAG_BAP_GEOMETRY);
        int side = 0;                               /* -1 left, 0 none, 1 right */
        int d = degrees(dir);
        if (d < 0) {
            side = -1;
        } else if (d > 0 && d < 180) {
            side = 1;
        }
        int driving = mainElement == 22 || mainElement == 24 || mainElement == 27 ? 1 : 0;
        if (mainElement == 15 || mainElement == 17) {
            side = 1;
        } else if (mainElement == 16 || mainElement == 18) {
            side = -1;
        }
        p[2] = (byte) ic;
        p[3] = (byte) side;
        int angle = ic == ICON_TURN || ic == ICON_ROUNDABOUT ? halfDegrees(dir) : 0;
        p[4] = (byte) (angle >> 8);
        p[5] = (byte) angle;
        p[6] = (byte) driving;
        int n = 0;
        if ((ic == ICON_TURN || ic == ICON_ROUNDABOUT) && sideStreets != null) {
            n = Math.min(sideStreets.length, MAX_SIDES);
            for (int i = 0; i < n; ++i) {
                int a = halfDegrees(sideStreets[i]);
                p[8 + 2 * i] = (byte) (a >> 8);
                p[9 + 2 * i] = (byte) a;
            }
        }
        p[7] = (byte) n;
        p[2 + 42] = 1;                              /* progress state: fill */
        p[2 + 44] = (byte) lv;
        p[2 + 45] = 1;
        return p;
    }

    static byte[] progress(int lv) {
        byte[] p = new byte[48];
        p[0] = (byte) CMD_PROGRESS;
        p[1] = (byte) FLAG_PROGRESS_EXT;
        p[2] = (byte) lv;
        p[3] = 1;
        p[4] = 1;
        return p;
    }

    static byte[] text(String s) {
        byte[] p = new byte[48];
        p[0] = (byte) CMD_TEXT;
        p[2] = (byte) TEXT_ALIGN;
        p[3] = (byte) TEXT_CAP;
        p[4] = (byte) (TEXT_X >> 8);
        p[5] = (byte) TEXT_X;
        p[6] = (byte) (TEXT_Y >> 8);
        p[7] = (byte) TEXT_Y;
        for (int i = 0; i < s.length() && i < 40; ++i) {
            char c = s.charAt(i);
            p[8 + i] = (byte) (c >= 32 && c < 127 ? c : '?');
        }
        return p;
    }

    /* the cockpit menu's Head-up Display row: gone since komo34, so always on (ModSettings.on) */
    private static boolean hudOn() {
        try {
            return ModSettings.on(ModSettings.HUD, true);
        } catch (Throwable t) {
            return true;
        }
    }

    static byte[] simple(int cmd) {
        byte[] p = new byte[48];
        p[0] = (byte) cmd;
        return p;
    }

    /* ---- small things ---- */

    private static String hex(byte[] b) {
        if (b == null) {
            return "";
        }
        StringBuffer s = new StringBuffer();
        for (int i = 0; i < b.length; ++i) {
            if (i > 0) {
                s.append(' ');
            }
            s.append(b[i] & 0xFF);
        }
        return s.toString();
    }

    private static int readThreshold() {
        FileInputStream in = null;
        try {
            in = new FileInputStream(MARKER);
            byte[] b = new byte[16];
            int n = in.read(b);
            int v = 0;
            boolean any = false;
            for (int i = 0; i < n; ++i) {
                if (b[i] >= '0' && b[i] <= '9') {
                    v = v * 10 + (b[i] - '0');
                    any = true;
                } else {
                    break;
                }
            }
            return any && v >= 20 && v <= 5000 ? v : DEFAULT_METERS;
        } catch (Throwable t) {
            return DEFAULT_METERS;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                }
            }
        }
    }

    private static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException e) {
        }
    }
}
