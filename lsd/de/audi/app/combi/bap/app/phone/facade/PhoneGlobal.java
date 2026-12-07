/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152; every method still
 * forwards to the cockpit modules 0x28 (AppConnectorPhone) and 0x29 (AppConnectorPhone2). Shadowed
 * through the mod's jar on the boot classpath. Java 1.4 source level, so the generic sets are used raw.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later): ACTIVE_PHONE (0x29 function
 * 47, focused, displayed and available phones) goes through nav/CarPlayHold. While CarPlayPhoneGate
 * holds a phone (CarPlay runs), the cockpit keeps the last good value (a phone displayed, at most
 * two minutes before CarPlay) or else the value from before CarPlay; when CarPlay ends it gets Audi's
 * latest. If the hold fails, Audi's value goes through.
 * tel27: without a good value the cockpit keeps phone 2 displayed and available (the stand-in, as
 * the gate of phone 2 keeps it a hands-free phone), and the hold starts as soon as CarPlay comes up,
 * also when Audi sends nothing new for ACTIVE_PHONE.
 */
package de.audi.app.combi.bap.app.phone.facade;

import de.audi.app.combi.bap.app.phone.AppConnectorPhone;
import de.audi.app.combi.bap.app.phone2.AppConnectorPhone2;
import de.audi.atip.interapp.bap.data.Result;
import de.audi.atip.interapp.combi.bap.phone.CombiBAPServicePhoneGlobal;
import de.audi.atip.interapp.combi.bap.phone.data.AudioSink;
import de.audi.atip.interapp.combi.bap.phone.data.ConnectionAttributes;
import de.audi.atip.interapp.combi.bap.phone.data.GlobalSupportedFunctions;
import de.audi.atip.interapp.combi.bap.phone.data.MobileConnectionType;
import de.audi.atip.interapp.combi.bap.phone.data.ModuleStateInfo;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneCharacteristics;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneId;
import de.audi.atip.interapp.combi.bap.phone.data.ServiceNumber;
import de.audi.atip.interapp.combi.bap.phone.data.SupportedFunctions;
import de.audi.atip.utils.generics.GSet;
import de.audi.atip.utils.generics.GSetWrapper;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayHold;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayPhoneGate;

