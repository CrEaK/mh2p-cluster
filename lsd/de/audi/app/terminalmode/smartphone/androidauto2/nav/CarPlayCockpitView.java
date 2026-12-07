/*
 * CarPlayCockpitView - CarPlay calls in the cockpit: what the guards of the cockpit's phone tab see
 * of the MMI's phone models while CarPlay runs.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. On the C8 the content of the cockpit's phone tab is drawn by the MMI application
 * de.audi.tghu.combitelephone (terminal 1, "Cluster"). Its state machine CombiContextSMM (read
 * completely in the P2711 image, 01.12.2026) shows Audi's note "Ihr iPhone befindet sich im Apple
 * CarPlay Modus ..." (screen KOMBI_PHONE_INIT_CARPLAY) from two states:
 * - 4200041 under the tab (4200040), via transitions 4200037/4200038/4200062 when
 *   ACTIVATED_ASI_DEVICE_TYPE_CHOICE (phone, model 301401) is 1 (CarPlay);
 * - 4200055 in the call-list popup (popup 4200000, top state 4200033), via transitions
 *   4200050/51/57/61/71 when ACTIVE_ASI_DEVICE_TYPE_CHOICE (connectivity, model 2500509) is 1.
 * The same popup shows "Das Telefon ist noch nicht bereit" (4200049) unless POWER_STATE_CHOICE
 * (301014) is 9 (phone attached) and DSI_LOCK_STATE_CHOICE (300954) is 2 (no lock), and the tab only
 * reaches the phone menus with 301014 = 9. Without a Bluetooth phone (CarPlay) neither holds.
 * The MMI's own phone (de.audi.tghu.phone) reads the same models, so the models stay as they are.
 *
 * How. CarPlayCombiContextSMM, Audi's state machine with getModel overridden for guard checks only,
 * asks this class. While CarPlay is the active smartphone (301401 or 2500509 is 1) the guards see a
 * ready hands-free phone: 301401 = 4, 2500509 = 4 (no CarPlay), 301014 = 9, 300954 = 2. Otherwise the
 * real models. No classes of Audi's in here, so it can be tested on a Mac.
 *
 * tel6 (A6, 01.12.2026) covered 301401 and 301014 only: the tab showed the call list, but the call-list
 * popup, which Audi's steering-wheel key handler opens, still showed the note (tel7, tel8).
 *
 * fav1 (stage 4b, favourites): the tab's options menu ("Anrufliste", "Favoriten") is behind two more
 * guards. The menu key's transition 4200068 opens it only if ACTIVE_SMARTPHONE_DEVICE_CHOICE (4065) is
 * not 1 (CarPlay); inside, 4200013/4200016/4200040 show "menu not available" while no phone is in the
 * foreground (301400 0, with 301388 0), and 4200045 leaves that screen when one is. Under CarPlay the
 * guards see 4065 = 0 (no smartphone) and 301400 = 1 (a phone in the foreground). Nothing else in the
 * tab's state machine reads these two (P2711, the same in P2873).
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayCockpitView {
    public static final int ASI_DEVICE_TYPE = 301401;
    public static final int CON_ASI_DEVICE_TYPE = 2500509;
    public static final int POWER_STATE = 301014;
    public static final int DSI_LOCK_STATE = 300954;
    /** fav1: ACTIVE_SMARTPHONE_DEVICE_CHOICE (0 none, 1 CarPlay, 2 Android Auto) and the foreground phone. */
    public static final int ACTIVE_SMARTPHONE = 4065;
    public static final int FOREGROUND_PHONE = 301400;
    public static final int SMARTPHONE_NONE = 0;
    public static final int PHONE_IN_FOREGROUND = 1;
    public static final int ASI_CARPLAY = 1;
    public static final int ASI_NOT_CONNECTED = 4;
    public static final int POWER_ATTACHED = 9;
    public static final int LOCK_NONE = 2;
    /** Use the real model. */
    public static final int REAL = -1;

    /** Off: the cockpit's state machine sees the real models (for the settings switch later). */
    public static volatile boolean enabled = true;

    private static boolean overriding;
    private static final Object LOCK = new Object();

    private CarPlayCockpitView() {
    }

    /** True for the models whose view changes while CarPlay runs. */
    public static boolean concerns(int id) {
        return id == ASI_DEVICE_TYPE || id == CON_ASI_DEVICE_TYPE || id == POWER_STATE || id == DSI_LOCK_STATE
                || id == ACTIVE_SMARTPHONE || id == FOREGROUND_PHONE;
    }

    /**
     * The value the cockpit's guards should see for model id, or REAL. phoneAsi and conAsi are the real
     * values of 301401 and 2500509.
     */
    public static int view(int id, int phoneAsi, int conAsi) {
        if (!concerns(id)) {
            return REAL;
        }
        boolean on = enabled && (phoneAsi == ASI_CARPLAY || conAsi == ASI_CARPLAY);
        changed(on, phoneAsi, conAsi);
        if (!on) {
            return REAL;
        }
        switch (id) {
            case ASI_DEVICE_TYPE:
            case CON_ASI_DEVICE_TYPE:
                return ASI_NOT_CONNECTED;
            case POWER_STATE:
                return POWER_ATTACHED;
            case ACTIVE_SMARTPHONE:
                return SMARTPHONE_NONE;
            case FOREGROUND_PHONE:
                return PHONE_IN_FOREGROUND;
            default:
                return LOCK_NONE;
        }
    }

    /** fav1: the real values of 4065 and 301400 behind the fixed view, logged when they change. */
    private static int realSmartphone = Integer.MIN_VALUE;
    private static int realForeground = Integer.MIN_VALUE;

    /** fav1: logs the real value of a model the guards see fixed (once per change). Never throws. */
    public static void noteReal(int id, int real) {
        boolean log;
        synchronized (LOCK) {
            if (id == ACTIVE_SMARTPHONE) {
                log = real != realSmartphone;
                realSmartphone = real;
            } else if (id == FOREGROUND_PHONE) {
                log = real != realForeground;
                realForeground = real;
            } else {
                log = false;
            }
        }
        if (log) {
            try {
                CarPlayPhoneProbe.note("cockpit phone tab: menu guard reads model " + id + ", real value " + real + ", sees "
                        + (id == ACTIVE_SMARTPHONE ? SMARTPHONE_NONE : PHONE_IN_FOREGROUND));
            } catch (Throwable t) {
            }
        }
    }

    static boolean isOverriding() {
        synchronized (LOCK) {
            return overriding;
        }
    }

    private static void changed(boolean on, int phoneAsi, int conAsi) {
        boolean log;
        synchronized (LOCK) {
            log = on != overriding;
            overriding = on;
        }
        if (log) {
            try {
                CarPlayPhoneProbe.note((on ? "cockpit phone tab: carplay active" : "cockpit phone tab: real models again")
                        + " (asi device type phone " + phoneAsi + ", connectivity " + conAsi + ")"
                        + (on ? ", guards see asi 4, power state 9, lock state 2, no smartphone (4065), a foreground phone (301400)" : ""));
            } catch (Throwable t) {
            }
        }
    }
}
