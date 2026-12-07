/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152:
 * Audi's handler of the cockpit's BAP commands RingToneMute and RingToneUnmute ("Stumm schalten" in
 * the instrument cluster's call popup). Shadowed through the mod's jar on the boot classpath, with
 * its anonymous classes. The class literal is written as Audi's compiler wrote it (class$ with the
 * name).
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), tel24: one call in
 * muteRingtone. If CarPlay runs and a CarPlay call rings, CarPlayCallFeeder silences it with Audi's
 * own CarPlay path (ITerminalModeAudioService.muteIncomingCarPlayRingtone, what Audi's volume knob
 * does for a ringing CarPlay call: OnOffVolumeRange.toggleOnOffButton), the cockpit is told
 * "ringtone muted", and Audi's Bluetooth path is left out: it would switch on the ringtone mute of
 * the Bluetooth phone, which Audi resets only with a Bluetooth call. When the CarPlay call no longer
 * rings, CarPlayCallFeeder runs the reset given here (the cockpit is told "not muted" again).
 * Otherwise unchanged.
 */
package de.audi.app.phone.common.bap.global;

import de.audi.app.phone.common.ITelBaseApplication;
import de.audi.app.phone.common.bap.AbstractBapCommandHandler;
import de.audi.app.phone.common.bap.global.BapPropertyRingtoneMuted;
import de.audi.app.phone.common.osgi.ITelServiceReference;
import de.audi.app.phone.common.osgi.ITelServiceTrackerListener;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;
import de.audi.atip.interapp.phone.audio.ITelAudioControl;

public class BapCommandRingtoneMute
extends AbstractBapCommandHandler {
    private BapPropertyRingtoneMuted bapProperty;
    private ITelAudioControl telAudioControl;
    static Class class$de$audi$atip$interapp$phone$audio$ITelAudioControl;

    public BapCommandRingtoneMute(ITelBaseApplication application, BapPropertyRingtoneMuted bapProperty) {
        super(application);
        this.bapProperty = bapProperty;
        this.trackTelAudioControl();
    }

    private void trackTelAudioControl() {
        this.trackService((class$de$audi$atip$interapp$phone$audio$ITelAudioControl == null ? (class$de$audi$atip$interapp$phone$audio$ITelAudioControl = BapCommandRingtoneMute.class$("de.audi.atip.interapp.phone.audio.ITelAudioControl")) : class$de$audi$atip$interapp$phone$audio$ITelAudioControl).getName(), new ITelServiceTrackerListener(){

            public void serviceRemoved(ITelServiceReference reference, final Object service) {
                BapCommandRingtoneMute.this.enqueueInternalJob(new Runnable(){

                    public void run() {
                        if (service == BapCommandRingtoneMute.this.telAudioControl) {
                            BapCommandRingtoneMute.this.setTelAudioControl(null);
                        }
                    }
                });
            }

            public boolean serviceAdded(ITelServiceReference reference, final Object service) {
                if (service instanceof ITelAudioControl) {
                    BapCommandRingtoneMute.this.enqueueInternalJob(new Runnable(){

                        public void run() {
                            BapCommandRingtoneMute.this.setTelAudioControl((ITelAudioControl)service);
                        }
                    });
                    return true;
                }
                return false;
            }
        });
    }

    public ITelAudioControl getTelAudioControl() {
        return this.telAudioControl;
    }

    public void setTelAudioControl(ITelAudioControl telAudioControl) {
        this.telAudioControl = telAudioControl;
    }

    public void muteRingtone() {
        this.bapProperty.commandStarting();
        // CarPlay calls in the cockpit: a ringing CarPlay call is silenced with Audi's CarPlay path.
        if (CarPlayCallFeeder.muteCarPlayRingtoneFromKombi(new Runnable(){

            public void run() {
                BapCommandRingtoneMute.this.bapProperty.setRingtoneMuted(false);
            }
        })) {
            this.bapProperty.setRingtoneMuted(true);
            this.bapProperty.commandFinished();
            return;
        }
        ITelAudioControl telAudioControl = this.getTelAudioControl();
        if (telAudioControl != null) {
            telAudioControl.muteIncomingCallRingtone();
        }
        this.bapProperty.commandFinished();
    }

    public void unmuteRingtone() {
        this.bapProperty.commandStarting();
        ITelAudioControl telAudioControl = this.getTelAudioControl();
        if (telAudioControl != null) {
            telAudioControl.setRingtoneMuteSetting(false);
        }
        this.bapProperty.commandFinished();
    }

    static Class class$(String x0) {
        try {
            return Class.forName(x0);
        }
        catch (ClassNotFoundException x1) {
            throw (NoClassDefFoundError) new NoClassDefFoundError().initCause(x1);
        }
    }
}
