/*
 * TurnAnimation - the phone's next turn as an animation in the cockpit's box.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Off unless the installer wrote /mnt/app/eso/bin/apps/cluster/turn_anim. Its
 * first line is the distance in metres from which on the animation is shown
 * (empty or not a number: 300).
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
 *     distance goes down (fill level 16 at the threshold to 0 at the turn) and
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
    static final int PORT = 19800;
    static final int DEFAULT_METERS = 300;
    static final int HIDE_MARGIN = 20;
    static final int JUMP_METERS = 30;      /* a distance this much above the last one: another manoeuvre */
    static final int GAP_MIN_METERS = 60;   /* the pause only with at least this far to go */
    static final long GAP_MS = 1200L;       /* Audi's picture between two turns that follow at once */

    /* protocol.h / mh2p/text.h of the renderer */
    static final int CMD_MANEUVER = 0x01;
    static final int CMD_PROGRESS = 0x06;
    static final int CMD_CLEAR = 0x07;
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
    private static int element = -1;
    private static int direction;
    private static byte[] sides;
    private static int meters = -1;
    private static String distance = "";
    private static boolean carplay;
    private static boolean dirty;
    private static boolean connectedNew;

    private static OutputStream out;        /* the renderer's connection, guarded by STATE */
    private static Socket socket;

    /* what the renderer has, writer thread only */
    private static boolean sentShown;
    private static String sentKey = "";
    private static int sentLevel = -1;
    private static int sentMeters = -1;
    private static long gapUntil;
    private static String sentText = "";
    private static String lastLog = "";
    private static String sentLaneKey = "";
    private static int laneToken;
    private static int laneEvent;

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
            threshold = readThreshold();
        }
        try {
            Thread a = new Thread(new TurnAnimation(true), "TurnAnimation-accept");
            a.setDaemon(true);
            a.start();
            Thread w = new Thread(new TurnAnimation(false), "TurnAnimation-write");
            w.setDaemon(true);
            w.start();
            HudTurnFeed.log("turn animation: on, from " + threshold + " m, waiting for the renderer on 127.0.0.1:"
                    + PORT);
        } catch (Throwable t) {
            HudTurnFeed.log("turn animation: could not start: " + t);
        }
    }

    /** The phone's guidance as HudTurnFeed has it now (its lock held: store and wake only). */
    static void update(boolean guides, int mainElement, int dir, byte[] sideStreets, int toTurn, String text,
            boolean fromCarPlay) {
        synchronized (STATE) {
            if (!started) {
                return;
            }
            guiding = guides;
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
            boolean guides, fresh, cp;
            int el, dir, m, limit;
            byte[] sd;
            String text;
            OutputStream o;
            synchronized (STATE) {
                while (!dirty) {
                    try {
                        STATE.wait();
                    } catch (InterruptedException e) {
                    }
                }
                dirty = false;
                guides = guiding;
                el = element;
                dir = direction;
                sd = sides;
                m = meters;
                text = distance;
                cp = carplay;
                limit = threshold;
                fresh = connectedNew;
                connectedNew = false;
                o = out;
            }
            if (o == null) {
                continue;
            }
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
                    if (!dirty) {
                        try {
                            STATE.wait(1500L);
                        } catch (InterruptedException e) {
                        }
                    }
                    newer = dirty;
                }
                if (newer) {
                    continue;
                }
            }
            try {
                send(o, fresh, guides, el, dir, sd, m, text, limit, cp);
            } catch (Throwable t) {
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
            String text, int limit, boolean cp) throws Exception {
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
        int hideAt = sentShown ? limit + HIDE_MARGIN : limit;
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
            return;
        }
        boolean another = sentShown && sentMeters >= 0 && m > sentMeters + JUMP_METERS;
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
            synchronized (STATE) {
                dirty = true;
                STATE.notifyAll();
            }
            return;
        }
        int lv = level(m, limit);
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

    /** Fill level of the arrow: 16 at the threshold (and beyond), 0 at the turn. */
    static int level(int toTurn, int limit) {
        if (limit <= 0 || toTurn >= limit) {
            return 16;
        }
        if (toTurn <= 0) {
            return 0;
        }
        return (toTurn * 16 + limit / 2) / limit;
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
