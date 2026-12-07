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

/**
 * The "Turn Box on Map" setting of the cockpit navigation menu (the row is
 * de.audi.tghu.combinavi.hmi.CarPlayMapMenu's second one): who draws the
 * phone's turn while the cockpit shows the phone's map.
 *
 * - off: the phone itself. CarPlay draws its turn card and its arrival line
 *   on the cockpit map and Audi's box is taken away there (what the switch
 *   cluster/komo_tab does).
 * - on: Audi's box. It stays over the phone's map with the phone's turn and
 *   arrival, and CarPlay is asked to leave its turn card and arrival line
 *   out of the map.
 *
 * Until the row is used for the first time the installer's choice counts
 * (turn_box_on_map in settings.txt: no komo_tab means on). After that the
 * value in STORE ("0" or "1") does, as for the Smartphone Map row; /mnt/app
 * is read-only for the HMI. HudTurnFeed reads the same file for the box.
 *
 * The phone's part. The altScreen hook sends CarPlay the Maps cluster URL
 * when the cockpit video starts (cluster_url() in src/altscreen/altscreen.c,
 * from altscreen.conf), and it sends a URL written to SHOWUI on the running
 * stream, once per change of that file and once after every start of a
 * stream. So this class writes the URL that fits the setting there: when the
 * row is switched, and when a cockpit video starts while the setting is on
 * (or the file is left from before). The hook is not changed. Apple Maps
 * follows the URL (A6, 2026-11-28); other map apps may not. Android Auto has
 * no such request: there only the box changes.
 *
 * Java 1.4 source level. Never throws.
 */
public final class TurnBoxSetting {

    static final String STORE = "/mnt/ota/modkit/turn_box_on_map.txt";
    static final String SHOWUI = "/tmp/altscreen_showui";
    private static final String CLUSTER_DIR = "/mnt/app/eso/bin/apps/cluster/";
    private static final String CONF_TMP = "/tmp/altscreen.conf";

    private static final Object LOCK = new Object();
    private static boolean loaded;
    private static boolean stored;      /* the row was used: STORE decides */
    private static boolean value;

    private TurnBoxSetting() {
    }

    /** true: Audi's box stays over the phone's map and CarPlay leaves its own turn card out. */
    public static boolean isOnMap() {
        synchronized (LOCK) {
            load();
            if (stored) {
                return value;
            }
        }
        return !new File(CLUSTER_DIR + "komo_tab").exists();
    }

    /** The row is shown where the Smartphone Map row is, on a car with the turn box. */
    public static boolean isMenuVisible() {
        try {
            return CarPlayMapSetting.isMenuVisible() && new File(CLUSTER_DIR + "komo_show").exists();
        } catch (Throwable t) {
            return false;
        }
    }

    /** Called by the menu row. */
    public static void setOnMap(boolean on) {
        String note;
        synchronized (LOCK) {
            load();
            if (stored && value == on) {
                return;
            }
            stored = true;
            value = on;
            note = store(on);
        }
        CarPlayMapSetting.log("Turn Box on Map: menu set " + (on ? "on (Audi's box over the phone's map)"
                : "off (the phone draws its turn card)") + note);
        try {
            HudTurnFeed.boxOnMapChanged();
        } catch (Throwable t) {
            CarPlayMapSetting.log("Turn Box on Map: the box was not told: " + t);
        }
        apply("menu");
    }

    /** CarPlayMapSwitch: a CarPlay cockpit video started. */
    static void videoStarted() {
        try {
            if (isOnMap() || new File(SHOWUI).exists()) {
                apply("cockpit video started");
            }
        } catch (Throwable t) {
        }
    }

    /**
     * The Maps cluster URL for the setting, as the hook builds its own; null with a URL of the user's in the file.
     * Without the turn card the layout is topAligned: "no" is CarPlay's automatic layout, which keeps a column
     * free for the card at the driver's edge, and Google Maps then put the car off centre (see altscreen.c).
     */
    static String url(boolean onMap, String conf) {
        boolean speed = flag(conf, "speedlimit", true);
        boolean eta = flag(conf, "eta", true) && !onMap;
        boolean card = flag(conf, "turncard", true) && !onMap;
        if (conf != null && line(conf, "url") != null && line(conf, "url").length() > 0) {
            return null;
        }
        return "maps:/car/instrumentcluster" + (card ? "" : "/map") + "?showETA=" + (eta ? "yes" : "no")
                + "&maneuverLayout=" + (card ? "rightAligned" : "topAligned") + "&showSpeedLimit=" + (speed ? "yes" : "no");
    }

    private static void apply(String why) {
        try {
            if (!CarPlayMapSetting.isConnected()) {
                return;         /* no CarPlay cockpit video: nothing to ask the phone for */
            }
            String conf = read(new File(CONF_TMP).exists() ? CONF_TMP : CLUSTER_DIR + "altscreen.conf");
            boolean on = isOnMap();
            String url = url(on, conf);
            if (url == null) {
                CarPlayMapSetting.log("Turn Box on Map: altscreen.conf has a url of its own, the phone's map is left as it is");
                return;
            }
            FileOutputStream out = new FileOutputStream(SHOWUI);
            try {
                out.write((url + "\n").getBytes());
            } finally {
                out.close();
            }
            CarPlayMapSetting.log("Turn Box on Map: " + why + ", the phone is asked for " + url);
        } catch (Throwable t) {
            CarPlayMapSetting.log("Turn Box on Map: the phone was not asked (" + why + "): " + t);
        }
    }

    /* "key=value" lines; the hook reads the same file */
    private static String line(String conf, String key) {
        int at = 0;
        while (conf != null && at < conf.length()) {
            int end = conf.indexOf('\n', at);
            if (end < 0) {
                end = conf.length();
            }
            String l = conf.substring(at, end).trim();
            if (l.startsWith(key + "=")) {
                return l.substring(key.length() + 1).trim();
            }
            at = end + 1;
        }
        return null;
    }

    private static boolean flag(String conf, String key, boolean dflt) {
        String v = line(conf, key);
        if (v == null || v.length() == 0) {
            return dflt;
        }
        try {
            return Integer.parseInt(v) != 0;
        } catch (Throwable t) {
            return false;       /* atoi() of the hook gives 0 */
        }
    }

    private static String read(String path) {
        FileInputStream in = null;
        try {
            File f = new File(path);
            if (!f.exists()) {
                return null;
            }
            in = new FileInputStream(f);
            byte[] b = new byte[4096];
            int n = in.read(b);
            return n > 0 ? new String(b, 0, n) : "";
        } catch (Throwable t) {
            return null;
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

    private static void load() {
        if (loaded) {
            return;
        }
        loaded = true;
        String s = read(STORE);
        if (s != null && s.length() > 0) {
            stored = true;
            value = s.charAt(0) == '1';
        }
    }

    /* returns a note for the log line */
    private static String store(boolean on) {
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(STORE);
            out.write(on ? '1' : '0');
            out.write('\n');
            return " (stored in " + STORE + ")";
        } catch (Throwable t) {
            return " (not stored, the installer's choice again after a restart: " + t + ")";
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
