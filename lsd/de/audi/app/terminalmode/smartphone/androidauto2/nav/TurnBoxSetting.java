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
 * Only with the box. On a car without the box (no komo_show: another
 * software, or turn_box=0) and with the box switched off in the cockpit menu
 * (ModSettings) isOnMap() is false whatever the file and komo_tab say: there
 * is nothing of Audi's to put over the map, so the phone keeps its turn card
 * and arrival line. Beta 6 looked at komo_tab alone, which the installer
 * leaves out without the box, and asked CarPlay for the map without them on
 * such a car (issue 23).
 *
 * The cockpit menu's "Smartphone Cockpit" submenu shows this setting and the box
 * itself as one choice of four (mode(), setMode()): off, the box in the tabs
 * without the phone's map, the box everywhere, and the box everywhere with
 * the phone's turn card as well (menue8, ModSettings.BOX_AND_CARD: CarPlay is
 * then asked for its turn card at the top, where it stands in the middle of
 * the map; tried by hand on the A6 on 2026-12-08). The row in the navigation
 * menu stays a checkbox; checking it switches the box on as well.
 *
 * The phone's part. The altScreen hook sends CarPlay the Maps cluster URL
 * when the cockpit video starts (cluster_url() in src/altscreen/altscreen.c,
 * from altscreen.conf), and it sends a URL written to SHOWUI on the running
 * stream, once per change of that file and once after every start of a
 * stream. So this class writes the URL that fits the setting there: when the
 * row is switched, and when a cockpit video starts while the setting is on
 * (or the file is left from before). The hook is not changed. Apple Maps
 * follows the URL (A6, 2026-11-28); other map apps may not.
 *
 * Android Auto (komo28): there is no URL, but aa_nav.so in gal (aanav5) tells
 * the phone that the car shows the turn (hidden_ui_elements 5 in the insets
 * message, honoured when the car asked as 4.3) while AA_CARD is there. This
 * class keeps that file in step with the choice: there for "Audi Only", gone
 * for the other three ("Phone and Audi" keeps Google's card, as CarPlay's).
 * syncAaCard() runs after every change in the menu and every few seconds from
 * HudTurnFeed's watcher, so a restart, a choice stored before, or the box
 * switched off elsewhere come out right as well. aa_nav.so looks at the file
 * twice a second; on the A6 with a Pixel 7 the card went and came back
 * without a new connection (aanav4 by hand, 2026-12-08). AA_MAP_FREE is kept
 * the same way, there while no box is over the phone's map ("Phone Only" or no
 * box): aa_nav.so (aanav6) then gives the large Performance view CarPlay's wide
 * area sport_wide.
 *
 * Java 1.4 source level. Never throws.
 */
public final class TurnBoxSetting {

    static final String STORE = "/mnt/ota/modkit/turn_box_on_map.txt";
    static final String SHOWUI = "/tmp/altscreen_showui";
    private static final String CLUSTER_DIR = "/mnt/app/eso/bin/apps/cluster/";
    private static final String CONF_TMP = "/tmp/altscreen.conf";
    /** aa_nav.so hides Google's turn card on the cockpit map while this file is there. */
    static final String AA_CARD = "/tmp/aa_turncard_hidden";
    /** aa_nav.so gives Android Auto the wide area in the Performance layout while this file is there (aanav6). */
    static final String AA_MAP_FREE = "/tmp/aa_map_free";
    private static final long AA_CARD_EVERY_MS = 2000L;
    private static long aaCardAt;

    private static final Object LOCK = new Object();
    private static boolean loaded;
    private static boolean stored;      /* the row was used: STORE decides */
    private static boolean value;

    private TurnBoxSetting() {
    }

    /** The submenu's choice: no box. */
    public static final int MODE_OFF = 0;
    /** The submenu's choice: the box in the cockpit tabs that do not show the phone's map. */
    public static final int MODE_TABS = 1;
    /** The submenu's choice: the box in every tab, also over the phone's map. */
    public static final int MODE_ALL = 2;
    /** The submenu's choice: the box in every tab, and the phone's own turn card on its map as well. */
    public static final int MODE_BOTH = 3;

    /** true: Audi's box stays over the phone's map and CarPlay leaves its own turn card out. Never without the box. */
    public static boolean isOnMap() {
        return boxOn() && wantsOnMap();
    }

