package org.dsi.ifc.carplay2;

/**
 * One entry of CarPlay's application state (1 phone, 2 navigation, 3 speech)
 * as the phone and the head unit exchange it.
 *
 * Navigation is left out for the head unit, so the cockpit keeps the map
 * instead of switching to the compass when the phone starts a route. That is
 * the idea of LawPaul's MH2p_NavCompassIgnore, whose class hid all three.
 * Phone and speech have to pass: a long press on the steering wheel's voice
 * key marks the phone's speech as active, and only the phone's own "speech
 * is over" clears it. Without that "External SDS" stayed in the media tab
 * after Siri until the MMI restarted.
 *
 * CC BY-NC-SA 4.0, changed from LawPaul's MH2p_NavCompassIgnore.
 * Java 1.4 source level.
 */
public class AppState {

    private static final int NAVIGATION = 2;

    public int appStateID;
    public int owner;
    public int speechMode;

    public AppState() {
    }

    public AppState(int appStateID, int owner, int speechMode) {
        this.appStateID = appStateID;
        this.owner = owner;
        this.speechMode = speechMode;
    }

    public int getAppStateID() {
        return appStateID == NAVIGATION ? 0 : appStateID;
    }

    public int getOwner() {
        return appStateID == NAVIGATION ? 0 : owner;
    }

    public int getSpeechMode() {
        return speechMode;
    }

    public String toString() {
        return "AppState(appStateID=" + appStateID + ",owner=" + owner + ",speechMode=" + speechMode + ")";
    }
}
