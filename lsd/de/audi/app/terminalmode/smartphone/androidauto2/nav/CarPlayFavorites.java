/*
 * CarPlayFavorites - CarPlay calls in the cockpit, stage 4b (fav1): the iPhone's favourites in the
 * cockpit's favourites list, dialled through CarPlay.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. The cockpit's favourites screen (KOMBI_PHONE_FAVORITE, list model 301303) shows Audi's
 * favourites, which come from the car's own address book (speed-dial entries, AdbFavoritesAdapter),
 * never from the phone. Under CarPlay it is out of reach: the options menu is routed away, and the
 * menu's "Favoriten" entry is greyed out while FAVORITES_AVAILABLE (301306) is 0 (read in the P2711
 * image, 04.12.2026; the classes are the same in P2873). carplay_phone.so already gets the iPhone's
 * favourites with its recents (stage 4, tel12: 3 favourites), CarPlayRecents reads them.
 *
 * How. CarPlayCallList hands every complete list, and null when CarPlay ends, to set(). This class
 * keeps what the cockpit should show (pick(): phone favourites with a number) and tells the
 * registered listeners, which are the shadowed FavoriteListHandler and FavoritesAvailableChoiceHandler
 * (each moves to Audi's phone thread itself). While a CarPlay list is set they show it instead of
 * Audi's, and the menu entry is available; null: Audi's own again. Nothing is written to the car's
 * address book. No Audi classes in here, so it is tested on a Mac. The log has counts, never names
 * or numbers.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.util.ArrayList;
import java.util.List;

public final class CarPlayFavorites {
    /** Audi's number types as FavoriteListRow shows them (column 3). */
    public static final int TYPE_UNKNOWN = 0;
    public static final int TYPE_BUSINESS = 1;
    public static final int TYPE_FAX = 2;
    public static final int TYPE_LANDLINE = 3;
    public static final int TYPE_MOBILE = 4;
    public static final int TYPE_PRIVATE = 5;
    /** iAP2 service of a favourite: an ordinary phone call (2 and 3 are FaceTime, 0 other apps). */
    static final int SERVICE_PHONE = 1;
    /** Ids of CarPlay favourites: below every id of the car's address book, which counts up from 0. */
    static final long FIRST_ID = -1000L;

    /** One favourite as the cockpit shows it. */
    public static final class Pick {
        public final long id;
        public final String name;
        public final String number;
        public final int numberType;

        Pick(long id, String name, String number, int numberType) {
            this.id = id;
            this.name = name;
            this.number = number;
            this.numberType = numberType;
        }

        boolean same(Pick o) {
            return o != null && id == o.id && numberType == o.numberType && name.equals(o.name) && number.equals(o.number);
        }
    }

    /** What the cockpit shows instead of Audi's favourites; null: Audi's own. */
    private static volatile Pick[] shown;
    private static final List LISTENERS = new ArrayList();

    private CarPlayFavorites() {
    }

    /** The CarPlay favourites to show, or null for Audi's own. */
    public static Pick[] shown() {
        return shown;
    }

    /** From the shadowed handlers: told (on the caller's thread) after every change. */
    public static void addListener(Runnable r) {
        synchronized (LISTENERS) {
            LISTENERS.add(r);
        }
        note("favorites: " + r.getClass().getName() + " listening");
    }

    /** The favourites of a complete list from the iPhone, or null when CarPlay ended. Never throws. */
    static void set(CarPlayRecents.Entry[] favorites) {
        try {
            Pick[] now = favorites == null ? null : pick(favorites);
            if (same(now, shown)) {
                return;
            }
            shown = now;
            note("favorites: " + (now == null ? "carplay ended, audi's favourites again"
                    : now.length + " shown of " + favorites.length + " from the iphone (" + skipped(favorites) + ")"));
            Runnable[] l;
            synchronized (LISTENERS) {
                l = (Runnable[]) LISTENERS.toArray(new Runnable[LISTENERS.size()]);
            }
            for (int i = 0; i < l.length; i++) {
                try {
                    l[i].run();
                } catch (Throwable t) {
                    note("favorites: listener failed: " + t);
                }
            }
        } catch (Throwable t) {
            note("favorites: " + t);
        }
    }

    /**
     * The favourites the cockpit can dial: phone favourites whose number is a phone number. FaceTime
     * favourites and ones of other apps would turn into an ordinary call through CarPlay's "tel:",
     * and mail handles cannot be dialled at all.
     */
    static Pick[] pick(CarPlayRecents.Entry[] favorites) {
        List out = new ArrayList();
        for (int i = 0; i < favorites.length; i++) {
            CarPlayRecents.Entry e = favorites[i];
            String number = dialable(e);
            if (e == null || number == null) {
                continue;
            }
            String name = CarPlayRecents.displayName(e);
            // Audi shows a favourite without a name with its number alone (name equal to the number)
            out.add(new Pick(FIRST_ID - out.size(), name == null ? number : name, number, numberType(e.label)));
        }
        return (Pick[]) out.toArray(new Pick[out.size()]);
    }

    /** The number of a phone favourite, or null if it is none the cockpit can dial. */
    static String dialable(CarPlayRecents.Entry e) {
        if (e == null || e.service != SERVICE_PHONE) {
            return null;
        }
        String n = CarPlayRecents.dialable(e.remote);
        return n.length() > 0 && CarPlayRecents.looksLikeNumber(n) ? n : null;
    }

    /** The number's label as Audi's number type. iOS sends its own text ("mobil", "iPhone", "privat"). */
    static int numberType(String label) {
        if (label == null) {
            return TYPE_UNKNOWN;
        }
        String l = label.toLowerCase();
        if (l.indexOf("fax") >= 0) {
            return TYPE_FAX;
        }
        if (l.indexOf("mobil") >= 0 || l.indexOf("iphone") >= 0 || l.indexOf("handy") >= 0 || l.indexOf("cell") >= 0) {
            return TYPE_MOBILE;
        }
        if (l.indexOf("work") >= 0 || l.indexOf("arbeit") >= 0 || l.indexOf("gesch") >= 0 || l.indexOf("b\u00fcro") >= 0
                || l.indexOf("buero") >= 0 || l.indexOf("office") >= 0) {
            return TYPE_BUSINESS;
        }
        if (l.indexOf("home") >= 0 || l.indexOf("privat") >= 0 || l.indexOf("zuhause") >= 0) {
            return TYPE_PRIVATE;
        }
        if (l.indexOf("main") >= 0 || l.indexOf("haupt") >= 0 || l.indexOf("festnetz") >= 0) {
            return TYPE_LANDLINE;
        }
        return TYPE_UNKNOWN;
    }

    /** "2 facetime/other, 1 without a phone number": why favourites were left out. */
    static String skipped(CarPlayRecents.Entry[] favorites) {
        int service = 0, number = 0;
        for (int i = 0; i < favorites.length; i++) {
            CarPlayRecents.Entry e = favorites[i];
            if (e == null) {
                continue;
            }
            if (e.service != SERVICE_PHONE) {
                service++;
            } else if (dialable(e) == null) {
                number++;
            }
        }
        return service + " facetime/other, " + number + " without a phone number";
    }

    static boolean same(Pick[] a, Pick[] b) {
        if (a == null || b == null) {
            return a == b;
        }
        if (a.length != b.length) {
            return false;
        }
        for (int i = 0; i < a.length; i++) {
            if (!a[i].same(b[i])) {
                return false;
            }
        }
        return true;
    }

    /** For tests. */
    static void reset() {
        shown = null;
        synchronized (LISTENERS) {
            LISTENERS.clear();
        }
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
