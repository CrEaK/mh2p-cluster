/*
 * CarPlayCallFeeder - CarPlay calls in the cockpit, stage 2 (tel7): writes the calls CarPlay reports
 * into the MMI's call models, so the cockpit's phone tab shows them like a Bluetooth call.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why: see CarPlayCallScreen. The models are the ones Audi's CallScreenModelHandler and
 * RevoCallModelUpdater write for a Bluetooth call (PhoneModelBank, P2711): CALL_STATE_CHOICE 301032,
 * and for the single call type 301397, name 301264, number 301265, number type 301267, picture 301263,
 * duration 301268, status 301266, HD voice 301411. They exist once for MMI and cockpit together.
 *
 * How. CarPlayPhoneProbe hands every CarPlay call update to this class (CallSink). A daemon thread
 * looks twice a second: while CarPlay is the active smartphone device (ACTIVATED_ASI_DEVICE_TYPE_CHOICE
 * 301401 is 1) it writes CarPlayCallScreen's view into the models whenever it changes, in one model
 * group as Audi does (ModelGroup.flush posts one update event). It writes nothing until CarPlay reports
 * a call. When the call is over or CarPlay ends, it writes "idle" once and stops writing, so Audi's
 * own Bluetooth handling has the models again. Names and numbers go to the models only; the log gets
 * states and lengths. Any failure is logged and skipped.
 *
 * tel8 (A6, 01.12.2026) nudged the cockpit's state machine after each call; that did not help and
 * is gone: the note after a call came from the call-list popup, which Audi's steering-wheel key
 * handler opens on the same key press that CarPlay uses to answer or hang up (see the shadowed
 * de.audi.app.phone.revo.mfl.MflTelephoneKeyHandler).
 *
 * Timing (tel10). tel9 (A6, 01.12.2026) wrote nothing in time: the feeder's thread ran at
 * MIN_PRIORITY, and shortly after boot and while CarPlay comes up the MMI is busy enough that IBM J9 on
 * QNX did not run it for more than 20 s (the probe's MIN_PRIORITY thread was late by the same amount;
 * the log no longer blocks since tel9, so it was not the log). Now the models are written right away
 * in the CarPlay call callback, on the thread that delivers it (setValue and one queued model update
 * event, as Audi's own phone components do on theirs); the feeder's thread runs at NORM_PRIORITY and
 * only advances the duration once a second and ends the "Wird beendet..." view.
 *
 * Diagnosis: the feeder also writes the real values of the models the cockpit's guards read
 * (MODELS_TO_WATCH) into the log whenever one of them changes.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.atip.hmi.HMIService;
import de.audi.atip.hmi.model.AbstractModelBank;
import de.audi.atip.hmi.model.HMIResourceLocator;
import de.audi.atip.hmi.model.ModelGroup;
import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.atip.hmi.modelaccess.HMIModelApp;
import de.audi.atip.hmi.modelaccess.LabelModelApp;
import de.audi.atip.hmi.modelaccess.ResourceLocatorModelApp;
import de.audi.atip.interapp.terminalmode.CallStateChanged;
import de.audi.atip.interapp.terminalmode.ITerminalModeAudioService;
import de.audi.atip.interapp.terminalmode.ITerminalModeUpdateService;
import org.dsi.ifc.carplay.DSICarplay;

public final class CarPlayCallFeeder implements CarPlayPhoneProbe.CallSink, Runnable {
    static final int ASI_DEVICE_TYPE = 301401;
    static final int CALL_STATE_CHOICE = 301032;
    static final int SINGLE_CALL_TYPE = 301397;
    static final int SINGLE_CALL_NAME = 301264;
    static final int SINGLE_CALL_NUMBER = 301265;
    static final int SINGLE_CALL_NUMBER_TYPE = 301267;
    static final int SINGLE_CALL_PICTURE = 301263;
    static final int SINGLE_CALL_DURATION = 301268;
    static final int SINGLE_CALL_STATUS = 301266;
    static final int SINGLE_CALL_HD_VOICE = 301411;
    /** MIC_MUTE_STATE_CHOICE: 1 muted, 0 not muted (see CarPlayMute). */
    static final int MIC_MUTE = 300975;
    /** LATEST_CALL_OPERATION_CHOICE: the cockpit goes to the phone tab on 1 or 2 (see CarPlayLatestOp). */
    static final int LATEST_CALL_OPERATION = 4741;

    static final long TICK_MS = 500L;
    /** How long after a CarPlay call the steering-wheel key still belongs to CarPlay. */
    static final long TEL_KEY_WINDOW_MS = 3000L;
    /**
     * Models the cockpit's guards read (P2711): phone and connectivity ASI device type, power state,
     * DSI lock state, foreground and background device available, confidential mode, call state;
     * since tel18 the microphone's mute state and its gray-out (301431); since tel22 the latest call
     * operation (4741).
     */
    static final int[] MODELS_TO_WATCH = { 301401, 2500509, 301014, 300954, 301400, 301388, 301348, 301032, 300975, 301431, 4741 };

    /** Off: nothing is written (for the settings switch later). */
    public static volatile boolean enabled = true;

    private static CarPlayCallFeeder instance;

    private final CarPlayCallScreen screen = new CarPlayCallScreen();
    private CarPlayCallScreen.View written;
    private String lastLog;
    private volatile boolean carplayNow;
    private volatile boolean callShown;
    /** CarPlay's calls as the instrument cluster shall see them (CarPlayKombiCall.pick), or null. */
    private volatile CarPlayKombiCall.Entry[] kombiCalls;
    /** The cluster was told of a ringing call at the last tick (tick's own, under its lock). */
    private boolean ringAtCluster;
    /** tel25: listens to CarPlay's telephony state (signal, registration, operator). */
    static final CarPlayTelephonyWatch TELEPHONY_WATCH = new CarPlayTelephonyWatch();
    /** tel24: tells the cockpit "ringtone not muted" again once the CarPlay call no longer rings. */
    private volatile Runnable ringtoneMuteReset;
    private String lastModels;

    private CarPlayCallFeeder() {
    }

    /** Called once from AndroidAuto2Subsystem; never throws. */
    public static synchronized void start() {
        if (instance != null) {
            return;
        }
        try {
            instance = new CarPlayCallFeeder();
            CarPlayPhoneProbe.callSink = instance;
            Thread t = new Thread(instance, "CarPlayCallFeeder");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            CarPlayPhoneProbe.note("call feeder not started: " + t);
        }
    }

    public void calls(CallStateChanged[] calls) {
        CarPlayCallScreen.Call[] list = new CarPlayCallScreen.Call[calls == null ? 0 : calls.length];
        for (int i = 0; i < list.length; i++) {
            CallStateChanged c = calls[i];
            if (c != null) {
                list[i] = new CarPlayCallScreen.Call(c.getUniqueCallID(), c.getStatus(), c.getCallerName(), c.getPhoneNumber());
            }
        }
        screen.update(list, System.currentTimeMillis());
        try {
            kombiCalls = CarPlayKombiCall.pick(calls);
        } catch (Throwable t) {
            kombiCalls = null;
        }
        try {
            tick(false);
        } catch (Throwable t) {
            CarPlayPhoneProbe.note("call feeder (callback): " + t);
        }
    }

    public void run() {
        CarPlayPhoneProbe.note("call feeder started");
        while (true) {
            try {
                Thread.sleep(TICK_MS);
            } catch (InterruptedException e) {
                return;
            }
            try {
                tick(true);
            } catch (Throwable t) {
                CarPlayPhoneProbe.note("call feeder: " + t);
            }
        }
    }

    /** Writes the current view if it changed. Called from the timer and from the CarPlay callback. */
    private synchronized void tick(boolean fromTimer) {
        HMIService hmi = AbstractModelBank.getHMIservice();
        if (hmi == null) {
            return;
        }
        Object asiModel = hmi.getModel(0, ASI_DEVICE_TYPE);
        if (!(asiModel instanceof ChoiceModelApp)) {
            return; // the MMI's models are not there yet (seen right after boot)
        }
        ChoiceModelApp asi = (ChoiceModelApp) asiModel;
        boolean carplay = enabled && asi.getValue() == 1;
        carplayNow = carplay;
        // tel19: CarPlay's calls go to the instrument cluster as calls of the held phone
        if (!carplay) {
            kombiCalls = null; // CarPlay is gone: its last report is no longer true
        }
        boolean ringsAtCluster = CarPlayKombiCall.update(carplay, kombiCalls);
        // tel25: the iPhone's signal, registration and operator for the cockpit's status bar
        if (fromTimer) {
            if (carplay) {
                TELEPHONY_WATCH.maybeSubscribe(System.currentTimeMillis());
            } else {
                TELEPHONY_WATCH.forget("carplay ended");
                if (CarPlayNetwork.current() != null) {
                    CarPlayNetwork.clear();
                }
            }
            CarPlayKombiCall.updateNetwork(carplay);
        }
        if (ringsAtCluster && !ringAtCluster) {
            // the call-list popup would lie under or over the cluster's call popup; closing it when the
            // ringing begins left the map with the call popup on the A6 (tel20)
            CarPlayCallList.closePopupForCall();
        }
        ringAtCluster = ringsAtCluster;
        Runnable reset = ringtoneMuteReset;
        if (reset != null && CarPlayKombiCall.ringing(kombiCalls) == null) {
            ringtoneMuteReset = null;
            try {
                reset.run();
                log("ringtone mute: the carplay call no longer rings, cockpit told not muted");
            } catch (Throwable t) {
                log("ringtone mute (reset): " + t);
            }
        }
        long now = System.currentTimeMillis();
        if (fromTimer) {
            watchModels(hmi);
            CarPlayCallList.poll(carplay); // stage 4: the iPhone's recents for the cockpit's call list
        }
        CarPlayCallScreen.View view = carplay ? screen.view(now) : null;
        if (ringsAtCluster) {
            // tel21: the cluster's popup shows the ringing call; the phone tab stays as it is until the
            // call is accepted, as with a Bluetooth call (tel20 showed it in the tab and in the popup)
            view = null;
        }
        boolean shown = view != null && view.uiState != CarPlayCallScreen.UI_IDLE;
        callShown = shown;
        // tel22: after an accept or a dial from the cockpit, the cockpit goes to the phone tab
        CarPlayLatestOp.poll(callsNow(kombiCalls), LATEST_OP, now);
        if (fromTimer) {
            // mute (tel18): the cockpit's microphone model follows the iPhone. Timer only: it reads a
            // file, and the callback runs on the thread that delivers CarPlay's call updates.
            CarPlayMute.poll(shown, MIC, now);
        }
        if (view == null || view.uiState == CarPlayCallScreen.UI_IDLE) {
            // nothing to show: clear once what we wrote, then leave the models to Audi
            if (written != null && written.uiState != CarPlayCallScreen.UI_IDLE) {
                write(hmi, idle());
                log(carplay ? "cockpit call: idle" : "cockpit call: idle (carplay ended)");
            }
            written = null;
            return;
        }
        if (written == null) {
            // a call begins: the call-list popup would hide it (it has no trigger for the call state)
            CarPlayCallList.closePopupForCall();
        }
        if (!view.sameAs(written)) {
            write(hmi, view);
            String line = "cockpit call: " + view.describe();
            String key = line.substring(0, line.lastIndexOf(" duration "));
            if (!key.equals(lastLog)) {
                lastLog = key;
                log(line);
            }
        }
        written = view;
    }

    /**
     * True while CarPlay runs and a CarPlay call is going on or ended at most TEL_KEY_WINDOW_MS ago.
     * Asked by the shadowed MflTelephoneKeyHandler on Audi's phone thread; never throws, never blocks.
     */
    public static boolean telKeyBelongsToCarPlay() {
        try {
            CarPlayCallFeeder f = instance;
            if (f == null || !enabled || !f.screen.callNowOrWithin(System.currentTimeMillis(), TEL_KEY_WINDOW_MS)) {
                return false;
            }
            HMIService hmi = AbstractModelBank.getHMIservice();
            Object asi = hmi == null ? null : hmi.getModel(0, ASI_DEVICE_TYPE);
            return asi instanceof ChoiceModelApp ? ((ChoiceModelApp) asi).getValue() == 1 : f.carplayNow;
        } catch (Throwable t) {
            return false;
        }
    }

    /**
     * "Anruf beenden" in the cockpit (shadowed HangupSingleCallButtonListener, on Audi's thread): if
     * CarPlay runs and the cockpit shows a CarPlay call, ends it (CarPlayCallEnder) and returns true.
     * Never throws, never blocks.
     */
    public static boolean endCarPlayCallFromCockpit() {
        try {
            CarPlayCallFeeder f = instance;
            if (f == null || !enabled || !carPlayActive()) {
                return false;
            }
            return CarPlayCallEnder.endShownCall(f.screen, REAL_ACTIONS);
        } catch (Throwable t) {
            log("end call from cockpit: " + t);
            return false;
        }
    }

    /**
     * "Mikrofon stumm" in the cockpit (shadowed MicMuteStateChoiceListener, on Audi's thread): if
     * CarPlay runs and the cockpit shows a CarPlay call, the wish goes to the iPhone (CarPlayMute) and
     * this returns true. shownValue: the model's value when the entry was pressed. Never throws.
     */
    public static boolean muteCarPlayCallFromCockpit(int shownValue) {
        try {
            CarPlayCallFeeder f = instance;
            if (f == null || !enabled || !f.callShown || !carPlayActive()) {
                return false;
            }
            return CarPlayMute.pressed(shownValue, true, MIC, System.currentTimeMillis());
        } catch (Throwable t) {
            log("mute from cockpit: " + t);
            return false;
        }
    }

    /**
     * "Anruf annehmen" in the instrument cluster's call popup (shadowed BapCommandAcceptCall, on Audi's
     * thread): if CarPlay runs and a CarPlay call rings, it is accepted through CarPlay and this
     * returns true. who names the cockpit phone the command came for. Never throws, never blocks.
     */
    public static boolean acceptCarPlayCallFromKombi(String who) {
        try {
            CarPlayCallFeeder f = instance;
            CarPlayKombiCall.Entry ringing = f == null ? null : CarPlayKombiCall.ringing(f.kombiCalls);
            if (f == null || !enabled || ringing == null || !carPlayActive()) {
                return false;
            }
            boolean accepted = CarPlayCallAccepter.accept(f.screen, REAL_ACCEPT, ringing.id, who);
            if (accepted) {
                CarPlayLatestOp.accepted(System.currentTimeMillis());
            }
            return accepted;
        } catch (Throwable t) {
            log("accept call from the cluster: " + t);
            return false;
        }
    }

    /**
     * "Anruf ablehnen" (or a hang-up) from the instrument cluster (shadowed BapCommandHangupCall, on
     * Audi's thread): if CarPlay runs and the cockpit shows a CarPlay call, it is ended or declined
     * through CarPlay and this returns true. Never throws, never blocks.
     */
    public static boolean endCarPlayCallFromKombi(String who) {
        try {
            CarPlayCallFeeder f = instance;
            if (f == null || !enabled || !carPlayActive() || f.screen.shownCall() == null) {
                return false;
            }
            log("end call from the cluster (" + who + ")");
            return CarPlayCallEnder.endShownCall(f.screen, REAL_ACTIONS);
        } catch (Throwable t) {
            log("end call from the cluster: " + t);
            return false;
        }
    }

    /**
     * "Stumm schalten" in the instrument cluster's call popup (shadowed BapCommandRingtoneMute, on
     * Audi's thread): if CarPlay runs and a CarPlay call rings, its ringtone is silenced with Audi's
     * own CarPlay path (ITerminalModeAudioService.muteIncomingCarPlayRingtone, as Audi's volume knob
     * does) and this returns true; reset runs when the call no longer rings. Never throws.
     */
    public static boolean muteCarPlayRingtoneFromKombi(Runnable reset) {
        try {
            CarPlayCallFeeder f = instance;
            if (f == null || !enabled || CarPlayKombiCall.ringing(f.kombiCalls) == null || !carPlayActive()) {
                return false;
            }
            Object s = CarPlayPhoneProbe.firstService("de.audi.atip.interapp.terminalmode.ITerminalModeAudioService");
            if (!(s instanceof ITerminalModeAudioService)) {
                log("ringtone mute: a carplay call rings, but audi's terminal-mode audio service was not found, left to audi");
                return false;
            }
            ((ITerminalModeAudioService) s).muteIncomingCarPlayRingtone();
            f.ringtoneMuteReset = reset;
            log("ringtone mute: carplay call rings, muteIncomingCarPlayRingtone (audi's path, as the volume knob), cockpit told muted");
            return true;
        } catch (Throwable t) {
            log("ringtone mute: " + t);
            return false;
        }
    }

    static final CarPlayCallAccepter.Actions REAL_ACCEPT = new CarPlayCallAccepter.Actions() {
        public boolean requestAcceptCall(int acceptAction, String callId) {
            Object dsi = CarPlayPhoneProbe.dsiService("org.dsi.ifc.carplay.DSICarplay", 0);
            if (!(dsi instanceof DSICarplay)) {
                return false;
            }
            ((DSICarplay) dsi).requestAcceptCall(acceptAction, callId);
            return true;
        }

        public boolean pressButton(int button) {
            Object dsi = CarPlayPhoneProbe.dsiService("org.dsi.ifc.carplay.DSICarplay", 0);
            if (!(dsi instanceof DSICarplay)) {
                return false;
            }
            // as Audi's CarplayDSILifecycleController: pressed (0), then released (1)
            ((DSICarplay) dsi).postButtonEvent(button, 0);
            ((DSICarplay) dsi).postButtonEvent(button, 1);
            return true;
        }
    };

    /** The cockpit's microphone model, written in a model group as Audi's MicMuteStateModelHandler does. */
    static final CarPlayMute.Mic MIC = new CarPlayMute.Mic() {
        public int get() {
            HMIService hmi = AbstractModelBank.getHMIservice();
            Object m = hmi == null ? null : hmi.getModel(0, MIC_MUTE);
            return m instanceof ChoiceModelApp ? ((ChoiceModelApp) m).getValue() : -1;
        }

        public void set(int value) {
            HMIService hmi = AbstractModelBank.getHMIservice();
            Object m = hmi == null ? null : hmi.getModel(0, MIC_MUTE);
            if (m instanceof ChoiceModelApp) {
                ChoiceModelApp choice = (ChoiceModelApp) m;
                ModelGroup group = new ModelGroup();
                group.add(choice);
                choice.setValue(value);
                group.flush();
                group.removeAll();
            }
        }
    };

    /** CarPlay is the active smartphone device (301401 == 1), read live. */
    static boolean carPlayActive() {
        HMIService hmi = AbstractModelBank.getHMIservice();
        Object asi = hmi == null ? null : hmi.getModel(0, ASI_DEVICE_TYPE);
        return asi instanceof ChoiceModelApp && ((ChoiceModelApp) asi).getValue() == 1;
    }

    /** The real actions: the CarPlay DSI and Audi's terminal-mode service, both from OSGi. */
    static final CarPlayCallEnder.Actions REAL_ACTIONS = new CarPlayCallEnder.Actions() {
        public boolean requestEndCall(int endAction, String callId) {
            // DSI instance 0, as Audi's CarplayDSILifecycleController
            Object dsi = CarPlayPhoneProbe.dsiService("org.dsi.ifc.carplay.DSICarplay", 0);
            if (!(dsi instanceof DSICarplay)) {
                return false;
            }
            ((DSICarplay) dsi).requestEndCall(endAction, callId);
            return true;
        }

        public boolean endCallViaTM() {
            Object tm = CarPlayPhoneProbe.firstService("de.audi.atip.interapp.terminalmode.ITerminalModeUpdateService");
            if (!(tm instanceof ITerminalModeUpdateService)) {
                return false;
            }
            ((ITerminalModeUpdateService) tm).endCallViaTM();
            return true;
        }
    };

    /** The shadowed MflTelephoneKeyHandler kept a key press for CarPlay (no call-list popup). */
    public static void telKeyKeptForCarPlay() {
        boolean accepts = false;
        try {
            CarPlayCallFeeder f = instance;
            accepts = f != null && CarPlayKombiCall.ringing(f.kombiCalls) != null;
            if (accepts) {
                // the key answers the ringing call (Audi's terminal-mode path): accepted from the cockpit
                CarPlayLatestOp.accepted(System.currentTimeMillis());
            }
        } catch (Throwable t) {
        }
        log("tel key: kept for the carplay call" + (accepts ? " (it rings: accepted from the cockpit)" : "")
                + ", no call-list popup in the cockpit");
    }

    /** CarPlay's calls as CarPlayLatestOp.poll wants them. */
    static int callsNow(CarPlayKombiCall.Entry[] calls) {
        int now = CarPlayLatestOp.CALLS_NONE;
        for (int i = 0; calls != null && i < calls.length; i++) {
            int s = calls[i].bapState;
            if (s == CarPlayKombiCall.ACTIVE || s == CarPlayKombiCall.ON_HOLD) {
                return CarPlayLatestOp.CALLS_ACTIVE;
            }
            if (s == CarPlayKombiCall.DIALING) {
                now = CarPlayLatestOp.CALLS_DIALING;
            } else if (s == CarPlayKombiCall.RINGING_WAITING && now == CarPlayLatestOp.CALLS_NONE) {
                now = CarPlayLatestOp.CALLS_RINGING;
            }
        }
        return now;
    }

    /** Audi's model 4741, written as Audi's LatestCallOperationChoiceHander writes it. */
    static final CarPlayLatestOp.Model LATEST_OP = new CarPlayLatestOp.Model() {
        public int get() {
            HMIService hmi = AbstractModelBank.getHMIservice();
            Object m = hmi == null ? null : hmi.getModel(0, LATEST_CALL_OPERATION);
            return m instanceof ChoiceModelApp ? ((ChoiceModelApp) m).getValue() : -1;
        }

        public void set(int value, boolean force) {
            HMIService hmi = AbstractModelBank.getHMIservice();
            Object m = hmi == null ? null : hmi.getModel(0, LATEST_CALL_OPERATION);
            if (m instanceof ChoiceModelApp) {
                ChoiceModelApp choice = (ChoiceModelApp) m;
                if (force) {
                    choice.forceUpdate(true);
                    choice.setValue(value);
                    choice.forceUpdate(false);
                } else {
                    choice.setValue(value);
                }
            }
        }
    };

    /** Writes the guard models' real values when one of them changed. */
    private void watchModels(HMIService hmi) {
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < MODELS_TO_WATCH.length; i++) {
            Object m = null;
            try {
                m = hmi.getModel(0, MODELS_TO_WATCH[i]);
            } catch (Throwable t) {
            }
            b.append(i == 0 ? "" : " ").append(MODELS_TO_WATCH[i]).append('=')
                    .append(m instanceof ChoiceModelApp ? String.valueOf(((ChoiceModelApp) m).getValue()) : "-");
        }
        String line = b.toString();
        if (!line.equals(lastModels)) {
            lastModels = line;
            log("mmi models: " + line);
        }
    }

    private static CarPlayCallScreen.View idle() {
        CarPlayCallScreen s = new CarPlayCallScreen();
        return s.view(0L);
    }

    private void write(HMIService hmi, CarPlayCallScreen.View v) {
        ChoiceModelApp callState = (ChoiceModelApp) hmi.getModel(0, CALL_STATE_CHOICE);
        ChoiceModelApp callType = (ChoiceModelApp) hmi.getModel(0, SINGLE_CALL_TYPE);
        ResourceLocatorModelApp name = (ResourceLocatorModelApp) hmi.getModel(0, SINGLE_CALL_NAME);
        LabelModelApp number = (LabelModelApp) hmi.getModel(0, SINGLE_CALL_NUMBER);
        ChoiceModelApp numberType = (ChoiceModelApp) hmi.getModel(0, SINGLE_CALL_NUMBER_TYPE);
        ResourceLocatorModelApp picture = (ResourceLocatorModelApp) hmi.getModel(0, SINGLE_CALL_PICTURE);
        LabelModelApp duration = (LabelModelApp) hmi.getModel(0, SINGLE_CALL_DURATION);
        ChoiceModelApp status = (ChoiceModelApp) hmi.getModel(0, SINGLE_CALL_STATUS);
        ChoiceModelApp hdVoice = (ChoiceModelApp) hmi.getModel(0, SINGLE_CALL_HD_VOICE);
        ModelGroup group = new ModelGroup();
        add(group, callState);
        add(group, callType);
        add(group, name);
        add(group, number);
        add(group, numberType);
        add(group, picture);
        add(group, duration);
        add(group, status);
        add(group, hdVoice);
        callType.setValue(0);
        name.setResourceLocator(v.name == null ? new HMIResourceLocator(0) : new HMIResourceLocator(v.name));
        number.setText(v.number);
        numberType.setValue(0);
        picture.setResourceLocator(new HMIResourceLocator(0));
        duration.setText(v.duration);
        status.setValue(v.status);
        hdVoice.setValue(0);
        callState.setValue(v.uiState);
        group.flush();
        group.removeAll();
    }

    private static void add(ModelGroup group, HMIModelApp model) {
        group.add(model);
    }

    private static void log(String line) {
        CarPlayPhoneProbe.note(line);
    }
}
