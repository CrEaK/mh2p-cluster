/*
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK)
 *
 * Licensed under CC BY-NC-SA 4.0
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 * NOT FOR COMMERCIAL USE
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.Enumeration;
import java.util.Hashtable;

/**
 * What the driver switched in the cockpit menu's "Smartphone Cockpit" submenu
 * (de.audi.tghu.combinavi.hmi.CarPlayMapMenu), for the settings that have no
 * file of their own: one file, STORE, with "key=0" or "key=1" lines, and
 * "turn_animation_dist=" with one of four distances in metres.
 *
 * The rule. The installer decides what is installed (settings.txt and its
 * defaults; the switch files next to the daemon). A key in STORE can only
 * switch something that is installed off and on again while the car runs:
 * every reader asks on(key, installed) and gets "installed" back until the
 * row was used. The hooks and jars stay in place either way; taking them out
 * is the installer's work. The one exception is park_auto_camera, a matter of
 * the parking jar alone, which the row can also switch on.
 *
 * Off: with the file OFF_SWITCH (by hand) or OFF_MARKER (the installer,
 * cockpit_menu=0 in settings.txt) there is no submenu and nothing in STORE
 * counts; everything is as installed. Both are looked at once per start of
 * the MMI, like STORE.
 *
 * "Smartphone Map" and "Turn Box on Map" keep the files they had before
 * (CarPlayMapSetting, TurnBoxSetting).
 *
 * /mnt/app is read-only for the HMI, so the file lives under /mnt/ota like
 * those two. uninstall.sh removes it.
 *
 * Java 1.4 source level. Never throws. No class of the HMI is used here.
 */
public final class ModSettings {

    public static final String TURN_BOX = "turn_box";
    public static final String HUD = "hud_navigation";
    public static final String FLAG = "destination_flag";
    public static final String ANIMATION = "turn_animation";
    /** From how many metres the turn animation is shown at the latest: one of DISTANCES, no key = as installed (turn_animation in settings.txt). */
    public static final String ANIM_DISTANCE = "turn_animation_dist";
    private static final int[] DISTANCES = { 300, 500, 800, 1000 };
    public static final String AUTO_CAMERA = "park_auto_camera";
    /** With the box over the phone's map: the phone's own turn card there as well (TurnBoxSetting.MODE_BOTH). No row of its own, nothing to install: off until the choice was made. */
    public static final String BOX_AND_CARD = "turn_box_and_card";

    static final String STORE = "/mnt/ota/modkit/cockpit_menu.txt";
    static final String OFF_SWITCH = "/mnt/ota/modkit/menu_off";
    static final String OFF_MARKER = "/mnt/app/eso/bin/apps/cluster/cockpit_menu_off";

    private static final String CLUSTER_DIR = "/mnt/app/eso/bin/apps/cluster/";
    private static final String PARK_JAR = "/mnt/app/eso/hmi/lsd/jars/ClusterIntegration_ParkSensors.jar";

    private static final Object LOCK = new Object();
    private static boolean loaded;
    private static boolean off;
    private static final Hashtable VALUES = new Hashtable();    /* key -> "0" or "1", as read and as set */

    private ModSettings() {
    }

    /** true: no submenu, and nothing the submenu stored counts. */
    public static boolean menuOff() {
        synchronized (LOCK) {
            load();
            return off;
        }
    }

    /** true when the row of this key was used (and the menu is not off). */
    public static boolean has(String key) {
        if (HUD.equals(key)) {
            return false;
        }
        synchronized (LOCK) {
            load();
            return !off && VALUES.get(key) != null;
        }
    }

    /**
     * What the row of this key says; installed until the row was used, and with the menu off. The head-up display
     * has no row since komo34 (CarPlayMapMenu): a "hud_navigation=0" an older build stored no longer counts.
     */
    public static boolean on(String key, boolean installed) {
        if (HUD.equals(key)) {
            return installed;
        }
        synchronized (LOCK) {
            load();
            if (off) {
                return installed;
            }
            Object v = VALUES.get(key);
            if (v == null) {
                return installed;
            }
            return !"0".equals(v);
        }
    }

    /**
     * What the installer left for this key: the switch files next to the daemon, as the readers look at them.
     * For park_auto_camera it is the installer's choice (off by default), not whether the row is there.
     */
    public static boolean installed(String key) {
        try {
            if (TURN_BOX.equals(key)) {
                return new File(CLUSTER_DIR + "komo_show").exists();
            }
            if (HUD.equals(key)) {
                return new File(CLUSTER_DIR + "komo_hook").exists() && level(CLUSTER_DIR + "hud_feed") > 0;
            }
            if (FLAG.equals(key)) {
                return new File(CLUSTER_DIR + "komo_hook").exists() && new File(CLUSTER_DIR + "komo_dest").exists();
            }
            if (ANIMATION.equals(key)) {
                return new File(CLUSTER_DIR + "turn_anim").exists();
            }
            if (AUTO_CAMERA.equals(key)) {
                return new File(CLUSTER_DIR + "park_auto_camera").exists();
            }
        } catch (Throwable t) {
        }
        return false;
    }

