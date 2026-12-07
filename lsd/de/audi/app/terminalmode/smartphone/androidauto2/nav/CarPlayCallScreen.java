/*
 * CarPlayCallScreen - CarPlay calls in the cockpit, stage 2 (tel7): what the cockpit's call screen
 * should show for the calls CarPlay reports.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. On the C8 the cockpit's phone tab is drawn by the MMI application combitelephone. Its call
 * screen KOMBI_PHONE_CALL_ACTIVE_1 shows the MMI's call models, which Audi's CallScreenModelHandler
 * fills only from the Bluetooth phone (P2711, read in the image). The CarPlay calls reach the HMI
 * (DSICarplay updateCallState, seen on the A6 in stage 0) but nobody writes them into these models.
 * CarPlayCallFeeder does that; this class only computes the values, so it can be tested on a Mac.
 *
 * Values, as Audi's RevoCallModelHelper computes them for a Bluetooth call:
 * - call UI state (CALL_STATE_CHOICE): 0 idle, 1 one call;
 * - status (SINGLE_CALL_STATUS_CHOICE): 0 "Verbindung wird aufgebaut...", 1 "Aktives
 *   Telefongespräch", 3 "Gehaltenes Telefongespräch", 9 "Wird beendet...";
 * - name: the contact name, else the number; null shows Audi's "Unbekannt";
 * - number: the number, only when the name is shown above it;
 * - duration: m:ss or h:mm:ss from the moment the call became active, only while active or held.
 * One call is shown: an active one first, then a held one, then one connecting. A call that ended
 * stays as "Wird beendet..." for END_SHOW_MS, then the screen is idle again.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.util.HashMap;
import java.util.Map;

public final class CarPlayCallScreen {
    /** CarPlay call states (DSICarplay CallState). */
    public static final int CP_DISCONNECTED = 0;
    public static final int CP_ACTIVE = 1;
    public static final int CP_HOLDING = 2;
    public static final int CP_CONNECTING = 3;

    public static final int UI_IDLE = 0;
    public static final int UI_SINGLE_CALL = 1;
    public static final int STATUS_NONE = -1;
    public static final int STATUS_CONNECTING = 0;
    public static final int STATUS_ACTIVE = 1;
    public static final int STATUS_HELD = 3;
    public static final int STATUS_ENDING = 9;

    /** How long an ended call stays on the screen. */
    public static final long END_SHOW_MS = 2000L;

    /** One CarPlay call as reported. */
    public static final class Call {
        final String id;
        final int state;
        final String name;
        final String number;

        public Call(String id, int state, String name, String number) {
            this.id = id;
            this.state = state;
            this.name = name;
            this.number = number;
        }
    }

    /** What the screen shows. */
    public static final class View {
        public final int uiState;
        public final int status;
        public final String name;
        public final String number;
        public final String duration;

        View(int uiState, int status, String name, String number, String duration) {
            this.uiState = uiState;
            this.status = status;
            this.name = name;
            this.number = number;
            this.duration = duration;
        }

        public boolean sameAs(View o) {
            return o != null && uiState == o.uiState && status == o.status && eq(name, o.name) && eq(number, o.number)
                    && eq(duration, o.duration);
        }

        /** For the log: no names or numbers, only their length. */
        public String describe() {
            if (uiState == UI_IDLE) {
                return "idle";
            }
            return "call status " + status + " name " + (name == null ? "unknown" : name.length() + " chars")
                    + " number " + number.length() + " chars duration " + (duration.length() == 0 ? "-" : duration);
        }
    }

    private static final View IDLE = new View(UI_IDLE, STATUS_NONE, null, "", "");

    private Call[] calls = new Call[0];
    /** call id -> time it first was active. */
    private final Map activeSince = new HashMap();
    /** The ended call still shown, and since when it is ended. */
    private Call ended;
    private long endedAt;

    /** CarPlay reports its calls (the whole list each time). */
    public synchronized void update(Call[] now, long time) {
        Call[] list = now == null ? new Call[0] : now;
        for (int i = 0; i < list.length; i++) {
            Call c = list[i];
            if (c == null) {
                continue;
            }
            if ((c.state == CP_ACTIVE || c.state == CP_HOLDING) && !activeSince.containsKey(key(c))) {
                activeSince.put(key(c), new Long(time));
            }
            if (c.state == CP_DISCONNECTED && !wasDisconnected(key(c))) {
                ended = c;
                endedAt = time;
            }
        }
        calls = list;
    }

    /** What the screen should show at time. */
    public synchronized View view(long time) {
        Call shown = pick(CP_ACTIVE);
        if (shown == null) {
            shown = pick(CP_HOLDING);
        }
        if (shown == null) {
            shown = pick(CP_CONNECTING);
        }
        if (shown == null) {
            if (ended != null && time - endedAt <= END_SHOW_MS) {
                return build(ended, STATUS_ENDING, "");
            }
            activeSince.clear();
            return IDLE;
        }
        int status = shown.state == CP_ACTIVE ? STATUS_ACTIVE : shown.state == CP_HOLDING ? STATUS_HELD : STATUS_CONNECTING;
        String duration = "";
        Long since = (Long) activeSince.get(key(shown));
        if (since != null && (shown.state == CP_ACTIVE || shown.state == CP_HOLDING)) {
            duration = formatDuration((time - since.longValue()) / 1000L);
        }
        return build(shown, status, duration);
    }

    /** The call the screen shows now (active, else held, else connecting), or null. */
    public synchronized Call shownCall() {
        Call c = pick(CP_ACTIVE);
        if (c == null) {
            c = pick(CP_HOLDING);
        }
        if (c == null) {
            c = pick(CP_CONNECTING);
        }
        return c;
    }

    /** The current state CarPlay reports for the call with this id, or -1 if it is not in the list. */
    public synchronized int stateOf(String id) {
        for (int i = 0; i < calls.length; i++) {
            if (calls[i] != null && key(calls[i]).equals(id == null ? "" : id)) {
                return calls[i].state;
            }
        }
        return -1;
    }

    /**
     * True while CarPlay reports a call that is not over, or one ended at most withinMs before time.
     * Used to keep Audi's steering-wheel key handler from opening the call-list popup for a key press
     * that CarPlay uses to answer or hang up (shadowed MflTelephoneKeyHandler).
     */
    public synchronized boolean callNowOrWithin(long time, long withinMs) {
        for (int i = 0; i < calls.length; i++) {
            if (calls[i] != null && calls[i].state != CP_DISCONNECTED) {
                return true;
            }
        }
        return ended != null && time - endedAt <= withinMs;
    }

    private View build(Call c, int status, String duration) {
        String name = clean(c.name);
        String number = clean(c.number);
        boolean hasName = name.length() > 0 && !name.equals(number);
        String shownName = hasName ? name : number.length() > 0 ? number : null;
        return new View(UI_SINGLE_CALL, status, shownName, hasName ? number : "", duration);
    }

    private Call pick(int state) {
        for (int i = 0; i < calls.length; i++) {
            if (calls[i] != null && calls[i].state == state) {
                return calls[i];
            }
        }
        return null;
    }

    private boolean wasDisconnected(String key) {
        for (int i = 0; i < calls.length; i++) {
            if (calls[i] != null && key(calls[i]).equals(key) && calls[i].state == CP_DISCONNECTED) {
                return true;
            }
        }
        return false;
    }

    private static String key(Call c) {
        return c.id == null ? "" : c.id;
    }

    private static String clean(String s) {
        return s == null ? "" : s.trim();
    }

    static boolean eq(String a, String b) {
        return a == null ? b == null : a.equals(b);
    }

    /** As Audi's RevoCallModelHelper: m:ss, or h:mm:ss from one hour. */
    static String formatDuration(long seconds) {
        long s = seconds < 0L ? 0L : seconds;
        long hh = s / 3600L;
        long mm = s % 3600L / 60L;
        long ss = s % 60L;
        StringBuffer b = new StringBuffer();
        if (hh > 0L) {
            b.append(hh).append(':');
            if (mm < 10L) {
                b.append('0');
            }
        }
        b.append(mm).append(':');
        if (ss < 10L) {
            b.append('0');
        }
        b.append(ss);
        return b.toString();
    }
}
