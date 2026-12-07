/*
 * CarPlayCallEnder - CarPlay calls in the cockpit, stage 3: "Anruf beenden" in the cockpit's call
 * screen ends the CarPlay call.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. The cockpit's call screen (KOMBI_PHONE_CALL_ACTIVE_1) offers "Anruf beenden" (button model
 * 301288). Audi's HangupSingleCallButtonListener hangs up only Bluetooth calls, so for a CarPlay call
 * the button did nothing (A6, 01.12.2026). The steering-wheel key worked, because Audi's terminal-mode
 * path sends it to CarPlay as FLASH (CarplayDSILifecycleController.endCall: BUTTON_END_CALL on wheels
 * with two phone keys, else BUTTON_FLASH_CALL). FLASH answers a ringing call, so it cannot serve as
 * "end" for every state.
 *
 * How. First DSICarplay.requestEndCall(ENDACTION_END_OR_DECLINE, uniqueCallID): ends an active call,
 * declines a ringing one; dio_manager implements it as iAP2 EndCall (read in the image), but Audi's
 * HMI never calls it, so it is unproven on the car. If an active or held call is still reported as
 * such FALLBACK_AFTER_MS later, Audi's own ITerminalModeUpdateService.endCallViaTM() (the steering-wheel
 * path, FLASH) hangs it up. No fallback for a ringing call: FLASH would answer it. Every step is
 * logged, so a test on the car shows which path ended the call. The actions are an interface, so this
 * class can be tested on a Mac; the real ones are in CarPlayCallFeeder.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayCallEnder {
    /** DSICarplay.ENDACTION_END_OR_DECLINE. */
    public static final int END_OR_DECLINE = 0;
    /** How long requestEndCall gets before the fallback. */
    static long fallbackAfterMs = 1500L;

    /** What the ender can do; real: DSICarplay and ITerminalModeUpdateService. */
    public interface Actions {
        /** DSICarplay.requestEndCall; false if the DSI was not reachable. */
        boolean requestEndCall(int endAction, String callId);

        /** ITerminalModeUpdateService.endCallViaTM; false if the service was not reachable. */
        boolean endCallViaTM();
    }

    private CarPlayCallEnder() {
    }

    /**
     * Ends the call the cockpit shows. Returns false if there is none. The fallback runs in its own
     * short-lived thread; the caller (Audi's button listener) never waits.
     */
    public static boolean endShownCall(final CarPlayCallScreen screen, final Actions actions) {
        final CarPlayCallScreen.Call call = screen.shownCall();
        if (call == null) {
            note("end call: no carplay call shown, nothing to end");
            return false;
        }
        final String id = call.id;
        boolean sent = false;
        try {
            sent = actions.requestEndCall(END_OR_DECLINE, id);
        } catch (Throwable t) {
            note("end call: requestEndCall failed: " + t);
        }
        note("end call: requestEndCall(end or decline) for the " + stateName(call.state) + " call id="
                + CarPlayPhoneProbe.tail(id, 6) + (sent ? " sent" : " not sent (no carplay dsi)"));
        if (call.state != CarPlayCallScreen.CP_ACTIVE && call.state != CarPlayCallScreen.CP_HOLDING) {
            return true; // ringing or dialing: no FLASH, it would answer
        }
        Thread t = new Thread(new Runnable() {
            public void run() {
                try {
                    Thread.sleep(fallbackAfterMs);
                } catch (InterruptedException e) {
                    return;
                }
                int now = screen.stateOf(id);
                if (now == CarPlayCallScreen.CP_ACTIVE || now == CarPlayCallScreen.CP_HOLDING) {
                    boolean ok = false;
                    try {
                        ok = actions.endCallViaTM();
                    } catch (Throwable t) {
                        note("end call: endCallViaTM failed: " + t);
                    }
                    note("end call: still " + stateName(now) + " after " + fallbackAfterMs + " ms, endCallViaTM (flash) "
                            + (ok ? "sent" : "not sent (no terminal-mode service)"));
                } else {
                    note("end call: ended by requestEndCall (now " + stateName(now) + ")");
                }
            }
        }, "CarPlayCallEnder");
        t.setDaemon(true);
        t.setPriority(Thread.NORM_PRIORITY);
        t.start();
        return true;
    }

    static String stateName(int state) {
        switch (state) {
            case CarPlayCallScreen.CP_DISCONNECTED: return "disconnected";
            case CarPlayCallScreen.CP_ACTIVE: return "active";
            case CarPlayCallScreen.CP_HOLDING: return "held";
            case CarPlayCallScreen.CP_CONNECTING: return "connecting";
            case -1: return "gone";
            default: return "state " + state;
        }
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
