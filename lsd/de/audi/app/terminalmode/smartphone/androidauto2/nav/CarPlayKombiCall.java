/*
 * CarPlayKombiCall - CarPlay calls in the cockpit (tel19): an incoming CarPlay call rings in the
 * cockpit outside the phone tab too, with the instrument cluster's own call popup.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. With a Bluetooth phone the cluster shows a popup over the map when a call comes in: number,
 * "auf <phone name>", "Anruf annehmen", "Anruf ablehnen", "Stumm schalten" (A6, 03.12.2026). No
 * screen of the HMI's cockpit apps draws it; the cluster draws it from what Audi's phone app sends
 * over BAP for that phone (A6, tel17 log, phone 2 on module 0x29): CALL_STATE callState0=1
 * (RINGING_WAITING) callType0=1 (single voice call) with acceptCall=true, CALL_INFO with name and
 * number, ACTIVE_USER with the phone's name. Audi's BapPropertyCallLists computes these from the
 * Bluetooth phone only, so under CarPlay the cluster never hears of a call, and the cockpit showed a
 * CarPlay call in the phone tab only (tel15, tel17).
 *
 * How. The shadowed facades Phone1 to Phone3 (the objects Audi's phone app hands its BAP values to)
 * each own a Slot. CarPlayCallFeeder reports CarPlay's calls (pick); the first phone the cockpit is
 * kept on as a real phone (CarPlayPhoneGate.heldAsPhone: on the A6 the iPhone's Bluetooth slot,
 * phone 2) gets them as its calls, in the states Audi sends for a Bluetooth call (A6, tel20 log):
 *   incoming and connecting -> RINGING_WAITING, "accept" possible (the cluster's popup)
 *   outgoing and connecting -> DIALING
 *   active                  -> ACTIVE (with Bluetooth the cockpit then goes to the phone tab)
 *   held                    -> ON_HOLD
 * A second call that comes in during a call is left to CarPlay. While CarPlay calls are shown,
 * Audi's own call lists for that phone are remembered, not sent; when the last call is over they
 * are sent again (empty lists under CarPlay).
 * Every change goes out as Audi's BapPropertyCallLists sends a full update: call states, call
 * infos, then all extended call options. The cockpit connector opens a "function synchronisation"
 * with the call states (AppConnectorPhone2.updateCallsStates2: startSync) that waits for all three
 * functions (FunctionSynchronizationPhone2: 30, 31, 32) and otherwise closes only after 20 s
 * (CommandUpdateFunctions.INCOMPLETE_SYNC_TIMEOUT_DELAY). tel19 sent infos and states only, in that
 * order: no popup on the A6 (03.12.2026). tel20 sent the ringing as a full update: the popup came,
 * "Anruf annehmen" and "Anruf ablehnen" worked; it sent nothing for the running call, and the
 * cockpit stayed where it was after accepting.
 * While a call rings at the cluster, CarPlayCallFeeder keeps it out of the phone tab's models (update
 * returns true): Audi shows a ringing Bluetooth call in the popup only (CALL_STATE_CHOICE stays 0
 * until it is accepted; A6, tel17 and tel20 logs), and tel20 showed it twice in the phone tab.
 * The phone's name: Audi clears ACTIVE_USER when Bluetooth goes for CarPlay, so the popup would say
 * "auf" and nothing. While the phone is held, the cockpit keeps the last name it had.
 * The cluster's answers come back as BAP commands; the shadowed BapCommandAcceptCall and
 * BapCommandHangupCall hand them to CarPlayCallFeeder (DSICarplay.requestAcceptCall / requestEndCall).
 *
 * Off: /tmp/carplay_popup_off (looked at when a call starts ringing), or enabled = false.
 * No classes of Audi's in here (the BAP objects are built in CarPlayKombiData), so it is tested on a
 * Mac. The log gets states and lengths, never names or numbers.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.atip.interapp.terminalmode.CallStateChanged;
import java.io.File;
import java.util.ArrayList;
import java.util.List;

public final class CarPlayKombiCall {
    /** Off: nothing is sent for CarPlay calls, and Audi's values go through as they come. */
    public static volatile boolean enabled = true;
    static String offFile = "/tmp/carplay_popup_off";

    /** CarPlay's call states and directions (org.dsi.ifc.carplay.DSICarplay). */
    static final int CP_ACTIVE = 1;
    static final int CP_HOLDING = 2;
    static final int CP_CONNECTING = 3;
    static final int INCOMING = 0;

    /** What a facade can send to its cockpit module; the lists are Audi's GList objects. */
    public interface Out {
        void user(String name);

        void states(Object list);

        void infos(Object list);

        /** Extended call options alone (Audi's updateExtendedCallOptions). */
        void ext(Object list);

        /** Extended call options with the audio sink and the available sinks (updateAllExtendedCallOptions). */
        void allExt(Object list, Object sink, Object sinks);

        void sink(Object sink);

        void sinks(Object sinks);

        /** Voice calls in these BAP call states; accept[i]: the call can be accepted. */
        Object callStates(int[] bapStates, boolean[] accept);

        Object callInfos(String[] names, String[] numbers);

        /** The extended options of n calls: no "reject with SMS". */
        Object callExt(int n);

        /** No calls. */
        Object none();

        /** "No current audio sink" and an empty set of sinks, for a phone Audi never sent any for. */
        Object noSink();

        Object noSinks();

        /** tel25: the status bar's values (Audi's SignalQuality, RegistrationState, providers). */
        void signal(Object quality);

        void registration(Object state, Object network, Object data);

        void provider(Object network, Object service);

        Object signalOf(int percents);

        /** {state, network type unknown, no data service}, as Audi sends for a Bluetooth phone. */
        Object[] registrationOf(int bapRegistration);

        /** {network provider with the name (available if not empty), service provider without}. */
        Object[] providerOf(String operator);
    }

    /** One cockpit phone (one facade). */
    public static final class Slot {
        private final String label;
        private final CarPlayPhoneGate gate;
        private final Out out;
        private String audiUser;
        private boolean haveUser;
        private String lastGoodUser;
        private String sentUser;
        private boolean haveSent;
        private boolean userHeld;
        private Object audiStates;
        private boolean haveStates;
        private Object audiInfos;
        private boolean haveInfos;
        private Object audiExt;
        private Object audiSink;
        private Object audiSinks;
        private boolean shown;
        // tel25: the status bar's values
        private Object audiSignal;
        private boolean haveSignal;
        private Object[] audiRegistration;
        private Object[] audiProvider;
        private boolean networkHeld;
        private String sentNetwork;

        Slot(String label, CarPlayPhoneGate gate, Out out) {
            this.label = label;
            this.gate = gate;
            this.out = out;
        }

        /** Audi sends the phone's name (ACTIVE_USER). */
        public synchronized void audiUser(String name) {
            String[] send;
            try {
                audiUser = name;
                haveUser = true;
                if (filled(name)) {
                    lastGoodUser = name;
                }
                send = decideUser(true);
            } catch (Throwable t) {
                send = new String[] { name }; // whatever went wrong here: Audi's name reaches the cockpit
            }
            if (send != null) {
                send(send[0]); // outside the catch: what the connector throws, Audi's caller gets as before
            }
        }

        /** Audi sends its call states for this phone. */
        public synchronized void audiStates(Object list) {
            audiStates = list;
            haveStates = true;
            if (!shown) {
                out.states(list);
            }
        }

        /** Audi sends its call infos for this phone. */
        public synchronized void audiInfos(Object list) {
            audiInfos = list;
            haveInfos = true;
            if (!shown) {
                out.infos(list);
            }
        }

        /** Audi sends its extended call options alone. */
        public synchronized void audiExt(Object list) {
            audiExt = list;
            if (!shown) {
                out.ext(list);
            }
        }

        /** Audi sends its extended call options with the audio sinks (the third part of a full update). */
        public synchronized void audiAllExt(Object list, Object sink, Object sinks) {
            audiExt = list;
            audiSink = sink;
            audiSinks = sinks;
            if (!shown) {
                out.allExt(list, sink, sinks);
            }
        }

        /** Audi changes the audio sink; remembered for our own full updates and passed on. */
        public synchronized void audiSink(Object sink) {
            audiSink = sink;
            out.sink(sink);
        }

        public synchronized void audiSinks(Object sinks) {
            audiSinks = sinks;
            out.sinks(sinks);
        }

        /** Audi sends the phone's signal quality. */
        public synchronized void audiSignal(Object quality) {
            audiSignal = quality;
            haveSignal = true;
            if (!networkHeld) {
                out.signal(quality);
            }
        }

        /** Audi sends the phone's registration state. */
        public synchronized void audiRegistration(Object state, Object network, Object data) {
            audiRegistration = new Object[] { state, network, data };
            if (!networkHeld) {
                out.registration(state, network, data);
            }
        }

        /** Audi sends the phone's network and service provider. */
        public synchronized void audiProvider(Object network, Object service) {
            audiProvider = new Object[] { network, service };
            if (!networkHeld) {
                out.provider(network, service);
            }
        }

        /**
         * The status bar's values while CarPlay runs (tel25). hold: this phone is the one the cockpit
         * is kept on. True if a job is due (send() or release()): decided here, under the slot's
         * lock, so Audi's own values are held back from this moment on.
         */
        synchronized boolean networkDue(boolean hold, CarPlayNetwork.State state) {
            if (hold) {
                networkHeld = true;
                return state != null && !state.key().equals(sentNetwork);
            }
            return networkHeld;
        }

        /** Sends CarPlay's values (hold) or Audi's last ones again (not held). */
        synchronized void network(boolean hold, CarPlayNetwork.State state) {
            if (hold && state != null) {
                if (state.key().equals(sentNetwork)) {
                    return;
                }
                sentNetwork = state.key();
                out.signal(out.signalOf(state.percents()));
                int reg = state.bapRegistration();
                if (reg != CarPlayNetwork.KEEP) {
                    Object[] r = out.registrationOf(reg);
                    out.registration(r[0], r[1], r[2]);
                }
                Object[] p = out.providerOf(state.bapOperator());
                out.provider(p[0], p[1]);
                note("network: " + label + " shows carplay's " + state.describe());
            } else if (!hold && networkHeld) {
                networkHeld = false;
                sentNetwork = null;
                if (haveSignal) {
                    out.signal(audiSignal);
                }
                if (audiRegistration != null) {
                    out.registration(audiRegistration[0], audiRegistration[1], audiRegistration[2]);
                }
                if (audiProvider != null) {
                    out.provider(audiProvider[0], audiProvider[1]);
                }
                note("network: " + label + " has audi's signal, registration and provider again");
            }
        }

        /** After every decision of the gate (the phone may be held or let go now). Never throws. */
        public synchronized void gateMoved() {
            try {
                String[] send = decideUser(false);
                if (send != null) {
                    send(send[0]);
                }
            } catch (Throwable t) {
            }
        }

        /**
         * While the phone is held and Audi's name is empty, the cockpit keeps the last name. Not held:
         * Audi's name, every time Audi sends one (fromAudi), and once when the hold ends.
         * Returns {name} to send, or null for nothing.
         */
        private String[] decideUser(boolean fromAudi) {
            if (!haveUser) {
                return null;
            }
            boolean held = enabled && heldAsPhone() && !filled(audiUser) && lastGoodUser != null;
            String want = held ? lastGoodUser : audiUser;
            if (held != userHeld) {
                userHeld = held;
                note(label + ": " + (held ? "cockpit keeps the phone's name (" + lastGoodUser.length() + " chars)"
                        : "phone's name is audi's again"));
            }
            if ((!held && fromAudi) || !haveSent || !same(want, sentUser)) {
                return new String[] { want };
            }
            return null;
        }

        private void send(String name) {
            out.user(name);
            sentUser = name;
            haveSent = true;
        }

        synchronized boolean heldAsPhone() {
            return gate != null && gate.heldAsPhone();
        }

        /** CarPlay's calls go to the cockpit as one full update, in Audi's order. */
        synchronized void show(Entry[] calls) {
            int n = calls.length;
            int[] states = new int[n];
            boolean[] accept = new boolean[n];
            String[] names = new String[n];
            String[] numbers = new String[n];
            for (int i = 0; i < n; i++) {
                states[i] = calls[i].bapState;
                accept[i] = calls[i].bapState == RINGING_WAITING;
                names[i] = filled(calls[i].name) ? calls[i].name : calls[i].number;
                numbers[i] = calls[i].number;
            }
            shown = true;
            out.states(out.callStates(states, accept));
            out.infos(out.callInfos(names, numbers));
            out.allExt(out.callExt(n), sink(), sinks());
        }

        /** Audi's own lists again (empty ones if Audi never sent any), as one full update. */
        synchronized void restore() {
            shown = false;
            out.states(haveStates ? audiStates : out.none());
            out.infos(haveInfos ? audiInfos : out.none());
            out.allExt(audiExt, sink(), sinks()); // no options: the connector takes its empty ones
        }

        private Object sink() {
            return audiSink != null ? audiSink : out.noSink();
        }

        private Object sinks() {
            return audiSinks != null ? audiSinks : out.noSinks();
        }

        String label() {
            return label;
        }
    }

    /** Runs a job on Audi's phone thread; false: it could not, the job runs where it is. */
    public interface Runner {
        boolean run(Runnable job);
    }

    /**
     * Set by CarPlayCallList once it knows Audi's call stack manager. The facades' cockpit connectors
     * are not made for two threads (AppConnectorPhone2.updateCallsStates2 starts a group
     * synchronisation, unsynchronised), and Audi calls them from its phone thread only.
     */
    static volatile Runner runner;

    /** BAP call states (Audi's CallState). */
    static final int RINGING_WAITING = 1;
    static final int ACTIVE = 2;
    static final int DIALING = 3;
    static final int ON_HOLD = 5;
    /** As many calls as Audi's lists carry. */
    static final int MAX_CALLS = 7;

    /** One CarPlay call as the cockpit shall see it. */
    static final class Entry {
        final String id;
        final int bapState;
        final String name;
        final String number;

        Entry(String id, int bapState, String name, String number) {
            this.id = id;
            this.bapState = bapState;
            this.name = name;
            this.number = number;
        }
    }

    private static final List SLOTS = new ArrayList();
    private static Slot shownOn;
    private static String shownKey;
    private static boolean shownRinging;
    private static String refusedKey;

    private CarPlayKombiCall() {
    }

    /** A facade's slot; called once per facade when Audi builds it. Never throws. */
    public static synchronized Slot slot(String label, CarPlayPhoneGate gate, Out out) {
        Slot s = new Slot(label, gate, out);
        SLOTS.add(s);
        return s;
    }

    /**
     * CarPlay's calls for the cockpit, in CarPlay's order; never null. An incoming call that is still
     * connecting rings only if no call is active or held (a second call waiting is CarPlay's business
     * for now); ended calls are left out.
     */
    static Entry[] pick(CallStateChanged[] calls) {
        boolean busy = false;
        for (int i = 0; calls != null && i < calls.length; i++) {
            if (calls[i] != null && (calls[i].getStatus() == CP_ACTIVE || calls[i].getStatus() == CP_HOLDING)) {
                busy = true;
            }
        }
        List list = new ArrayList();
        for (int i = 0; calls != null && i < calls.length && list.size() < MAX_CALLS; i++) {
            CallStateChanged c = calls[i];
            if (c == null) {
                continue;
            }
            int state;
            if (c.getStatus() == CP_ACTIVE) {
                state = ACTIVE;
            } else if (c.getStatus() == CP_HOLDING) {
                state = ON_HOLD;
            } else if (c.getStatus() == CP_CONNECTING && c.getDirection() == INCOMING) {
                if (busy) {
                    continue;
                }
                state = RINGING_WAITING;
            } else if (c.getStatus() == CP_CONNECTING) {
                state = DIALING;
            } else {
                continue;
            }
            list.add(new Entry(text(c.getUniqueCallID()), state, text(c.getCallerName()), text(c.getPhoneNumber())));
        }
        return (Entry[]) list.toArray(new Entry[list.size()]);
    }

    /**
     * CarPlayCallFeeder's tick (tel25): the held phone shows CarPlay's signal, registration and
     * operator; when CarPlay ends or the phone is let go, Audi's last values go out again. Never throws.
     */
    static void updateNetwork(boolean carplay) {
        try {
            final CarPlayNetwork.State state = carplay && enabled ? CarPlayNetwork.current() : null;
            Slot[] all;
            synchronized (CarPlayKombiCall.class) {
                all = (Slot[]) SLOTS.toArray(new Slot[SLOTS.size()]);
            }
            for (int i = 0; i < all.length; i++) {
                final Slot s = all[i];
                final boolean hold = carplay && enabled && s.heldAsPhone();
                if (s.networkDue(hold, state)) {
                    onAudisThread(new Runnable() {
                        public void run() {
                            try {
                                s.network(hold, state);
                            } catch (Throwable t) {
                                note("network (sending): " + t);
                            }
                        }
                    });
                }
            }
        } catch (Throwable t) {
            note("network: " + t);
        }
    }

    /** The call that rings in this list, or null. */
    static Entry ringing(Entry[] calls) {
        for (int i = 0; calls != null && i < calls.length; i++) {
            if (calls[i].bapState == RINGING_WAITING) {
                return calls[i];
            }
        }
        return null;
    }

    /**
     * CarPlayCallFeeder, at every CarPlay call update and every tick: calls is pick's answer (null or
     * empty: no calls), carplay whether CarPlay is the active device. Returns true while the cluster
     * has been told of a ringing call, so the feeder keeps that call out of the phone tab. Never throws.
     */
    static synchronized boolean update(boolean carplay, Entry[] calls) {
        try {
            final Entry[] now = carplay && enabled && calls != null ? calls : new Entry[0];
            if (now.length == 0) {
                refusedKey = null;
                if (shownOn != null) {
                    final Slot s = shownOn;
                    shownOn = null;
                    shownKey = null;
                    shownRinging = false;
                    onAudisThread(new Runnable() {
                        public void run() {
                            try {
                                s.restore();
                                note("kombi call: no carplay call any more, " + s.label() + " has audi's call lists again");
                            } catch (Throwable t) {
                                note("kombi call (sending audi's lists): " + t);
                            }
                        }
                    });
                }
                return false;
            }
            String key = key(now);
            if (shownOn != null && key.equals(shownKey)) {
                return shownRinging;
            }
            if (shownOn == null && key.equals(refusedKey)) {
                return false; // already decided for these calls
            }
            if (shownOn == null && new File(offFile).exists()) {
                refusedKey = key;
                note("kombi call: a carplay call, " + offFile + " exists, the cluster is not told");
                return false;
            }
            Slot found = shownOn;
            for (int i = 0; found == null && i < SLOTS.size(); i++) {
                Slot c = (Slot) SLOTS.get(i);
                if (c.heldAsPhone()) {
                    found = c;
                }
            }
            final Slot s = found;
            if (s == null) {
                refusedKey = key;
                note("kombi call: a carplay call, but the cockpit is kept on no phone (" + SLOTS.size()
                        + " phones), the cluster is not told");
                return false;
            }
            shownOn = s;
            shownKey = key;
            shownRinging = ringing(now) != null;
            final String what = describe(now);
            onAudisThread(new Runnable() {
                public void run() {
                    try {
                        s.show(now);
                        note("kombi call: sent to " + s.label() + ": " + what);
                    } catch (Throwable t) {
                        note("kombi call (sending the calls): " + t);
                    }
                }
            });
            return shownRinging;
        } catch (Throwable t) {
            note("kombi call: " + t);
            return false;
        }
    }

    /** Everything that reaches the cockpit, to tell a change from a repetition. Never logged. */
    private static String key(Entry[] calls) {
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < calls.length; i++) {
            b.append(calls[i].bapState).append('\u0001').append(calls[i].id).append('\u0001').append(calls[i].name)
                    .append('\u0001').append(calls[i].number).append('\u0002');
        }
        return b.toString();
    }

    /** For the log: states and lengths only. */
    static String describe(Entry[] calls) {
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < calls.length; i++) {
            Entry c = calls[i];
            boolean named = filled(c.name) && !c.name.equals(c.number);
            b.append(i == 0 ? "" : ", ").append(stateName(c.bapState)).append(" (").append(named ? "name " + c.name.length() + " chars" : "no name")
                    .append(", number ").append(c.number.length()).append(" chars)");
        }
        return b.toString();
    }

    static String stateName(int bapState) {
        switch (bapState) {
            case RINGING_WAITING: return "ringing";
            case ACTIVE: return "active";
            case DIALING: return "dialing";
            case ON_HOLD: return "on hold";
            default: return "state " + bapState;
        }
    }

    private static void onAudisThread(Runnable job) {
        boolean queued = false;
        try {
            Runner r = runner;
            queued = r != null && r.run(job);
        } catch (Throwable t) {
        }
        if (!queued) {
            job.run();
        }
    }

    static boolean filled(String s) {
        return s != null && s.length() > 0;
    }

    private static boolean same(String a, String b) {
        return a == null ? b == null : a.equals(b);
    }

    private static String text(String s) {
        return s == null ? "" : s;
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
