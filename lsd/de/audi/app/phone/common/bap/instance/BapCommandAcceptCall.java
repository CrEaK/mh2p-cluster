/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152:
 * Audi's handler of the cockpit's BAP command AcceptCall ("Anruf annehmen" in the instrument
 * cluster's call popup). Shadowed through the mod's jar on the boot classpath, with its anonymous
 * class.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), tel19: one call at the start
 * of acceptCall. If CarPlay runs and a CarPlay call rings (CarPlayKombiCall told the cluster of it),
 * CarPlayCallFeeder accepts it through CarPlay and the cluster gets SUCCESSFUL. Audi only knows the
 * Bluetooth phone's calls here and would answer "no incoming call". Otherwise unchanged.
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
import de.audi.app.phone.common.dsi.mobileequipment.ITelCallState;
import de.audi.atip.interapp.combi.bap.phone.data.CallFunctionResult;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneId;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;

public class BapCommandAcceptCall
extends AbstractBapCommandHandler {
    private final BapInstanceMapping instanceMapping;
    private final IBapCallHandling callHandling;

    public BapCommandAcceptCall(ITelBaseApplication application, BapInstanceMapping instanceMapping, IBapCallHandling callHandling) {
        super(application);
        this.instanceMapping = instanceMapping;
        this.callHandling = callHandling;
    }

    public void acceptCall(PhoneId phoneId, final IBapCommandCallFunctionListener listener) {
        // CarPlay calls in the cockpit: a ringing CarPlay call is accepted through CarPlay.
        if (CarPlayCallFeeder.acceptCarPlayCallFromKombi(String.valueOf(phoneId))) {
            listener.responseCallFunction(CallFunctionResult.SUCCESSFUL);
            return;
        }
        int dsiInstanceId = this.instanceMapping.getDsiMeInstanceId(phoneId);
        DsiMeStateStruct dsiMeState = BapUtils.getDsiMeState(this.getGlobalTelephoneDsiState(), dsiInstanceId);
        ITelCallState callState = dsiMeState != null ? dsiMeState.getCallState() : null;
        if (callState == null) {
            this.getBapLog().log(100000, "[BapCommandAcceptCall#acceptCall] (%1) can't accept call: could not determine call state", (Object)phoneId);
            listener.responseCallFunction(CallFunctionResult.NOT_SUCCESSFUL);
            return;
        }
        if (!callState.hasIncomingCall()) {
            this.getBapLog().log(100000, "[BapCommandAcceptCall#acceptCall] (%1) can't accept call: no incoming call available", (Object)phoneId);
            listener.responseCallFunction(CallFunctionResult.NOT_SUCCESSFUL_NO_INCOMING_WAITING_CALL);
            return;
        }
        this.getBapLog().log(1000000, "[BapCommandAcceptCall#acceptCall] (%1) accepting call", (Object)phoneId);
        this.callHandling.acceptIncomingCall(dsiInstanceId, 1, new DefaultTelCallHandlingResponseListener(){

            public void responseAcceptIncomingCall(int result) {
                listener.responseCallFunction(BapCommandAcceptCall.this.mapResult(result));
            }
        });
    }

    protected CallFunctionResult mapResult(int result) {
        switch (result) {
            case 0: {
                return CallFunctionResult.SUCCESSFUL;
            }
        }
        return CallFunctionResult.NOT_SUCCESSFUL;
    }
}
