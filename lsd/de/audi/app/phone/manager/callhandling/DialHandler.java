/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152: Audi's dialing
 * (manager side) for a number, a call stack entry and an address book entry. Shadowed through the
 * mod's jar on the boot classpath, together with its anonymous classes DialHandler$1..$6: this
 * compiler names the synthetic accessors they call differently from Audi's, so all of them come
 * from one build.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4 (tel15): in
 * dialNumber (the call history behind a list entry) and dialNumberFromCallStackEntry (the call list,
 * also with the wheel key), where Audi has no phone that can dial and would answer "no dialing
 * capability", CarPlayCallList first tries CarPlay (Audi's callNumberViaTM) while CarPlay runs and
 * answers "dialed". Whenever Audi can dial (a Bluetooth phone, an emergency number), Audi dials as
 * before. Stage 4b (fav1): the same in dialNumberFromDBEntry (an address-book entry, which is how
 * the favourites list dials, now also the iPhone's favourites). The rest is unchanged.
 */
package de.audi.app.phone.manager.callhandling;

import de.audi.app.phone.common.callhandling.DialCapability;
import de.audi.app.phone.common.callhandling.PhoneDialCapability;
import de.audi.app.phone.common.dsi.IDsiMeAccessTracker;
import de.audi.app.phone.common.dsi.mobileequipment.DefaultDsiMeResponseListener;
import de.audi.app.phone.common.dsi.mobileequipment.DsiMeStateStruct;
import de.audi.app.phone.common.dsi.mobileequipment.ITelCallHandlingResponseListener;
import de.audi.app.phone.common.emergency.EmergencyNumberExtractor;
import de.audi.app.phone.manager.ITelManagerApplication;
import de.audi.app.phone.manager.callhandling.CallOperationHandler;
import de.audi.app.phone.manager.callhandling.IPlaceOnHoldOrHangupHandler;
import de.audi.app.phone.manager.callhandling.IPlaceOnHoldOrHangupListener;
import de.audi.app.phone.manager.callhandling.PhoneDialCapabilityMonitor;
import de.audi.app.phone.manager.dsi.mobileequipment.SuppServiceHandler;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallList;
import de.audi.atip.log.LogChannel;
import org.dsi.ifc.global.ResourceLocator;
import org.dsi.ifc.telephoneng.CallStackEntry;
import org.dsi.ifc.telephoneng.SuppServiceResponseStruct;

public class DialHandler
extends CallOperationHandler {
    private final PhoneDialCapabilityMonitor phoneDialCapabilityMonitor;
    private final EmergencyNumberExtractor emergencyNumberExtractor;
    private final IPlaceOnHoldOrHangupHandler placeOnHoldOrHangupHandler;

    public DialHandler(ITelManagerApplication application, IDsiMeAccessTracker dsiMeAccessTracker, LogChannel log, PhoneDialCapabilityMonitor phoneDialCapabilityMonitor, EmergencyNumberExtractor emergencyNumberExtractor, IPlaceOnHoldOrHangupHandler placeOnHoldOrHangupHandler) {
        super(application, dsiMeAccessTracker, log);
        this.phoneDialCapabilityMonitor = phoneDialCapabilityMonitor;
        this.emergencyNumberExtractor = emergencyNumberExtractor;
        this.placeOnHoldOrHangupHandler = placeOnHoldOrHangupHandler;
    }

    void dialNumber(final int dsiInstanceID, final String telNumber, final int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        PhoneDialCapability phoneDialCapability = this.phoneDialCapabilityMonitor.getPhoneDialCapability(dsiInstanceID);
        if (!this.isDialingPossible(dsiInstanceID, telNumber, phoneDialCapability)) {
            // CarPlay calls in the cockpit: no phone of Audi's can dial; under CarPlay, CarPlay dials.
            if (CarPlayCallList.dialViaCarPlay(telNumber, listener)) {
                return;
            }
            this.emitResponseNoDialingCapability(telNumber, phoneDialCapability, listener);
        } else {
            this.placeOnHoldOrHangupHandler.requestHoldOrHangupCallsOnOtherInstancesIfNecessary(dsiInstanceID, terminalID, false, new IPlaceOnHoldOrHangupListener(){

                public void responseHoldOrHangupCallsOnOtherInstancesIfNecessary(int result) {
                    DialHandler.this.log.log(10000000, "[DialHandler.dialNumber#responseHoldOrHangupCallsOnOtherInstancesIfNecessary] result=%1", (long)result);
                    DialHandler.this.dialNumberOnDsiInstance(dsiInstanceID, telNumber, terminalID, listener, suppServiceHandler);
                }
            });
        }
    }

    private void dialNumberOnDsiInstance(final int dsiInstanceID, String telNumber, int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        this.getDsiAccess(dsiInstanceID).dialNumber(telNumber, terminalID, new DefaultDsiMeResponseListener(){

            public void responseDialNumber(int result, SuppServiceResponseStruct telSuppServResult) {
                suppServiceHandler.responseDialNumber(dsiInstanceID, result, telSuppServResult);
                if (listener != null) {
                    listener.responseDialNumber(result, telSuppServResult);
                }
            }
        });
    }

    void dialNumberFromCallStackEntry(final int dsiInstanceID, final CallStackEntry callStackEntry, final int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        PhoneDialCapability phoneDialCapability = this.phoneDialCapabilityMonitor.getPhoneDialCapability(dsiInstanceID);
        String phoneNumber = callStackEntry.getClNumber();
        if (!this.isDialingPossible(dsiInstanceID, phoneNumber, phoneDialCapability)) {
            // CarPlay calls in the cockpit: no phone of Audi's can dial; under CarPlay, CarPlay dials.
            if (CarPlayCallList.dialViaCarPlay(phoneNumber, listener)) {
                return;
            }
            this.emitResponseNoDialingCapability(phoneNumber, phoneDialCapability, listener);
        } else {
            this.placeOnHoldOrHangupHandler.requestHoldOrHangupCallsOnOtherInstancesIfNecessary(dsiInstanceID, terminalID, false, new IPlaceOnHoldOrHangupListener(){

                public void responseHoldOrHangupCallsOnOtherInstancesIfNecessary(int result) {
                    DialHandler.this.log.log(10000000, "[DialHandler.dialNumberFromCallStackEntry#responseHoldOrHangupCallsOnOtherInstancesIfNecessary] result=%1", (long)result);
                    DialHandler.this.dialNumberFromCallStackEntryOnDsiInstance(dsiInstanceID, callStackEntry, terminalID, listener, suppServiceHandler);
                }
            });
        }
    }

    private void dialNumberFromCallStackEntryOnDsiInstance(final int dsiInstanceID, CallStackEntry callStackEntry, int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        this.getDsiAccess(dsiInstanceID).dialNumberFromCallStackEntry(callStackEntry, terminalID, new DefaultDsiMeResponseListener(){

            public void responseDialNumber(int result, SuppServiceResponseStruct telSuppServResult) {
                suppServiceHandler.responseDialNumber(dsiInstanceID, result, telSuppServResult);
                if (listener != null) {
                    listener.responseDialNumber(result, telSuppServResult);
                }
            }
        });
    }

    void dialNumberFromDBEntry(final int dsiInstanceID, final String telNumber, final long telDBEntryId, final String telDBName, final short telPhoneType, final short telEntryType, final ResourceLocator telDBPicture, final int telDBPhoneNumberIndex, final int adbPhoneDataCount, final int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        PhoneDialCapability phoneDialCapability = this.phoneDialCapabilityMonitor.getPhoneDialCapability(dsiInstanceID);
        if (!this.isDialingPossible(dsiInstanceID, telNumber, phoneDialCapability)) {
            // CarPlay calls in the cockpit (fav1): no phone of Audi's can dial; under CarPlay, CarPlay dials.
            if (CarPlayCallList.dialViaCarPlay(telNumber, listener)) {
                return;
            }
            this.emitResponseNoDialingCapability(telNumber, phoneDialCapability, listener);
        } else {
            this.placeOnHoldOrHangupHandler.requestHoldOrHangupCallsOnOtherInstancesIfNecessary(dsiInstanceID, terminalID, false, new IPlaceOnHoldOrHangupListener(){

                public void responseHoldOrHangupCallsOnOtherInstancesIfNecessary(int result) {
                    DialHandler.this.log.log(10000000, "[DialHandler.dialNumberFromDBEntry#responseHoldOrHangupCallsOnOtherInstancesIfNecessary] result=%1", (long)result);
                    DialHandler.this.dialNumberFromDBEntryFromDsiInstance(dsiInstanceID, telNumber, telDBEntryId, telDBName, telPhoneType, telEntryType, telDBPicture, telDBPhoneNumberIndex, adbPhoneDataCount, terminalID, listener, suppServiceHandler);
                }
            });
        }
    }

    private void dialNumberFromDBEntryFromDsiInstance(final int dsiInstanceID, String telNumber, long telDBEntryId, String telDBName, short telPhoneType, short telEntryType, ResourceLocator telDBPicture, int telDBPhoneNumberIndex, int adbPhoneDataCount, int terminalID, final ITelCallHandlingResponseListener listener, final SuppServiceHandler suppServiceHandler) {
        this.getDsiAccess(dsiInstanceID).dialNumberFromDBEntry(telNumber, telDBEntryId, telDBName, telPhoneType, telEntryType, telDBPicture, telDBPhoneNumberIndex, adbPhoneDataCount, terminalID, new DefaultDsiMeResponseListener(){

            public void responseDialNumber(int result, SuppServiceResponseStruct telSuppServResult) {
                suppServiceHandler.responseDialNumber(dsiInstanceID, result, telSuppServResult);
                if (listener != null) {
                    listener.responseDialNumber(result, telSuppServResult);
                }
            }
        });
    }

    private boolean isDialingPossible(int dsiInstanceId, String phoneNumber, PhoneDialCapability phoneDialCapability) {
        DsiMeStateStruct deviceState = this.getDsiState(dsiInstanceId);
        boolean isEmergencyNumber = this.emergencyNumberExtractor.getEmergencyNumbers(deviceState).contains(phoneNumber);
        boolean result = isEmergencyNumber ? true : phoneDialCapability.getDialCapability() == DialCapability.TRUE_DIALING_POSSIBLE;
        return result;
    }

    private void emitResponseNoDialingCapability(String phoneNumber, PhoneDialCapability phoneDialCapability, ITelCallHandlingResponseListener listener) {
        this.log.log(1000000, "[DialHandler#emitResponseNoDialingCapability] Can't initiate call to %1: phoneDialCapability = %2", (Object)phoneNumber, (Object)phoneDialCapability);
        if (listener != null) {
            listener.responseDialNumber(258, null);
        }
    }
}