    /** Whether the submenu has a row for this key on this car: only for what is installed. */
    public static boolean rowShown(String key) {
        if (HUD.equals(key)) {
            return false;   /* no row since komo34 */
        }
        try {
            if (AUTO_CAMERA.equals(key)) {
                return new File(PARK_JAR).exists();
            }
        } catch (Throwable t) {
            return false;
        }
        return installed(key);
    }

    /** The row's state: what it stored, else what is installed. */
    public static boolean value(String key) {
        return on(key, installed(key));
    }

    /* the head-up display's switch file: no file = 0, "0" = 0, "2" = 2, anything else (also empty) = 1 */
    private static int level(String path) {
        FileInputStream in = null;
        try {
            File f = new File(path);
            if (!f.exists()) {
                return 0;
            }
            in = new FileInputStream(f);
            int c = in.read();
            return c == '2' ? 2 : (c == '0' ? 0 : 1);
        } catch (Throwable t) {
            return 0;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                    // ignore
                }
            }
        }
    }

    /** Called by the menu row. Returns a note for the log line. */
    public static String set(String key, boolean on) {
        synchronized (LOCK) {
            load();
            VALUES.put(key, on ? "1" : "0");
            return store();
        }
    }

    /** The distances the menu offers for ANIM_DISTANCE, in the order of its rows. */
    public static int[] distances() {
        return (int[]) DISTANCES.clone();
    }

    /** The distance chosen in the menu; installed until one was chosen, and with the menu off. */
    public static int distance(int installed) {
        synchronized (LOCK) {
            load();
            Object v = off ? null : VALUES.get(ANIM_DISTANCE);
            return v == null ? installed : Integer.parseInt((String) v);
        }
    }

    /** Called by the menu's rows. Returns a note for the log line. */
    public static String setDistance(int metres) {
        synchronized (LOCK) {
            load();
            if (!isDistance(String.valueOf(metres))) {
                return " (not one of the menu's distances, nothing changed)";
            }
            VALUES.put(ANIM_DISTANCE, String.valueOf(metres));
            return store();
        }
    }

    private static boolean isDistance(String value) {
        for (int i = 0; i < DISTANCES.length; ++i) {
            if (String.valueOf(DISTANCES[i]).equals(value)) {
                return true;
            }
        }
        return false;
    }

    /* LOCK held */
    private static void load() {
        if (loaded) {
            return;
        }
        loaded = true;
        try {
            off = new File(OFF_SWITCH).exists() || new File(OFF_MARKER).exists();
        } catch (Throwable t) {
            off = true;
        }
        FileInputStream in = null;
        try {
            File f = new File(STORE);
            if (!f.exists()) {
                return;
            }
            in = new FileInputStream(f);
            byte[] b = new byte[2048];
            int n = 0;
            while (n < b.length) {
                int r = in.read(b, n, b.length - n);
                if (r < 0) {
                    break;
                }
                n += r;
            }
            String text = new String(b, 0, n);
            int at = 0;
            while (at < text.length()) {
                int end = text.indexOf('\n', at);
                if (end < 0) {
                    end = text.length();
                }
                String line = text.substring(at, end).trim();
                int eq = line.indexOf('=');
                if (eq > 0 && !line.startsWith("#")) {
                    String key = line.substring(0, eq).trim();
                    String value = line.substring(eq + 1).trim();
                    boolean known = ANIM_DISTANCE.equals(key) ? isDistance(value) : "0".equals(value) || "1".equals(value);
                    if (key.length() > 0 && known) {
                        VALUES.put(key, value);
                    }
                }
                at = end + 1;
            }
        } catch (Throwable t) {
            /* an unreadable file counts as no file: everything as installed */
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable t) {
                    // ignore
                }
            }
        }
    }

    /* LOCK held */
    private static String store() {
        FileOutputStream out = null;
        try {
            StringBuffer sb = new StringBuffer();
            for (Enumeration e = VALUES.keys(); e.hasMoreElements();) {
                Object key = e.nextElement();
                sb.append(key).append('=').append(VALUES.get(key)).append('\n');
            }
            out = new FileOutputStream(STORE);
            out.write(sb.toString().getBytes());
            return " (stored in " + STORE + ")";
        } catch (Throwable t) {
            return " (not stored, as installed again after a restart: " + t + ")";
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (Throwable t) {
                    // ignore
                }
            }
        }
    }
}
