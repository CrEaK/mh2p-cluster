/*
 * CarPlayLatestOp - CarPlay calls in the cockpit (tel22): after a CarPlay call was accepted or
 * dialed from the cockpit, the cockpit goes to the phone tab, as it does for a Bluetooth call.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. With Bluetooth the cockpit changes to the phone tab when a call is accepted in the instrument
 * cluster's popup; with CarPlay it stayed where it was, although the cluster got the same BAP call
 * states (A6, tel21, 03.12.2026). The change is not the cluster's doing: Audi's phone app writes the
 * "latest call operation" into the model 4741 (LatestCallOperationChoiceHander, P2711), and the
 * cockpit's system state machine goes to the phone context when that model changes to
 * CLUSTER_ACCEPTED (1) or CLUSTER_DIALED (2) (tghu.system.sm.CombiContextSMM: mediator on 4741 fires
 * event 2765, transition 260 with that guard, target the phone root state). Audi derives the value
 * from the Bluetooth phone's pending call operation only.
 *
 * How. The places where the cockpit acts on a CarPlay call report it here:
 *   accepted(): "Anruf annehmen" in the cluster's popup (BAP AcceptCall) and the steering-wheel
 *               phone key while a call rings (Audi's MflTelephoneKeyHandler uses terminal "cluster"
 *               for that key, too);
 *   dialed():   a number dialed from the cockpit's call list.
 * CarPlayCallFeeder's tick calls poll() with the state of CarPlay's calls. Once the accepted call is
 * active, or the dialed call is there, the model gets 1 or 2 - with Audi's "forced update" if it
 * holds that value already, so the state machine sees a change. When no call is left the model goes
 * back to NO_TERMINAL_ACTION (0), as Audi sets it without a call. A report is forgotten when its
 * call ends before it was active, or when no call follows within VALID_MS. Calls accepted on the phone or on the CarPlay screen report nothing here, and
 * the cockpit stays where it is, as with Audi's MU_ACCEPTED.
 * No classes of Audi's in here; the model is handed in.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayLatestOp {
    /** Audi's LatestCallOperationChoiceEnum ordinals. */
    public static final int NO_TERMINAL_ACTION = 0;
    public static final int CLUSTER_ACCEPTED = 1;
    public static final int CLUSTER_DIALED = 2;

    /** poll()'s view of CarPlay's calls. */
    public static final int CALLS_NONE = 0;
    public static final int CALLS_RINGING = 1;
    public static final int CALLS_DIALING = 2;
    public static final int CALLS_ACTIVE = 3;

    /** How long a report waits for its call. */
    static final long VALID_MS = 15000L;

    /** Off: the model is left alone. */
    public static volatile boolean enabled = true;

    /** Audi's model 4741. */
    public interface Model {
        /** The model's value, -1 if it cannot be read. */
        int get();

        /** force: Audi's forceUpdate(true) around setValue, so a same value fires the change event. */
        void set(int value, boolean force);
    }

    private static int pending = NO_TERMINAL_ACTION;
    private static long pendingAt;
    /** A call was there since the report: when it is gone, the report is spent. */
    private static boolean pendingSawCall;
    private static boolean written;

    private CarPlayLatestOp() {
    }

    /** A ringing CarPlay call was accepted from the cockpit. Audi's threads; never throws. */
    public static synchronized void accepted(long now) {
        pending = CLUSTER_ACCEPTED;
        pendingAt = now;
        pendingSawCall = true; // it was accepted, so it is there
    }

    /** A CarPlay call was dialed from the cockpit. Audi's threads; never throws. */
    public static synchronized void dialed(long now) {
        pending = CLUSTER_DIALED;
        pendingAt = now;
        pendingSawCall = false; // CarPlay reports the new call a moment later
    }

    /** CarPlayCallFeeder's tick. calls: CALLS_*. Never throws. */
    static synchronized void poll(int calls, Model model, long now) {
        try {
            if (!enabled || model == null) {
                return;
            }
            if (calls == CALLS_NONE) {
                if (written) {
                    written = false;
                    if (model.get() != NO_TERMINAL_ACTION) {
                        model.set(NO_TERMINAL_ACTION, false);
                    }
                    note("latest call operation: no call any more, model 4741 back to 0");
                }
                if (pending != NO_TERMINAL_ACTION && (pendingSawCall || now - pendingAt > VALID_MS)) {
                    note("latest call operation: " + name(pending) + " from the cockpit, but "
                            + (pendingSawCall ? "the call ended before it was active" : "no call followed") + ", forgotten");
                    pending = NO_TERMINAL_ACTION;
                }
                return;
            }
            if (pending != NO_TERMINAL_ACTION) {
                pendingSawCall = true;
            }
            boolean due = (pending == CLUSTER_ACCEPTED && calls == CALLS_ACTIVE)
                    || (pending == CLUSTER_DIALED && (calls == CALLS_DIALING || calls == CALLS_ACTIVE));
            if (!due) {
                return;
            }
            int value = pending;
            pending = NO_TERMINAL_ACTION;
            boolean same = model.get() == value;
            model.set(value, same);
            written = true;
            note("latest call operation: " + name(value) + " from the cockpit, model 4741 = " + value
                    + (same ? " (forced update)" : "") + ", the cockpit goes to the phone tab");
        } catch (Throwable t) {
            note("latest call operation: " + t);
        }
    }

    static String name(int value) {
        return value == CLUSTER_ACCEPTED ? "call accepted" : value == CLUSTER_DIALED ? "call dialed" : "nothing";
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
