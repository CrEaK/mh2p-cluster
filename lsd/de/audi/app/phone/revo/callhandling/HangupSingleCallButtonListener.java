/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152:
 * Audi's listener of the "Anruf beenden" button (model 301288, SINGLE_CALL_HANG_UP_BUTTON) in the
 * call screens, the cockpit's KOMBI_PHONE_CALL_ACTIVE_1 among them. Shadowed through the mod's jar on
 * the boot classpath.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later): one call at the start of keyTyped.
 * If CarPlay runs and the cockpit shows a CarPlay call, CarPlayCallFeeder ends it through CarPlay
 * (CarPlayCallEnder). Audi only hung up Bluetooth calls here, so the button did nothing for a CarPlay
 * call (A6, 01.12.2026). The rest is unchanged.
 */
package de.audi.app.phone.revo.callhandling;

import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.calldisplay.DisplayedCallInfo;
import de.audi.app.phone.revo.emergency.CgwEmergencyCallComponent;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalButtonListener;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;

public class HangupSingleCallButtonListener
extends AbstractTelRevoTerminalButtonListener {
    private short callId;
    private CgwEmergencyCallComponent cgwEmergencyCallComponent;

    public HangupSingleCallButtonListener(ITelRevoApplication application, int terminalID, CgwEmergencyCallComponent cgwEmergencyCallComponent) {
        super(application, 301288, terminalID);
        this.cgwEmergencyCallComponent = cgwEmergencyCallComponent;
    }

    public void keyTyped(int modelID, int keyID, int terminalID) {
        this.log.log(10000000, "[HangupSingleCallButtonListener#keyTyped] terminalID=%1", (long)terminalID);
        // CarPlay calls in the cockpit: a CarPlay call shown in the cockpit is ended through CarPlay.
        // Audi's Bluetooth path below runs as before (it finds no Bluetooth call and does nothing).
        CarPlayCallFeeder.endCarPlayCallFromCockpit();
        int instanceID = this.getCallLeadingDevice().getInstanceID();
        if (this.callId != -1) {
            this.log.log(10000000, "[HangupSingleCallButtonListener#keyTyped] hanging up call with id %1", (long)this.callId);
            this.getCallHandling().hangupCall(instanceID, this.callId, terminalID, null);
        } else {
            this.log.log(100000, "[HangupSingleCallButtonListener#keyTyped] call id invalid --> NOP!");
        }
        if (this.cgwEmergencyCallComponent != null) {
            this.cgwEmergencyCallComponent.hangup();
        }
    }

    public void setCallInfo(DisplayedCallInfo callInfo) {
        this.callId = callInfo.getPhoneCall() != null ? callInfo.getPhoneCall().getTelCallID() : -1;
    }
}
