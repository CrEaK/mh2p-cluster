/*
 * CarPlayHold - CarPlay calls in the cockpit: keeps one cockpit value at what it was before CarPlay
 * while CarPlay runs.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. With tel4 (A6, 30.11.2026) the log of all cockpit BAP values showed what changes when CarPlay
 * comes up besides the connection types: the iPhone's Bluetooth hands-free link goes down, and with
 * it 0x29 function 47 (ACTIVE_PHONE) goes from "displayed phone 2, phone 2 available" to "displayed
 * phone 0, no phone available"; it comes back when CarPlay ends, together with the note going away.
 * The other changes are the same consequence (no SIM, no provider, no signal, no user name).
 *
 * How. A facade (PhoneGlobal for ACTIVE_PHONE) hands Audi's arguments to an instance of this class
 * and sends what comes back: Audi's own while CarPlayPhoneGate holds no phone, the last ones from
 * before CarPlay while it does. When CarPlay ends, onCarPlayEnd() returns Audi's latest, which the
 * facade sends, so the cockpit is up to date even if Audi sends nothing new. No classes of Audi's in
 * here, so it can be tested on a Mac.
 *
 * Last good value (tel7): as in CarPlayPhoneGate, the facade says which args are good (a phone is
 * displayed). When CarPlay comes up, the cockpit keeps the last good args if they were current or
 * ended at most CarPlayPhoneGate.GOOD_WINDOW_MS before, else the last args before CarPlay.
 *
 * Stand-in (tel27): without a good value the facade's stand-in is kept instead, if it gave one (for
 * ACTIVE_PHONE: phone 2 displayed and available, as on the A6 with the iPhone over Bluetooth). And
 * when CarPlay comes up, onCarPlayStart() starts the hold at once, because without a Bluetooth phone
 * Audi may send nothing new for this value while CarPlay runs.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayHold {
    private final String name;
    private Object[] before;
    private Object[] last;
    private Object[] good;
    private long goodEndedAt;
    private Object[] kept;
    private boolean holding;
    private Object[] standIn;

    public CarPlayHold(String name) {
        this.name = name;
    }

    /** What the cockpit keeps when there is no good value; null: the value before CarPlay. */
    public synchronized void setStandIn(Object[] args) {
        standIn = args;
    }

    /** As onAudi(args, carplay, true). */
    public synchronized Object[] onAudi(Object[] args, boolean carplay) {
        return onAudi(args, carplay, true);
    }

    /**
     * Audi sends args. Returns the args to send. carplay: CarPlayPhoneGate.isCarPlayHeld(); isGood:
     * the args describe a usable phone (for ACTIVE_PHONE: a phone is displayed).
     */
    public synchronized Object[] onAudi(Object[] args, boolean carplay, boolean isGood) {
        last = args;
        if (!carplay) {
            before = args;
            if (isGood) {
                good = args;
                goodEndedAt = 0L;
            } else if (good != null && goodEndedAt == 0L) {
                goodEndedAt = Math.max(1L, CarPlayPhoneGate.now());
            }
            if (holding) {
                holding = false;
                note("hold off: cockpit gets audi's " + show(args));
            }
            return args;
        }
        if (!holding) {
            startHold("audi sends " + show(args));
        }
        return kept != null ? kept : args;
    }

    /**
     * CarPlay came up: starts the hold if Audi has not started it yet. Returns the args to send, or
     * null when the hold already runs or there is nothing to send.
     */
    public synchronized Object[] onCarPlayStart() {
        if (holding) {
            return null;
        }
        startHold("carplay came up, audi's last " + show(last));
        return kept != null ? kept : last;
    }

    private void startHold(String why) {
        holding = true;
        boolean fromGood = good != null && (goodEndedAt == 0L || CarPlayPhoneGate.now() - goodEndedAt <= CarPlayPhoneGate.GOOD_WINDOW_MS);
        boolean useStandIn = !fromGood && standIn != null;
        kept = fromGood ? good : useStandIn ? standIn : before;
        note("hold on: " + why + ", cockpit keeps "
                + (kept != null ? show(kept) + (fromGood ? " (last good value)" : useStandIn ? " (stand-in, no phone displayed before carplay)" : "")
                   : "audi's (nothing before)"));
    }

    /** CarPlay ended: Audi's latest args to send, or null when nothing was held. */
    public synchronized Object[] onCarPlayEnd() {
        if (!holding) {
            return null;
        }
        holding = false;
        note("hold off (carplay ended): cockpit gets audi's " + show(last));
        return last;
    }

    synchronized boolean isHolding() {
        return holding;
    }

    static String show(Object[] args) {
        if (args == null) {
            return "null";
        }
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < args.length; i++) {
            if (i > 0) {
                b.append(", ");
            }
            b.append(String.valueOf(args[i]));
        }
        return b.toString();
    }

    private void note(String line) {
        try {
            CarPlayPhoneProbe.note(name + ": " + line);
        } catch (Throwable t) {
        }
    }
}