    /* The box is installed (komo_show) and not switched off in the cockpit menu. */
    private static boolean boxOn() {
        try {
            return new File(CLUSTER_DIR + "komo_show").exists() && ModSettings.on(ModSettings.TURN_BOX, true);
        } catch (Throwable t) {
            return false;
        }
    }

    /* What the row stored, else the installer's choice; says nothing about whether there is a box. */
    private static boolean wantsOnMap() {
        synchronized (LOCK) {
            load();
            if (stored) {
                return value;
            }
        }
        return !new File(CLUSTER_DIR + "komo_tab").exists();
    }

    /** true: the box is over the phone's map and the phone is asked for its own turn card there as well. */
    public static boolean cardToo() {
        try {
            return isOnMap() && ModSettings.on(ModSettings.BOX_AND_CARD, false);
        } catch (Throwable t) {
            return false;
        }
    }

    /** The submenu's choice as it stands: MODE_OFF, MODE_TABS, MODE_ALL or MODE_BOTH. */
    public static int mode() {
        if (!boxOn()) {
            return MODE_OFF;
        }
        if (!wantsOnMap()) {
            return MODE_TABS;
        }
        return ModSettings.on(ModSettings.BOX_AND_CARD, false) ? MODE_BOTH : MODE_ALL;
    }

    /** Called by the submenu's radio rows. Stores what changed, tells the box and asks the phone. */
    public static void setMode(int mode) {
        boolean box = mode != MODE_OFF;
        boolean onMap = mode == MODE_ALL || mode == MODE_BOTH;
        boolean card = mode == MODE_BOTH;
        String note = "";
        synchronized (LOCK) {
            load();
            if (ModSettings.on(ModSettings.TURN_BOX, true) != box) {
                note = ModSettings.set(ModSettings.TURN_BOX, box);
            }
            if (box && (!stored || value != onMap)) {
                stored = true;
                value = onMap;
                note = both(note, store(onMap));
            }
            if (ModSettings.on(ModSettings.BOX_AND_CARD, false) != card) {
                note = both(note, ModSettings.set(ModSettings.BOX_AND_CARD, card));
            }
        }
        String what = "Turn Box: menu set " + (!box ? "off (no box, the phone draws its turn card)"
                : card ? "both (Audi's box over the phone's map, the phone's turn card there as well)"
                : onMap ? "everywhere (Audi's box also over the phone's map)"
                : "not on the phone's map (the phone draws its turn card there)") + note;
        CarPlayMapSetting.log(what);
        try {
            HudTurnFeed.settingChanged(what);
        } catch (Throwable t) {
            CarPlayMapSetting.log("Turn Box: the box was not told: " + t);
        }
        apply("menu");
        syncAaCard("menu");
    }

    /** The row is shown where the Smartphone Map row is, on a car with the turn box. */
    public static boolean isMenuVisible() {
        try {
            return CarPlayMapSetting.isMenuVisible() && new File(CLUSTER_DIR + "komo_show").exists();
        } catch (Throwable t) {
            return false;
        }
    }

    /** Called by the menu row. Checking it means the box: one switched off in the submenu is switched on again. */
    public static void setOnMap(boolean on) {
        String note = "";
        synchronized (LOCK) {
            load();
            boolean change = !stored || value != on;
            boolean boxBack = on && new File(CLUSTER_DIR + "komo_show").exists() && !ModSettings.on(ModSettings.TURN_BOX, true);
            if (!change && !boxBack) {
                return;
            }
            if (change) {
                stored = true;
                value = on;
                note = store(on);
            }
            if (boxBack) {
                note = note + ", the box switched on again" + ModSettings.set(ModSettings.TURN_BOX, true);
            }
        }
        CarPlayMapSetting.log("Turn Box on Map: menu set " + (on ? "on (Audi's box over the phone's map)"
                : "off (the phone draws its turn card)") + note);
        try {
            HudTurnFeed.boxOnMapChanged();
        } catch (Throwable t) {
            CarPlayMapSetting.log("Turn Box on Map: the box was not told: " + t);
        }
        apply("menu");
        syncAaCard("menu");
    }

    /** HudTurnFeed's watcher: syncAaCard at most every AA_CARD_EVERY_MS. */
    static void syncAaCardNow(long now) {
        if (now - aaCardAt < AA_CARD_EVERY_MS && now >= aaCardAt) {
            return;
        }
        aaCardAt = now;
        syncAaCard("check");
    }

