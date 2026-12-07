/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152; every method still
 * forwards to the cockpit module 0x29 (AppConnectorPhone2, mobileConnectionType2 in function 14,
 * phone state in function 28). Shadowed through the mod's jar on the boot classpath. Java 1.4
 * source level, so the generic lists are used raw.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later): the connection type and the
 * phone state go through nav/CarPlayPhoneGate; if the gate fails, Audi's value goes through.
 * Gated: while Audi sends APPLE_LINK (5) for this phone, the cockpit keeps the values the phone had
 * before CarPlay (see CarPlayPhoneGate).
 * tel19: the phone's name and its call states and infos go through nav/CarPlayKombiCall, so that a
 * ringing CarPlay call can be shown as this phone's call (the cluster's own call popup).
 * tel25: so do signal, registration and provider: the held phone shows the iPhone's (CarPlayNetwork).
 * tel27: this gate has the stand-in (3 and 15) for an iPhone that was never a Bluetooth phone.
 */
package de.audi.app.combi.bap.app.phone.facade;

import de.audi.app.combi.bap.app.phone.AppConnectorPhone;
import de.audi.app.combi.bap.app.phone2.AppConnectorPhone2;
import de.audi.atip.interapp.combi.bap.phone.CombiBAPServicePhone;
import de.audi.atip.interapp.combi.bap.phone.data.AudioSink;
import de.audi.atip.interapp.combi.bap.phone.data.CallFunctionResult;
import de.audi.atip.interapp.combi.bap.phone.data.DisconnectReason;
import de.audi.atip.interapp.combi.bap.phone.data.ExtendedCallOptions;
import de.audi.atip.interapp.combi.bap.phone.data.MobileConnectionType;
import de.audi.atip.interapp.combi.bap.phone.data.MobileDataNetworkType;
import de.audi.atip.interapp.combi.bap.phone.data.MobileNetworkType;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneState;
import de.audi.atip.interapp.combi.bap.phone.data.RegistrationState;
import de.audi.atip.interapp.combi.bap.phone.data.SignalQuality;
import de.audi.atip.interapp.combi.bap.phone.data.SimLockState;
import de.audi.atip.interapp.combi.bap.phone.data.SupportedFunctions;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CurrentCallsInfo;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CurrentCallsState;
import de.audi.atip.interapp.combi.bap.phone.data.providers.NetworkProvider;
import de.audi.atip.interapp.combi.bap.phone.data.providers.ServiceProvider;
import de.audi.atip.utils.generics.GList;
import de.audi.atip.utils.generics.GSet;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayKombiCall;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayKombiData;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayPhoneGate;

