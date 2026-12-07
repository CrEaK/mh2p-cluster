/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152:
 * Audi's handler of the cockpit's BAP hang-up commands ("Anruf ablehnen" in the instrument cluster's
 * call popup among them). Shadowed through the mod's jar on the boot classpath, with its anonymous
 * classes.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), tel19: one call at the start
 * of each of the five methods. If CarPlay runs and the cockpit shows a CarPlay call,
 * CarPlayCallFeeder ends or declines it through CarPlay and the cluster gets SUCCESSFUL. Audi only
 * knows the Bluetooth phone's calls here. Otherwise unchanged.
 */
package de.audi.app.phone.common.bap.instance;

import de.audi.app.phone.common.ITelBaseApplication;
import de.audi.app.phone.common.bap.AbstractBapCommandHandler;
import de.audi.app.phone.common.bap.BapInstanceMapping;
import de.audi.app.phone.common.bap.BapUtils;
import de.audi.app.phone.common.bap.instance.IBapCallHandling;
import de.audi.app.phone.common.bap.instance.IBapCommandCallFunctionListener;
import de.audi.app.phone.common.dsi.mobileequipment.DefaultTelCallHandlingResponseListener;
import de.audi.app.phone.common.dsi.mobileequipment.DsiMeStateStruct;
import de.audi.atip.interapp.combi.bap.phone.data.CallFunctionResult;
import de.audi.atip.interapp.combi.bap.phone.data.CallId;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneId;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;

public class BapCommandHangupCall
extends AbstractBapCommandHandler {
    private final BapInstanceMapping instanceMapping;
    private final IBapCallHandling callHandling;

    public BapCommandHangupCall(ITelBaseApplication application, BapInstanceMapping instanceMapping, IBapCallHandling callHandling) {
        super(application);
        this.instanceMapping = instanceMapping;
        this.callHandling = callHandling;
    }

    public void hangupCall(PhoneId phoneId, CallId callId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a CarPlay call is ended or declined through CarPlay.
        if (CarPlayCallFeeder.endCarPlayCallFromKombi("hangupCall " + phoneId)) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiMeInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        DsiMeStateStruct dsiMeState = this.getGlobalTelephoneDsiState().getDsiMeState(dsiMeInstanceId);
        short dsiMeCallId = BapUtils.getDsiCallId(dsiMeState, callId);
        if (dsiMeCallId == -1) {
            this.getBapLog().log(10000, "[BapCommandHangupCall#hangupCall] (%1) hanging up %2 failed, could not determine dsi call id (dsi state is %3)", (Object)phoneId, (Object)callId, (Object)dsiMeState);
            listener.responseCallFunction(CallFunctionResult.NOT_SUCCESSFUL_NO_CALL_RELATED_TO_CALL_ID);
            return;
        }
        this.getBapLog().log(1000000, "[BapCommandHangupCall#hangupCall] (%1) hanging up %2, dsi call id is %3", (Object)phoneId, (Object)callId, (long)dsiMeCallId);
        this.callHandling.hangupCall(dsiMeInstanceId, dsiMeCallId, 1, new DefaultTelCallHandlingResponseListener(){

            public void responseHangupCall(int dsiResult) {
                CallFunctionResult bapResult = BapCommandHangupCall.this.mapResult(dsiResult);
                listener.responseCallFunction(bapResult);
            }
        });
    }

    public void hangupAllActiveCalls(PhoneId phoneId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a CarPlay call is ended or declined through CarPlay.
        if (CarPlayCallFeeder.endCarPlayCallFromKombi("hangupAllActiveCalls " + phoneId)) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        this.getBapLog().log(1000000, "[BapCommandHangupCall#hangupAllActiveCalls] (%1) hanging up all active calls", (Object)phoneId);
        this.callHandling.hangupAllActiveCalls(dsiInstanceId, 1, this.getGlobalTelephoneDsiState(), new DefaultTelCallHandlingResponseListener(){

            public void responseHangupCall(int dsiResult) {
                CallFunctionResult bapResult = BapCommandHangupCall.this.mapResult(dsiResult);
                listener.responseCallFunction(bapResult);
            }
        });
    }

    public void hangupAllHeldCalls(PhoneId phoneId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a CarPlay call is ended or declined through CarPlay.
        if (CarPlayCallFeeder.endCarPlayCallFromKombi("hangupAllHeldCalls " + phoneId)) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        this.getBapLog().log(1000000, "[BapCommandHangupCall#hangupAllHeldCalls] (%1) hanging up all held calls", (Object)phoneId);
        this.callHandling.hangupAllHeldCalls(dsiInstanceId, 1, this.getGlobalTelephoneDsiState(), new DefaultTelCallHandlingResponseListener(){

            public void responseHangupCall(int dsiResult) {
                CallFunctionResult bapResult = BapCommandHangupCall.this.mapResult(dsiResult);
                listener.responseCallFunction(bapResult);
            }
        });
    }

    public void hangupAllActiveAndHeldCalls(PhoneId phoneId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a CarPlay call is ended or declined through CarPlay.
        if (CarPlayCallFeeder.endCarPlayCallFromKombi("hangupAllActiveAndHeldCalls " + phoneId)) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        this.getBapLog().log(1000000, "[BapCommandHangupCall#hangupAllActiveAndHeldCalls] (%1) hanging up all active and held calls", (Object)phoneId);
        this.callHandling.hangupAllActiveAndHeldCalls(dsiInstanceId, 1, this.getGlobalTelephoneDsiState(), new DefaultTelCallHandlingResponseListener(){

            public void responseHangupCall(int dsiResult) {
                CallFunctionResult bapResult = BapCommandHangupCall.this.mapResult(dsiResult);
                listener.responseCallFunction(bapResult);
            }
        });
    }

    public void hangupAllCalls(PhoneId phoneId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a CarPlay call is ended or declined through CarPlay.
        if (CarPlayCallFeeder.endCarPlayCallFromKombi("hangupAllCalls " + phoneId)) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        this.getBapLog().log(1000000, "[BapCommandHangupCall#hangupAllCalls] (%1) hanging up all calls", (Object)phoneId);
        this.callHandling.hangupAllCalls(dsiInstanceId, 1, this.getGlobalTelephoneDsiState(), new DefaultTelCallHandlingResponseListener(){

            public void responseHangupCall(int dsiResult) {
                CallFunctionResult bapResult = BapCommandHangupCall.this.mapResult(dsiResult);
                listener.responseCallFunction(bapResult);
            }
        });
    }

    protected CallFunctionResult mapResult(int result) {
        switch (result) {
            case 0: {
                return CallFunctionResult.SUCCESSFUL;
            }
            case 21: {
                return CallFunctionResult.NOT_SUCCESSFUL_NO_CALL_ON_HOLD;
            }
        }
        return CallFunctionResult.NOT_SUCCESSFUL;
    }
}