    /**
     * AA_CARD there for "Audi Only", gone otherwise; AA_MAP_FREE there while no box is over the phone's map
     * ("Phone Only" or no box), for aa_nav.so's wide area in the Performance layout. A line in the log when one
     * changes. Never throws.
     */
    static void syncAaCard(String why) {
        int mode = mode();
        syncFile(AA_CARD, mode == MODE_ALL, "Android Auto's turn card on the cockpit map hidden",
                "Android Auto's turn card on the cockpit map shown", why);
        syncFile(AA_MAP_FREE, mode == MODE_OFF || mode == MODE_TABS,
                "no box over Android Auto's map, the wide area in the Performance layout",
                "the box over Android Auto's map, the usual area in the Performance layout", why);
    }

    private static void syncFile(String path, boolean want, String on, String off, String why) {
        try {
            File f = new File(path);
            if (f.exists() == want) {
                return;
            }
            boolean done;
            if (want) {
                FileOutputStream out = new FileOutputStream(path);
                out.close();
                done = true;
            } else {
                done = f.delete();
            }
            CarPlayMapSetting.log("Turn Box: " + (want ? on : off) + " (" + why + (done ? ", " : ", could not change ")
                    + path + ")");
        } catch (Throwable t) {
            CarPlayMapSetting.log("Turn Box: " + path + " not changed (" + why + "): " + t);
        }
    }

    /**
     * The turn box was chosen in a cockpit menu (the row or the submenu): from then on the choice decides
     * whether the phone draws its turn card and arrival line, not map_turn_card and map_arrival_line in
     * settings.txt (altscreen.conf turncard and eta). With turncard=0 and "Phone Only" tester-02's S6 showed
     * no turn on the phone's map at all (dev4, 2026-12-12).
     */
    static boolean menuUsed() {
        synchronized (LOCK) {
            load();
            if (stored) {
                return true;
            }
        }
        try {
            return ModSettings.has(ModSettings.TURN_BOX) || ModSettings.has(ModSettings.BOX_AND_CARD);
        } catch (Throwable t) {
            return false;
        }
    }

    /** CarPlayMapSwitch: a CarPlay cockpit video started. */
    static void videoStarted() {
        try {
            /* the hook's own URL follows altscreen.conf: after a menu choice ours replaces it */
            if (isOnMap() || new File(SHOWUI).exists() || menuUsed()) {
                apply("cockpit video started");
            }
        } catch (Throwable t) {
        }
    }

    /**
     * The Maps cluster URL for the setting, as the hook builds its own; null with a URL of the user's in the file.
     * Without the turn card the layout is topAligned: "no" is CarPlay's automatic layout, which keeps a column
     * free for the card at the driver's edge, and Google Maps then put the car off centre (see altscreen.c).
     * cardToo (with onMap): the phone's turn card next to Audi's box, at the top, and the arrival line unless
     * altscreen.conf takes it out; the card itself is what the choice asks for, so turncard=0 does not count.
     * menu (menuUsed()): the choice was made in the cockpit menu, so turncard=0 and eta=0 count no longer.
     */
    static String url(boolean onMap, boolean cardToo, boolean menu, String conf) {
        boolean speed = flag(conf, "speedlimit", true);
        boolean with = onMap && cardToo;
        boolean eta = (menu || flag(conf, "eta", true)) && (!onMap || with);
        boolean card = with || ((menu || flag(conf, "turncard", true)) && !onMap);
        if (conf != null && line(conf, "url") != null && line(conf, "url").length() > 0) {
            return null;
        }
        return "maps:/car/instrumentcluster" + (card ? "" : "/map") + "?showETA=" + (eta ? "yes" : "no")
                + "&maneuverLayout=" + (card && !with ? "rightAligned" : "topAligned") + "&showSpeedLimit=" + (speed ? "yes" : "no");
    }

    private static void apply(String why) {
        try {
            if (!CarPlayMapSetting.isConnected()) {
                return;         /* no CarPlay cockpit video: nothing to ask the phone for */
            }
            String conf = read(new File(CONF_TMP).exists() ? CONF_TMP : CLUSTER_DIR + "altscreen.conf");
            boolean on = isOnMap();
            String url = url(on, cardToo(), menuUsed(), conf);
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

    /* two "stored in" notes as one, so the log line names both files once */
    private static String both(String first, String second) {
        String head = " (stored in ";
        if (first.equals(second)) {
            return first;
        }
        if (first.startsWith(head) && second.startsWith(head) && first.endsWith(")")) {
            return first.substring(0, first.length() - 1) + " and " + second.substring(head.length());
        }
        return first + second;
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