public final class Phone2
implements CombiBAPServicePhone {
    private AppConnectorPhone appConnectorPhone;
    private AppConnectorPhone2 appConnectorPhone2;
    /** CarPlay in the cockpit: decides what reaches the cockpit (see the class comment). */
    private final CarPlayPhoneGate gate = new CarPlayPhoneGate("phone 2 (0x29)", true, true);
    /**
     * CarPlay in the cockpit (tel19): a ringing CarPlay call goes to the cockpit as this phone's call,
     * and the phone keeps its name while the cockpit is kept on it (see CarPlayKombiCall). Audi's own
     * name and call lists pass through it; they reach the cockpit unchanged outside CarPlay.
     */
    private final CarPlayKombiCall.Slot kombi = CarPlayKombiCall.slot("phone 2 (0x29)", this.gate, new CarPlayKombiData.Sender() {
        public void user(String name) {
            Phone2.this.appConnectorPhone2.updateActiveUser2(name);
        }

        public void states(Object list) {
            Phone2.this.appConnectorPhone2.updateCallsStates2((GList) list);
        }

        public void infos(Object list) {
            Phone2.this.appConnectorPhone2.updateCallsInfo2((GList) list);
        }

        public void ext(Object list) {
            Phone2.this.appConnectorPhone2.updateExtendedCallOptions2((GList) list);
        }

        public void allExt(Object list, Object sink, Object sinks) {
            Phone2.this.appConnectorPhone2.updateAllExtendedCallOptions2((GList) list, (AudioSink) sink, (GSet) sinks);
        }

        public void sink(Object sink) {
            Phone2.this.appConnectorPhone2.updateAudioSink2((AudioSink) sink);
        }

        public void sinks(Object sinks) {
            Phone2.this.appConnectorPhone2.updateAvailableAudioSinks2((GSet) sinks);
        }

        public void signal(Object quality) {
            Phone2.this.appConnectorPhone2.updateSignalQuality2((SignalQuality) quality);
        }

        public void registration(Object state, Object network, Object data) {
            Phone2.this.appConnectorPhone2.updateRegistrationState2((RegistrationState) state, (MobileNetworkType) network, (MobileDataNetworkType) data);
        }

        public void provider(Object network, Object service) {
            Phone2.this.appConnectorPhone2.updateNetworkProvider2((NetworkProvider) network, (ServiceProvider) service);
        }
    });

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

    public synchronized void updateMobileConnectionType(MobileConnectionType mobileConnectionType) {
        int[] send = null;
        try {
            send = this.gate.onConnectionType(mobileConnectionType.value());
        } catch (Throwable t) {
        }
        if (send == null) {
            this.appConnectorPhone2.updateMobileConnectionType2(mobileConnectionType);
            this.kombi.gateMoved();
            return;
        }
        this.forward(send, mobileConnectionType, null);
        this.kombi.gateMoved();
    }

    public void updateUserProfileName(String profileName) {
        this.kombi.audiUser(profileName);
    }

    public synchronized void updatePhoneState(PhoneState phoneState) {
        int[] send = null;
        try {
            send = this.gate.onPhoneState(phoneState.value());
        } catch (Throwable t) {
        }
        if (send == null) {
            this.appConnectorPhone2.updatePhoneState2(phoneState);
            this.kombi.gateMoved();
            return;
        }
        this.forward(send, null, phoneState);
        this.kombi.gateMoved();
    }

    /**
     * Sends the gate's answer {type, state}; -1 sends nothing for that value. Audi's own object is
     * used when the value is Audi's. The connector only sends what changed (sendStatusIfChanged).
     */
    private void forward(int[] send, MobileConnectionType audiType, PhoneState audiState) {
        if (send[0] >= 0) {
            MobileConnectionType t = audiType != null && audiType.value() == send[0] ? audiType : connectionType(send[0]);
            if (t != null) {
                this.appConnectorPhone2.updateMobileConnectionType2(t);
            }
        }
        if (send[1] >= 0) {
            PhoneState p = audiState != null && audiState.value() == send[1] ? audiState : phoneState(send[1]);
            if (p != null) {
                this.appConnectorPhone2.updatePhoneState2(p);
            }
        }
    }

    private static MobileConnectionType connectionType(int value) {
        MobileConnectionType[] all = MobileConnectionType.values();
        for (int i = 0; i < all.length; ++i) {
            if (all[i].value() == value) {
                return all[i];
            }
        }
        return null;
    }

    private static PhoneState phoneState(int value) {
        PhoneState[] all = PhoneState.values();
        for (int i = 0; i < all.length; ++i) {
            if (all[i].value() == value) {
                return all[i];
            }
        }
        return null;
    }

    public void privacyModeIsOn() {
        this.appConnectorPhone.privacyModeIsOn2();
    }

    public void privacyModeIsOff() {
        this.appConnectorPhone.privacyModeIsOff2();
    }

    public void updateRegistrationState(RegistrationState registrationState, MobileNetworkType mobileNetworkType, MobileDataNetworkType mobileDataNetworkType) {
        this.kombi.audiRegistration(registrationState, mobileNetworkType, mobileDataNetworkType);
    }

    public void updateSimLockState(SimLockState simLockState) {
        this.appConnectorPhone2.updateSimLockState2(simLockState);
    }

    public void updateNetworkProvider(NetworkProvider networkProvider, ServiceProvider serviceProvider) {
        this.kombi.audiProvider(networkProvider, serviceProvider);
    }

    public void updateSignalQuality(SignalQuality signalQuality) {
        this.kombi.audiSignal(signalQuality);
    }

    public void updateCallsStates(GList currentCallsStates) {
        this.kombi.audiStates(currentCallsStates);
    }

    public void updateCallsInfo(GList currentCallsInfo) {
        this.kombi.audiInfos(currentCallsInfo);
    }

    public void updateDisconnectReason(DisconnectReason disconnectReason) {
        this.appConnectorPhone2.updateDisconnectReason2(disconnectReason);
    }

    public void updateExtendedCallOptions(GList extendedCallOptions) {
        this.kombi.audiExt(extendedCallOptions);
    }

    public void updateAudioSink(AudioSink audioSink) {
        this.kombi.audiSink(audioSink);
    }

    public void updateAvailableAudioSinks(GSet availableAudioSinks) {
        this.kombi.audiSinks(availableAudioSinks);
    }

    public void updateAllExtendedCallOptions(GList extendedCallOptions, AudioSink audioSink, GSet availableAudioSinks) {
        this.kombi.audiAllExt(extendedCallOptions, audioSink, availableAudioSinks);
    }

    public void dialNumberResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.dialNumberResult2(callFunctionResult);
    }

    public void dialServiceResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.dialServiceResult2(callFunctionResult);
    }

    public void confirmEmergencyCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.confirmEmergencyCallResult2(callFunctionResult);
    }

    public void hangupCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.hangupCallResult2(callFunctionResult);
    }

    public void acceptCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.acceptCallResult2(callFunctionResult);
    }

    public void callHoldResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.callHoldResult2(callFunctionResult);
    }

    public void resumeCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.resumeCallResult2(callFunctionResult);
    }

    public void mpReleaseActiveCallAcceptWaitingCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.mpReleaseActiveCallAcceptWaitingCallResult2(callFunctionResult);
    }

    public void mpSwapResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.mpSwapResult2(callFunctionResult);
    }

    public void mpCallHoldAcceptWaitingCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.mpCallHoldAcceptWaitingCallResult2(callFunctionResult);
    }

    public void mpReleaseAllCallsAcceptWaitingCallResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.mpReleaseAllCallsAcceptWaitingCallResult2(callFunctionResult);
    }

    public void mpSetWaitingCallOnHoldResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.mpSetWaitingCallOnHoldResult2(callFunctionResult);
    }

    public void ccJoinResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.ccJoinResult2(callFunctionResult);
    }

    public void ccSplitResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.ccSplitResult2(callFunctionResult);
    }

    public void dataConnectionIsOn() {
        this.appConnectorPhone2.dataConnectionIsOn2();
    }

    public void dataConnectionIsOff() {
        this.appConnectorPhone2.dataConnectionIsOff2();
    }

    public void updateVolumeUploadedKiloBytes(long kiloBytesCount) {
        this.appConnectorPhone2.updateVolumeUploadedKiloBytes2(kiloBytesCount);
    }

    public void updateVolumeDownloadedKiloBytes(long kiloBytesCount) {
        this.appConnectorPhone2.updateVolumeDownloadedKiloBytes2(kiloBytesCount);
    }

    public void rejectCallWithSmsResult(CallFunctionResult callFunctionResult) {
        this.appConnectorPhone2.rejectCallWithSmsResult2(callFunctionResult);
    }
}
