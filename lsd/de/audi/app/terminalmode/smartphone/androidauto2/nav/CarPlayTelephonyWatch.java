/*
 * CarPlayTelephonyWatch - CarPlay calls in the cockpit (tel25): a listener on Audi's CarPlay DSI that
 * subscribes to ATTR_TELEPHONYSTATE and hands each update to CarPlayNetwork. A DSI listener gets
 * only the attributes it subscribed to; Audi's own CarplayDSILifecycleController stays subscribed
 * as before. Every other callback does nothing. tel26: subscribes again until an answer comes.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import org.dsi.ifc.carplay.AppState;
import org.dsi.ifc.carplay.CallState;
import org.dsi.ifc.carplay.DSICarplay;
import org.dsi.ifc.carplay.DSICarplayListener;
import org.dsi.ifc.carplay.DeviceInfo;
import org.dsi.ifc.carplay.PlaybackInfo;
import org.dsi.ifc.carplay.Resource;
import org.dsi.ifc.carplay.TelephonyState;
import org.dsi.ifc.carplay.TrackData;
import org.dsi.ifc.global.ResourceLocator;

final class CarPlayTelephonyWatch implements DSICarplayListener {
    /** Retries while a subscription has no answer: every 5 s for the first tries, then every 30 s. */
    static final long FAST_MS = 5000L, SLOW_MS = 30000L;
    static final int FAST_TRIES = 4;

    private Object subscribedTo;   // the DSI object of the last setNotification, null if none
    private boolean answered;      // a value came since that setNotification
    private int tries;             // setNotification calls without an answer
    private long lastTry = -1000000L;

    /**
     * From the feeder's tick while CarPlay runs. A subscription counts only once a value comes back:
     * dio_manager answers setNotification at once (A6, tel25: same second). Without an answer it is
     * made again, on the same object too, because dio_manager restarts when CarPlay connects again and
     * the new one knows nothing of the old subscription (tel25 in the A6, 04.12.: CarPlay was active at
     * 98 s, dio_manager started anew at 99 s, no value came). Audi subscribes again in the same way
     * whenever its DSI comes back (NotificationProxy.newDSIAvailable). Once answered, the DSI is looked
     * up every 5 s: gone or another object means subscribing again.
     */
    void maybeSubscribe(long now) {
        Object current;
        synchronized (this) {
            long every = subscribedTo == null || answered || tries < FAST_TRIES ? FAST_MS : SLOW_MS;
            if (now - lastTry < every) {
                return;
            }
            lastTry = now;
            current = subscribedTo;
        }
        Object dsi = CarPlayPhoneProbe.dsiService("org.dsi.ifc.carplay.DSICarplay", 0);
        if (dsi == null) {
            forget("carplay's dsi is gone", false); // look again in 5 s, not on every tick
            return;
        }
        synchronized (this) {
            if (answered && dsi == current) {
                return; // alive
            }
        }
        subscribe(dsi);
    }

    /** CarPlay has ended or its DSI is gone: subscribe anew next time. */
    void forget(String why) {
        forget(why, true);
    }

    private void forget(String why, boolean lookAtOnce) {
        synchronized (this) {
            if (subscribedTo == null) {
                return;
            }
            subscribedTo = null;
            answered = false;
            tries = 0;
            if (lookAtOnce) {
                lastTry = -1000000L;
            }
        }
        CarPlayPhoneProbe.note("network: " + why + ", subscribing again next time");
    }

    /** setNotification on dsi (also on the object subscribed before). Never throws; the DSI is called
     *  outside the lock, in case it answers on another thread at once. */
    void subscribe(Object dsi) {
        if (!(dsi instanceof DSICarplay)) {
            return;
        }
        int n;
        synchronized (this) {
            if (dsi != subscribedTo) {
                tries = 0;
            }
            n = ++tries;
            answered = false;
        }
        try {
            ((DSICarplay) dsi).setNotification(new int[] { DSICarplay.ATTR_TELEPHONYSTATE }, this);
            synchronized (this) {
                subscribedTo = dsi;
            }
            CarPlayPhoneProbe.note("network: subscribed to carplay's telephony state" + (n > 1 ? " (try " + n + ", no answer before)" : ""));
        } catch (Throwable t) {
            CarPlayPhoneProbe.note("network: subscribing to carplay's telephony state failed: " + t);
        }
    }

    public void updateTelephonyState(TelephonyState state, int validFlag) {
        try {
            synchronized (this) {
                answered = true;
            }
            if (state != null) {
                CarPlayNetwork.set(state.getSignalStrength(), state.getRegistrationStatus(), state.isAirplaneMode(),
                        state.getMobileOperator());
            }
        } catch (Throwable t) {
            CarPlayPhoneProbe.note("network: " + t);
        }
    }

    public void updateMode(Resource[] resources, AppState[] appStates, int validFlag) { }
    public void responseModeChange(Resource[] resources, AppState[] appStates, int validFlag) { }
    public void requestBTDeactivation(String deviceName, int validFlag) { }
    public void updateDeviceInfo(DeviceInfo info, int validFlag) { }
    public void updateCallState(CallState[] states, int validFlag) { }
    public void updateNowPlayingData(TrackData data, int validFlag) { }
    public void updatePlaybackState(PlaybackInfo info, int validFlag) { }
    public void updatePlayposition(int position, int validFlag) { }
    public void updateCoverArtUrl(ResourceLocator url, int validFlag) { }
    public void updateTextInputState(int state, int validFlag) { }
    public void duckAudio(int duration, double volume) { }
    public void unduckAudio(int duration) { }
    public void oemAppSelected() { }
    public void updateMainAudioType(int type, int sampleRate, int validFlag) { }
    public void updateStreamParameters(int w, int h, int m, int d, int f, int c, int v) { }
    public void launchAppResult(String appId, boolean success) { }
    public void asyncException(int errCode, String msg, int requestType) { }
}
