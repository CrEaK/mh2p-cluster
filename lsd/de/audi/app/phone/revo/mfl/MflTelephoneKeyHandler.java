/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152: Audi's handler of the
 * steering-wheel phone key (hard key 14). Shadowed through the mod's jar on the boot classpath.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later): Audi decides only by the
 * Bluetooth calls. With CarPlay those are always idle, so every press opened the cockpit's call-list
 * popup (popup 4200000) - also the press that CarPlay itself uses, through Audi's terminal-mode path,
 * to answer or hang up a CarPlay call. The popup then covered the CarPlay call in the cockpit and
 * showed Audi's CarPlay note (A6, tel7 and tel8, 01.12.2026). Now, while a CarPlay call is going on or
 * ended at most three seconds ago (CarPlayCallFeeder.telKeyBelongsToCarPlay), that press opens no
 * popup. Everything else is unchanged: Bluetooth calls are accepted and hung up as before, and
 * without a call the press opens the call list as before.
 */
package de.audi.app.phone.revo.mfl;

import de.audi.app.phone.common.callhandling.AcceptMode;
import de.audi.app.phone.common.keyevent.ITelHardKeyListener;
import de.audi.app.phone.common.osgi.ITelServiceReference;
import de.audi.app.phone.common.osgi.ITelServiceTrackerListener;
import de.audi.app.phone.revo.AbstractTelComponentRevo;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.actionproxy.DefaultActionProxyReceiver;
import de.audi.app.phone.revo.actionproxy.IActionProxyReceiver;
import de.audi.app.phone.revo.calldisplay.DisplayedCallInfo;
import de.audi.app.phone.revo.calldisplay.DisplayedCalls;
import de.audi.app.phone.revo.callhandling.RevoCallUiState;
import de.audi.app.phone.revo.callstack.IClusterCallStackPopupService;
import de.audi.atip.log.LogChannel;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallFeeder;

