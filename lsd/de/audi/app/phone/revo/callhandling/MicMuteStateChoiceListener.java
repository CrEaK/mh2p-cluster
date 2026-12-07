/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152:
 * Audi's listener of the microphone mute entry (model 300975, MIC_MUTE_STATE_CHOICE) in the call
 * screens, the cockpit's call menu among them. Shadowed through the mod's jar on the boot classpath.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), tel18: one call in itemSelected.
 * If CarPlay runs and the cockpit shows a CarPlay call, CarPlayCallFeeder hands the wish to the iPhone
 * (CarPlayMute, iAP2 MuteStatusUpdate through carplay_phone.so) and Audi's Bluetooth request is left
 * out: it goes to the phone that leads the call, and under CarPlay there is none, so the entry did
 * nothing (A6, 02.12.2026). Without a CarPlay call, or while carplay_phone.so cannot mute, the rest
 * runs unchanged.
 */
package de.audi.app.phone.revo.callhandling;

import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalChoiceListener;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;

public class MicMuteStateChoiceListener
extends AbstractTelRevoTerminalChoiceListener {
    public MicMuteStateChoiceListener(ITelRevoApplication application, int terminalID) {
        super(application, 300975, terminalID);
    }

    public void itemSelected(int modelID, int itemID, int col, int terminalID) {
        int choiceValue = this.getChoiceModel(modelID, terminalID).getValue();
        this.log.log(1000000, "[MicMuteStateChoiceListener#itemSelected] choiceValue=%1 terminalID=%2, ", (long)choiceValue, (long)terminalID);
        // CarPlay calls in the cockpit: a CarPlay call is muted through CarPlay.
        if (CarPlayCallFeeder.muteCarPlayCallFromCockpit(choiceValue)) {
            return;
        }
        boolean isMicMuteOn = choiceValue == 1;
        int micMuteStateToRequest = isMicMuteOn ? 1 : 0;
        int instanceID = this.getCallLeadingDevice().getInstanceID();
        this.getCallHandling().requestSetMicMuteState(instanceID, micMuteStateToRequest, terminalID, null);
    }
}
