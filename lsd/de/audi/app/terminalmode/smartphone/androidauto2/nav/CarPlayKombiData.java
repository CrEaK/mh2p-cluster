/*
 * CarPlayKombiData - the BAP objects CarPlayKombiCall sends to the cockpit for CarPlay's calls,
 * built with Audi's own builders as Audi's BapPropertyCallLists builds them for a Bluetooth call
 * (P2711): the call state, type SINGLE_VOICE_CALL, options with "accept" possible for a ringing call
 * and nothing else (Audi adds "hold" for an active Bluetooth call; CarPlay cannot hold from here
 * yet); info with name, number, kind UNKNOWN and the default picture; extended options without
 * "reject with SMS".
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.atip.interapp.combi.bap.phone.data.AudioSink;
import de.audi.atip.interapp.combi.bap.phone.data.MobileDataNetworkType;
import de.audi.atip.interapp.combi.bap.phone.data.MobileNetworkType;
import de.audi.atip.interapp.combi.bap.phone.data.RegistrationState;
import de.audi.atip.interapp.combi.bap.phone.data.SignalQuality;
import de.audi.atip.interapp.combi.bap.phone.data.providers.NetworkProvider;
import de.audi.atip.interapp.combi.bap.phone.data.providers.ServiceProvider;
import de.audi.atip.interapp.combi.bap.phone.data.ExtendedCallOptions;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneBookName;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneKind;
import de.audi.atip.interapp.combi.bap.phone.data.PhoneNumber;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CallOptions;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CallState;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CallType;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CurrentCallsInfo;
import de.audi.atip.interapp.combi.bap.phone.data.callinfo.CurrentCallsState;
import de.audi.atip.utils.generics.GList;
import de.audi.atip.utils.generics.Generics;

public final class CarPlayKombiData {
    private CarPlayKombiData() {
    }

    /** The facades extend this and add the three calls into their cockpit connector. */
    public abstract static class Sender implements CarPlayKombiCall.Out {
        public Object callStates(int[] bapStates, boolean[] accept) {
            GList list = Generics.newArrayList();
            for (int i = 0; i < bapStates.length; i++) {
                CallOptions.Builder options = CallOptions.builder();
                options.setAcceptCallPossible(accept[i]);
                CurrentCallsState.Builder b = CurrentCallsState.builder();
                b.setState(state(bapStates[i]));
                b.setType(CallType.SINGLE_VOICE_CALL);
                b.setOptions(options.build());
                list.add(b.build());
            }
            return list;
        }

        private static CallState state(int bapState) {
            switch (bapState) {
                case CarPlayKombiCall.RINGING_WAITING: return CallState.RINGING_WAITING;
                case CarPlayKombiCall.ACTIVE: return CallState.ACTIVE;
                case CarPlayKombiCall.DIALING: return CallState.DIALING;
                case CarPlayKombiCall.ON_HOLD: return CallState.ON_HOLD;
                default: return CallState.IDLE;
            }
        }

        public Object callInfos(String[] names, String[] numbers) {
            GList list = Generics.newArrayList();
            for (int i = 0; i < names.length; i++) {
                CurrentCallsInfo.Builder b = CurrentCallsInfo.builder();
                b.setName(PhoneBookName.withName(names[i]));
                b.setNumber(PhoneNumber.withNumber(numbers[i]));
                b.setType(PhoneKind.UNKNOWN);
                b.setCallType(CallType.SINGLE_VOICE_CALL);
                b.setDefaultPicture();
                list.add(b.build());
            }
            return list;
        }

        public Object callExt(int n) {
            GList list = Generics.newArrayList();
            for (int i = 0; i < n; i++) {
                ExtendedCallOptions.Builder b = ExtendedCallOptions.builder();
                b.setRejectWithSmsPossible(false);
                list.add(b.build());
            }
            return list;
        }

        public Object none() {
            return Generics.newArrayList();
        }

        public Object signalOf(int percents) {
            return SignalQuality.getInstanceWithPercents(percents);
        }

        public Object[] registrationOf(int bapRegistration) {
            RegistrationState s;
            switch (bapRegistration) {
                case CarPlayNetwork.REGISTERED: s = RegistrationState.REGISTERED; break;
                case CarPlayNetwork.NOT_REGISTERED_SEARCHING: s = RegistrationState.NOT_REGISTERED_SEARCHING; break;
                case CarPlayNetwork.REGISTRATION_DENIED: s = RegistrationState.REGISTRATION_DENIED; break;
                case CarPlayNetwork.REGISTERED_ROAMING: s = RegistrationState.REGISTERED_ROAMING; break;
                case CarPlayNetwork.EMERGENCY_CALLS_ONLY: s = RegistrationState.EMERGENCY_CALLS_ONLY; break;
                default: s = RegistrationState.NOT_REGISTERED_NOT_SEARCHING; break;
            }
            return new Object[] { s, MobileNetworkType.UNKNOWN, MobileDataNetworkType.NO_DATA_SERVICE };
        }

        public Object[] providerOf(String operator) {
            boolean named = operator != null && operator.length() > 0;
            NetworkProvider.Builder n = NetworkProvider.builder();
            n.setName(named ? operator : "");
            n.setNameAvailable(named);
            ServiceProvider.Builder s = ServiceProvider.builder();
            s.setName("");
            s.setNameAvailable(false);
            return new Object[] { n.build(), s.build() };
        }

        public Object noSink() {
            return AudioSink.NO_CURRENT_AUDIO_SINK;
        }

        public Object noSinks() {
            return Generics.newHashSet();
        }
    }
}