public final class PhoneGlobal
implements CombiBAPServicePhoneGlobal {
    private AppConnectorPhone appConnectorPhone;
    private AppConnectorPhone2 appConnectorPhone2;
    /** CarPlay in the cockpit: ACTIVE_PHONE stays at its value from before CarPlay (see the class comment). */
    private final CarPlayHold activePhoneHold = new CarPlayHold("active phone (0x29)");

    public PhoneGlobal() {
        try {
            GSet available = new GSetWrapper(new java.util.HashSet());
            available.add(PhoneId.PHONE_2);
            this.activePhoneHold.setStandIn(new Object[] { PhoneId.PHONE_2, PhoneId.PHONE_2, available });
        } catch (Throwable t) {
        }
        CarPlayPhoneGate.addStartListener(new Runnable() {
            public void run() {
                PhoneGlobal.this.holdActivePhone();
            }
        });
        CarPlayPhoneGate.addEndListener(new Runnable() {
            public void run() {
                PhoneGlobal.this.resendActivePhone();
            }
        });
    }

    public AppConnectorPhone getAppConnectorPhone() {
        return this.appConnectorPhone;
    }

    public void setAppConnectorPhone(AppConnectorPhone appConnectorPhone) {
        this.appConnectorPhone = appConnectorPhone;
    }

    public AppConnectorPhone2 getAppConnectorPhone2() {
        return this.appConnectorPhone2;
    }

    public void setAppConnectorPhone2(AppConnectorPhone2 appConnectorPhone2) {
        this.appConnectorPhone2 = appConnectorPhone2;
    }

    public void updateSupportedFunctions(SupportedFunctions supportedFunctions) {
        this.appConnectorPhone2.updateSupportedFunctions2(supportedFunctions);
    }

    public void updateMobileConnectionType(MobileConnectionType mobileConnectionType) {
        this.appConnectorPhone2.updateMobileConnectionType2(mobileConnectionType);
    }

    public void updatePhoneCharacteristics(PhoneCharacteristics phoneCharacteristics) {
        this.appConnectorPhone.updatePhoneCharacteristics(phoneCharacteristics);
    }

    public void updateConnectionAttributes(ConnectionAttributes connectionAttributes) {
        this.appConnectorPhone2.updateConnectionAttributes(connectionAttributes);
    }

    public void updateMicrophoneMuted() {
        this.appConnectorPhone.updateMicrophoneMuted();
    }

    public void updateMicrophoneNotMuted() {
        this.appConnectorPhone.updateMicrophoneNotMuted();
    }

    public void updateRingToneMuted() {
        this.appConnectorPhone.updateRingToneMuted();
    }

    public void updateRingToneNotMuted() {
        this.appConnectorPhone.updateRingToneNotMuted();
    }

    public void updateSupportedServicesNumbers(GSet supportedServicesNumbers) {
        this.appConnectorPhone.updateSupportedServicesNumbers(supportedServicesNumbers);
    }

    public void updateBuiltInAudioSinks(GSet buildInAudioSinks) {
        this.appConnectorPhone2.updateBuiltInAudioSinks(buildInAudioSinks);
    }

    public void updateModuleStateInfo(ModuleStateInfo moduleState) {
        this.appConnectorPhone2.updateModuleStateInfo(moduleState);
    }

    public synchronized void updateFocusedAndAvailablePhones(PhoneId focusedPhone, PhoneId displayedPhone, GSet availablePhones) {
        Object[] send = null;
        try {
            boolean good = displayedPhone != null && displayedPhone.value() != 0;
            send = this.activePhoneHold.onAudi(new Object[] { focusedPhone, displayedPhone, availablePhones }, CarPlayPhoneGate.isCarPlayHeld(), good);
        } catch (Throwable t) {
        }
        if (send == null) {
            this.appConnectorPhone2.updateFocusedAndAvailablePhones(focusedPhone, displayedPhone, availablePhones);
            return;
        }
        this.appConnectorPhone2.updateFocusedAndAvailablePhones((PhoneId) send[0], (PhoneId) send[1], (GSet) send[2]);
    }

    /** CarPlay came up: the held ACTIVE_PHONE to the cockpit, if Audi has not sent one since. */
    synchronized void holdActivePhone() {
        try {
            Object[] send = this.activePhoneHold.onCarPlayStart();
            if (send != null && this.appConnectorPhone2 != null) {
                this.appConnectorPhone2.updateFocusedAndAvailablePhones((PhoneId) send[0], (PhoneId) send[1], (GSet) send[2]);
            }
        } catch (Throwable t) {
        }
    }

    /** CarPlay ended: Audi's latest ACTIVE_PHONE to the cockpit, if it was held. */
    synchronized void resendActivePhone() {
        try {
            Object[] send = this.activePhoneHold.onCarPlayEnd();
            if (send != null && this.appConnectorPhone2 != null) {
                this.appConnectorPhone2.updateFocusedAndAvailablePhones((PhoneId) send[0], (PhoneId) send[1], (GSet) send[2]);
            }
        } catch (Throwable t) {
        }
    }

    public void selectFocusedPhoneResult(PhoneId phoneId, Result result) {
        this.appConnectorPhone2.selectFocusedPhoneResult(phoneId, result);
    }

    public void updateSupportedFunctions(GlobalSupportedFunctions globalSupportedFunctions) {
        this.appConnectorPhone2.updateGlobalSupportedFunctions(globalSupportedFunctions);
    }

    public void updateMobileServiceSupportMicroMuteOnOff(boolean microMuteOnOffSupported) {
        this.appConnectorPhone.updateMobileServiceSupportMicroMuteOnOff(microMuteOnOffSupported);
    }
}