public class MflTelephoneKeyHandler
extends AbstractTelComponentRevo
implements ITelHardKeyListener {
    private final LogChannel log;
    private DisplayedCalls displayedCalls = new DisplayedCalls();
    private IClusterCallStackPopupService callStackPopupManagement;
    private final IActionProxyReceiver callStackClusterEnteredReceiver;
    private boolean clusterCallStackEntered;

    public MflTelephoneKeyHandler(ITelRevoApplication application) {
        super(application);
        this.log = this.getLogChannel("App.Phone.Revo.CallHandling");
        this.callStackClusterEnteredReceiver = new ClusterCallStackActionProxyReceiver();
    }

    public void initInternal() {
    }

    public void deinitInternal() {
    }

    public void initExternal() {
        this.registerMflTelephoneKeyListener();
        this.trackCallStackPopupService();
        this.registerActionProxyListener();
    }

    private void registerActionProxyListener() {
        this.getRevoApplication().getActionProxyService().addReceiver(this.getCallStackClusterEnteredReceiver());
    }

    IActionProxyReceiver getCallStackClusterEnteredReceiver() {
        return this.callStackClusterEnteredReceiver;
    }

    private void trackCallStackPopupService() {
        this.trackService("de.audi.app.phone.revo.callstack.IClusterCallStackPopupService", new ITelServiceTrackerListener(){

            public void serviceRemoved(ITelServiceReference reference, Object service) {
                MflTelephoneKeyHandler.this.enqueueInternalJob(new Runnable(){

                    public void run() {
                        MflTelephoneKeyHandler.this.setCallStackPopupManagement(null);
                    }
                });
            }

            public boolean serviceAdded(ITelServiceReference reference, final Object service) {
                MflTelephoneKeyHandler.this.enqueueInternalJob(new Runnable(){

                    public void run() {
                        MflTelephoneKeyHandler.this.setCallStackPopupManagement((IClusterCallStackPopupService)service);
                    }
                });
                return true;
            }
        });
    }

    protected void setCallStackPopupManagement(IClusterCallStackPopupService service) {
        this.log.log(10000000, "[MflTelephoneKeyHandler#setCallStackPopupManagement] service=%1", (Object)service);
        this.callStackPopupManagement = service;
    }

    public void deinitExternal() {
        this.unregisterMflTelephoneKeyListener();
    }

    private void registerMflTelephoneKeyListener() {
        this.getRevoApplication().getHardKeyManager().registerHardKeyListener(14, this);
    }

    private void unregisterMflTelephoneKeyListener() {
        this.getRevoApplication().getHardKeyManager().unregisterHardKeyListener(14, this);
    }

    public void keyTyped(int keyCode) {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                MflTelephoneKeyHandler.this.processKeyTyped();
            }
        });
    }

    private void processKeyTyped() {
        DisplayedCalls displayedCallsInfo = this.displayedCalls;
        this.log.log(1000000, "[MflTelephoneKeyHandler#processKeyTyped] displayedCalls = %1", (Object)displayedCallsInfo);
        RevoCallUiState uiState = displayedCallsInfo.getUiState();
        DisplayedCallInfo incomingCallInfo = displayedCallsInfo.getIncomingCall();
        if (incomingCallInfo.isValid()) {
            int instanceId = incomingCallInfo.getInstanceId();
            this.log.log(10000000, "[MflTelephoneKeyHandler#processKeyTyped] accepting incoming call with id %1 on instance %2", (long)incomingCallInfo.getPhoneCall().getTelCallID(), (long)instanceId);
            this.getCallHandling().acceptIncomingCall(instanceId, AcceptMode.NONE, 1, null);
        } else if (uiState == RevoCallUiState.IDLE && !this.clusterCallStackEntered) {
            if (CarPlayCallFeeder.telKeyBelongsToCarPlay()) {
                // CarPlay answers or hangs up with this press (Audi's terminal-mode path, FLASH);
                // the cockpit keeps showing the call instead of opening the call-list popup.
                CarPlayCallFeeder.telKeyKeptForCarPlay();
            } else {
                this.showCallStackPopupInCluster();
            }
        } else if (uiState == RevoCallUiState.SINGLE_CALL || uiState == RevoCallUiState.TWO_CALLS_FIRST_CALL_ACTIVE || uiState == RevoCallUiState.TWO_CALLS_SECOND_CALL_ACTIVE) {
            DisplayedCallInfo call = uiState == RevoCallUiState.TWO_CALLS_SECOND_CALL_ACTIVE ? displayedCallsInfo.getSecondCall() : displayedCallsInfo.getFirstCall();
            this.log.log(10000000, "[MflTelephoneKeyHandler#processKeyTyped] hanging up call with id %1 on instance %2", (long)call.getPhoneCall().getTelCallID(), (long)call.getInstanceId());
            this.getCallHandling().hangupCall(call.getInstanceId(), call.getPhoneCall().getTelCallID(), 1, null);
        }
    }

    private void showCallStackPopupInCluster() {
        IClusterCallStackPopupService popupManagement = this.callStackPopupManagement;
        if (popupManagement != null && !popupManagement.isPopupActive()) {
            popupManagement.showPopup();
        }
    }

    public void updateDisplayedCalls(DisplayedCalls callsToDisplay) {
        this.displayedCalls = callsToDisplay;
    }

    final class ClusterCallStackActionProxyReceiver
    extends DefaultActionProxyReceiver {
        ClusterCallStackActionProxyReceiver() {
        }

        public void clusterCallStackEntered(int terminalID) {
            MflTelephoneKeyHandler.this.log.log(10000000, "[MflTelephoneKeyHandler#clusterCallStackEntered]");
            MflTelephoneKeyHandler.this.clusterCallStackEntered = true;
        }

        public void clusterCallStackExited(int terminalID) {
            MflTelephoneKeyHandler.this.log.log(10000000, "[MflTelephoneKeyHandler#clusterCallStackExited]");
            MflTelephoneKeyHandler.this.clusterCallStackEntered = false;
        }
    }
}
