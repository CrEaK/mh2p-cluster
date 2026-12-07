/*
 * CarPlayPhoneGate - stage 1 of CarPlay calls in the cockpit: take away Audi's note on the cockpit's
 * phone tab ("Ihr iPhone befindet sich im Apple CarPlay Modus. Telefonieren ist nur über Apple CarPlay
 * möglich.").
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. The note is not decided by the HMI's screens: the cockpit draws it itself from the BAP values
 * the HMI's phone app sends. Audi's BapPropertyMobileConnectionType is built once per PhoneId and
 * reports APPLE_LINK (5) for every phone while CarPlay is active. PHONE_1 goes to the cockpit module
 * 0x28 (AppConnectorPhone), PHONE_2 and PHONE_3 to 0x29 (AppConnectorPhone2, connection types 2 and 3
 * in function 14, phone states in functions 28 and 36).
 *
 * Seen on the A6 (P2711), 30.11.2026, with CarPlayPhoneProbe:
 * - without CarPlay the iPhone is PHONE_2 over Bluetooth: 0x29 has 3 (hands-free) and phone state 15
 *   for it, 0x28 has 0 (none) and 18 (mobile not attached); the tab shows the phone with signal bars;
 * - CarPlay: Audi sends 5 to all three; the tab shows the note and a crossed-out phone;
 * - tel1, only 0x28 changed to 3 and 15: note stays, and the steering-wheel key no longer hangs up a
 *   CarPlay call (the cockpit then routes it to a hands-free phone on 0x28 that has no call);
 * - tel2, only 0x29 changed to 3 and 15: note stays, the tab icon is the phone with (empty) signal
 *   bars again, the steering-wheel key works.
 * So the note comes as long as any phone reports 5.
 *
 * How (tel3). The shadowed facades Phone1, Phone2 and Phone3 hand every connection type and phone
 * state Audi sends to their own instance of this class and send what comes back. While Audi sends
 * APPLE_LINK for that phone, the cockpit keeps the values the phone had before CarPlay came up: the
 * iPhone stays the hands-free phone it was over Bluetooth, the empty slots stay empty (0x28 at 0 and
 * 18, as without CarPlay, not at 3 as in tel1). As soon as Audi sends anything but APPLE_LINK, Audi's
 * values go through again. A phone that never reported anything before CarPlay gets 0 (none), and its
 * phone state stays Audi's. luka-dev's mib2q-carplay-rgi (GPL-3.0-or-later, MIB2Q) sends 3 and 15
 * on its one phone service instead. No classes of Audi's in here, so it can be tested on a Mac.
 *
 * Last good value (tel7). On the A6 (tel6, 01.12.2026) the iPhone once dropped its Bluetooth
 * hands-free link 19 s before CarPlay came up, so "the value before CarPlay" was already "no phone"
 * and the tab icon was crossed out. So the gate remembers the last good value too: the last time the
 * phone was a real phone (connection type 1 to 4, phone state 7 or 15). If that was current or ended
 * at most GOOD_WINDOW_MS before CarPlay came up, the cockpit keeps it; otherwise the value before
 * CarPlay as before.
 *
 * No Bluetooth phone at all (tel27). tester-02's S6 (P2873, beta6_rc1, 05.12.2026): with CarPlay by
 * cable and Bluetooth and WLAN off on the iPhone, calls worked but the tab icon was crossed out; the
 * iPhone had never been a hands-free phone, so the gate held 0 (none). The gate of the phone that is
 * the iPhone over Bluetooth on the A6 (phone 2, 0x29) therefore has a stand-in: without a good value
 * it keeps 3 (hands-free) and 15 (mobile on), what tel2 sent there (icon with bars, the steering-wheel
 * key works). Not if another gate already holds a real phone of Audi's (an iPhone over Bluetooth on
 * phone 3). Phone 1 (0x28) gets no stand-in: 3 there took the steering-wheel key away (tel1).
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayPhoneGate {
    /** Mobile connection types as in Audi's MobileConnectionType. */
    public static final int NO_CONNECTION = 0;
    public static final int APPLE_LINK = 5;
    /** Nothing received from Audi yet: send nothing for that value. */
    public static final int UNKNOWN = -1;
    /** Phone states of a usable phone: module on (7), mobile on (15). */
    public static final int MODULE_ON = 7;
    public static final int MOBILE_ON = 15;
    /** How long a good value counts after it ended. */
    public static final long GOOD_WINDOW_MS = 120000L;
    /** The stand-in for a phone gate without a good value: hands-free, mobile on (tel2, tel27). */
    public static final int STAND_IN_TYPE = 3;
    public static final int STAND_IN_STATE = MOBILE_ON;
    /** For tests: a fixed clock in ms; below 0 means the real clock. */
    static long testNow = -1L;

    /** Off: Audi's values always go through unchanged (for the settings switch later). */
    public static volatile boolean enabled = true;

    /** How many gates hold a phone right now; above 0 means CarPlay runs and the cockpit is held. */
    private static int heldPhones;
    /** How many gates hold a real phone that Audi reported (not the stand-in). */
    private static int heldReal;
    private static final Object HELD_LOCK = new Object();
    /** Runnables started (each in its own thread) when the last gate lets go. */
    private static final java.util.List END_LISTENERS = new java.util.ArrayList();
    /** Runnables started (each in its own thread) when the first gate closes (CarPlay came up). */
    private static final java.util.List START_LISTENERS = new java.util.ArrayList();

    private final String name;
    private final boolean active;
    /** Keeps the stand-in when there is no good value (only the iPhone's slot, phone 2). */
    private final boolean standIn;
    private int audiType = UNKNOWN;
    private int audiState = UNKNOWN;
    /** The last values Audi sent while it did not send APPLE_LINK. */
    private int beforeType = UNKNOWN;
    private int beforeState = UNKNOWN;
    /** The last good value (a real phone), and when it stopped being current (0: still current). */
    private int goodType = UNKNOWN;
    private int goodState = UNKNOWN;
    private long goodEndedAt;
    /** What the cockpit keeps while gated, chosen when the gate closed. */
    private int heldType = UNKNOWN;
    private int heldState = UNKNOWN;
    private boolean heldFromGood;
    private boolean heldStandIn;
    private boolean countedReal;
    private boolean gated;

    /** For tests: an active gate without a name. */
    public CarPlayPhoneGate() {
        this("phone", true);
    }

    /** name goes in front of every log line; active false only logs and passes Audi's values on. */
    public CarPlayPhoneGate(String name, boolean active) {
        this(name, active, false);
    }

    /** standIn true: without a good value the cockpit keeps the stand-in (3 and 15), see above. */
    public CarPlayPhoneGate(String name, boolean active, boolean standIn) {
        this.name = name;
        this.active = active;
        this.standIn = standIn;
    }

    /** Audi sends a connection type. Returns {type, state} to send; UNKNOWN means send nothing. */
    public synchronized int[] onConnectionType(int type) {
        if (type != audiType) {
            note("audi sends connection type " + typeName(type));
        }
        audiType = type;
        if (type != APPLE_LINK) {
            beforeType = type;
            beforeState = audiState;
            trackGood();
        }
        return decide();
    }

    /** Audi sends a phone state. Returns {type, state} to send; UNKNOWN means send nothing. */
    public synchronized int[] onPhoneState(int state) {
        if (state != audiState) {
            note("audi sends phone state " + state);
        }
        audiState = state;
        if (audiType != APPLE_LINK) {
            beforeState = state;
            trackGood();
        }
        return decide();
    }

    synchronized boolean isGated() {
        return gated;
    }

    /** While CarPlay runs the cockpit is kept on this phone as a real phone (connection type 1 to 4). */
    synchronized boolean heldAsPhone() {
        return gated && heldType >= 1 && heldType <= 4;
    }

    private int[] decide() {
        boolean g = active && enabled && audiType == APPLE_LINK;
        if (g && !gated) {
            chooseHeld();
        }
        int[] send = g ? held() : new int[] { audiType, audiState };
        if (g != gated) {
            gated = g;
            heldChanged(g);
            countReal(g && !heldStandIn && heldType >= 1 && heldType <= 4);
            note(g ? "gate on: cockpit keeps " + typeName(send[0]) + " and phone state " + send[1]
                     + (heldFromGood ? " (last good value)"
                        : heldStandIn ? " (stand-in, no bluetooth phone before carplay)" : " from before carplay")
                   : "gate off: cockpit gets audi's " + typeName(audiType) + " and phone state " + audiState);
        }
        return send;
    }

    /** Remembers the last good value; called for every value Audi sends outside CarPlay. */
    private void trackGood() {
        boolean good = audiType >= 1 && audiType <= 4 && (audiState == MODULE_ON || audiState == MOBILE_ON);
        if (good) {
            goodType = audiType;
            goodState = audiState;
            goodEndedAt = 0L;
        } else if (goodType != UNKNOWN && goodEndedAt == 0L) {
            goodEndedAt = Math.max(1L, now());
        }
    }

    /** When the gate closes: the last good value if recent enough, else the value before CarPlay. */
    private void chooseHeld() {
        heldFromGood = goodType != UNKNOWN && (goodEndedAt == 0L || now() - goodEndedAt <= GOOD_WINDOW_MS);
        heldStandIn = false;
        if (heldFromGood) {
            heldType = goodType;
            heldState = goodState;
        } else {
            heldType = beforeType == UNKNOWN ? NO_CONNECTION : beforeType;
            heldState = beforeType == UNKNOWN ? UNKNOWN : beforeState;
            if (standIn && realHeldElsewhere() == 0) {
                heldStandIn = true;
                heldType = STAND_IN_TYPE;
                heldState = STAND_IN_STATE;
            }
        }
    }

    private static int realHeldElsewhere() {
        synchronized (HELD_LOCK) {
            return heldReal;
        }
    }

    /** Keeps heldReal in step: this gate holds a real phone of Audi's (on) or no longer (off). */
    private void countReal(boolean on) {
        if (on == countedReal) {
            return;
        }
        countedReal = on;
        synchronized (HELD_LOCK) {
            heldReal += on ? 1 : -1;
            if (heldReal < 0) {
                heldReal = 0;
            }
        }
    }

    /** What the cockpit gets while Audi sends APPLE_LINK for this phone. */
    private int[] held() {
        return new int[] { heldType, heldState == UNKNOWN ? audiState : heldState };
    }

    static long now() {
        return testNow >= 0L ? testNow : System.currentTimeMillis();
    }

    /** True while at least one phone is held (CarPlay runs); for the other held cockpit values. */
    public static boolean isCarPlayHeld() {
        synchronized (HELD_LOCK) {
            return heldPhones > 0;
        }
    }

    /** r runs in its own thread whenever the last held phone is let go (CarPlay ended). */
    public static void addEndListener(Runnable r) {
        synchronized (HELD_LOCK) {
            END_LISTENERS.add(r);
        }
    }

    /** For tests: forget every held phone (gates of earlier cases stay closed otherwise). */
    static void resetHeldForTests() {
        synchronized (HELD_LOCK) {
            heldPhones = 0;
            heldReal = 0;
        }
    }

    /** r runs in its own thread whenever the first phone is held (CarPlay came up). */
    public static void addStartListener(Runnable r) {
        synchronized (HELD_LOCK) {
            START_LISTENERS.add(r);
        }
    }

    private static void heldChanged(boolean on) {
        java.util.List run = null;
        synchronized (HELD_LOCK) {
            heldPhones += on ? 1 : -1;
            if (heldPhones < 0) {
                heldPhones = 0;
            }
            if (!on && heldPhones == 0) {
                run = new java.util.ArrayList(END_LISTENERS);
            } else if (on && heldPhones == 1) {
                run = new java.util.ArrayList(START_LISTENERS);
            }
        }
        for (int i = 0; run != null && i < run.size(); i++) {
            try {
                Thread t = new Thread((Runnable) run.get(i), "CarPlayPhoneHold");
                t.setDaemon(true);
                t.start();
            } catch (Throwable t) {
            }
        }
    }

    static String typeName(int t) {
        switch (t) {
            case -1: return "nothing";
            case 0: return "0 (none)";
            case 1: return "1 (internal sim)";
            case 2: return "2 (cable)";
            case 3: return "3 (hands-free)";
            case 4: return "4 (remote sim)";
            case 5: return "5 (apple link)";
            case 6: return "6 (google link)";
            case 7: return "7 (baidu link)";
            default: return t + " (?)";
        }
    }

    private void note(String line) {
        try {
            CarPlayPhoneProbe.note(name + ": " + line);
        } catch (Throwable t) {
        }
    }
}
