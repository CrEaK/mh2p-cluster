/*
 * CarPlayCallAccepter - CarPlay calls in the cockpit (tel19): "Anruf annehmen" in the instrument
 * cluster's call popup accepts the ringing CarPlay call.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The cluster sends the BAP command AcceptCall; the shadowed BapCommandAcceptCall asks
 * CarPlayCallFeeder, which comes here. DSICarplay.requestAcceptCall(action, callId) is the request
 * dio_manager turns into the iAP2 message AcceptCall (its sibling requestEndCall ends and declines
 * calls since tel11); Audi's HMI itself never calls it, so a short-lived thread looks 1.5 s later
 * whether CarPlay reports the call as active and says so in the log. The steering-wheel key keeps
 * accepting through Audi's own path either way.
 *
 * Fallback (tel28). On the A6 by cable (05.12.2026, tel27) requestAcceptCall once left the call
 * ringing until the caller gave up, and Alex1907 (Q8, beta6_rc1) had to answer on the MMI. The
 * steering-wheel key always worked: Audi's terminal-mode path posts buttons to CarPlay
 * (DSICarplay.postButtonEvent, pressed then released, CarplayDSILifecycleController). So if the call
 * still rings checkAfterMs later, the accepter posts BUTTON_ACCEPT_CALL; if it rings another
 * checkAfterMs later, BUTTON_FLASH_CALL (what the key sends; it answers a ringing call). The state is
 * read again right before each step, so nothing is sent once the call is active or gone.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayCallAccepter {
    /** DSICarplay.ACCEPTACTION_ACCEPT_OR_HOLD_AND_ACCEPT. */
    public static final int ACCEPT_OR_HOLD_AND_ACCEPT = 0;
    /** DSICarplay.BUTTON_ACCEPT_CALL and BUTTON_FLASH_CALL. */
    public static final int BUTTON_ACCEPT_CALL = 13;
    public static final int BUTTON_FLASH_CALL = 20;
    static long checkAfterMs = 1500L;

    /** Real: DSICarplay. */
    public interface Actions {
        /** DSICarplay.requestAcceptCall; false if the DSI was not reachable. */
        boolean requestAcceptCall(int acceptAction, String callId);

        /** DSICarplay.postButtonEvent pressed, then released; false if the DSI was not reachable. */
        boolean pressButton(int button);
    }

    private CarPlayCallAccepter() {
    }

    /**
     * Accepts the ringing call with this id. False if there is none or the request could not be sent
     * (the caller then lets Audi's own handling answer the cluster). Never blocks.
     */
    public static boolean accept(final CarPlayCallScreen screen, Actions actions, final String id, String who) {
        if (id == null || screen.stateOf(id) != CarPlayCallScreen.CP_CONNECTING) {
            note("accept call (" + who + "): no ringing carplay call, left to audi");
            return false;
        }
        boolean sent = false;
        try {
            sent = actions.requestAcceptCall(ACCEPT_OR_HOLD_AND_ACCEPT, id);
        } catch (Throwable t) {
            note("accept call: requestAcceptCall failed: " + t);
        }
        note("accept call (" + who + "): requestAcceptCall(accept) for the ringing call id=" + CarPlayPhoneProbe.tail(id, 6)
                + (sent ? " sent" : " not sent (no carplay dsi), left to audi"));
        if (!sent) {
            return false;
        }
        final Actions act = actions;
        Thread t = new Thread(new Runnable() {
            public void run() {
                if (!stillRinging(screen, id, "requestAcceptCall did not answer it, BUTTON_ACCEPT_CALL")) {
                    return;
                }
                press(act, BUTTON_ACCEPT_CALL, "BUTTON_ACCEPT_CALL");
                if (!stillRinging(screen, id, "BUTTON_ACCEPT_CALL did not answer it, BUTTON_FLASH_CALL")) {
                    return;
                }
                press(act, BUTTON_FLASH_CALL, "BUTTON_FLASH_CALL");
                stillRinging(screen, id, "BUTTON_FLASH_CALL did not answer it either");
            }
        }, "CarPlayCallAccepter");
        t.setDaemon(true);
        t.setPriority(Thread.NORM_PRIORITY);
        t.start();
        return true;
    }

    /** Waits checkAfterMs and logs the state; true if the call still rings (then: what comes next). */
    private static boolean stillRinging(CarPlayCallScreen screen, String id, String next) {
        try {
            Thread.sleep(checkAfterMs);
        } catch (InterruptedException e) {
            return false;
        }
        int now = screen.stateOf(id);
        boolean ringing = now == CarPlayCallScreen.CP_CONNECTING;
        note("accept call: " + checkAfterMs + " ms later the call is " + CarPlayCallEnder.stateName(now)
                + (ringing ? " (" + next + ")" : ""));
        return ringing;
    }

    private static void press(Actions actions, int button, String name) {
        boolean ok = false;
        try {
            ok = actions.pressButton(button);
        } catch (Throwable t) {
            note("accept call: " + name + " failed: " + t);
            return;
        }
        note("accept call: " + name + (ok ? " pressed and released" : " not sent (no carplay dsi)"));
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
