/*
 * CarPlayNetwork - CarPlay calls in the cockpit (tel25): the iPhone's signal, registration and
 * operator for the cockpit's status bar, as Audi shows them for a Bluetooth phone.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. Audi's BAP properties (BapPropertySignalQuality, BapPropertyRegistrationState,
 * BapPropertyNetworkProvider) take these values from the Bluetooth phone only. Under CarPlay the
 * cockpit's phone (phone 2 on the A6, held as the hands-free phone by CarPlayPhoneGate) got
 * signal 0, "not registered" and no operator (A6, tel23 log: SIGNAL_QUALITY2 quality=0 from the
 * moment CarPlay came up). The values on phone 1 (0x28) under CarPlay are the car's own modem, not
 * the iPhone.
 * The iPhone reports them over iAP2 CommunicationsUpdate; Audi's dio_manager asks for them
 * (StartCommunicationsUpdates 0, 1, 2, 4, 5) and hands them to the HMI as
 * DSICarplayListener.updateTelephonyState(TelephonyState): signal 0..5 bars, registration
 * (DSICarplay.REGISTRATIONSTATE_*), airplane mode, operator name. CarPlayTelephonyWatch subscribes
 * to that attribute and puts it here; CarPlayKombiCall sends it to the held phone.
 *
 * Mapping (Audi's BAP data): signal as percent, 20 per bar (Audi's Bluetooth values on the A6: 20,
 * 40); registration home -> REGISTERED, roaming -> REGISTERED_ROAMING, searching ->
 * NOT_REGISTERED_SEARCHING, not registered -> NOT_REGISTERED_NOT_SEARCHING, denied ->
 * REGISTRATION_DENIED, emergency only -> EMERGENCY_CALLS_ONLY, unknown -> left as it is; airplane
 * mode -> no signal, not registered. The operator is the network provider (Audi fills it for a
 * Bluetooth phone from the register state's provider name); there is no service provider.
 * No classes of Audi's in here, so it is tested on a Mac.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

public final class CarPlayNetwork {
    /** Audi's RegistrationState values. */
    public static final int NOT_REGISTERED_NOT_SEARCHING = 0;
    public static final int REGISTERED = 1;
    public static final int NOT_REGISTERED_SEARCHING = 2;
    public static final int REGISTRATION_DENIED = 3;
    public static final int REGISTERED_ROAMING = 4;
    public static final int EMERGENCY_CALLS_ONLY = 6;
    /** No registration to send: the cockpit keeps what it shows. */
    public static final int KEEP = -1;

    /** What CarPlay reported last. */
    public static final class State {
        public final int bars;
        public final int registration;
        public final boolean airplane;
        public final String operator;

        public State(int bars, int registration, boolean airplane, String operator) {
            this.bars = bars;
            this.registration = registration;
            this.airplane = airplane;
            this.operator = operator == null ? "" : operator.trim();
        }

        /** Signal for Audi's SignalQuality.getInstanceWithPercents. */
        public int percents() {
            if (airplane || bars <= 0) {
                return 0;
            }
            return bars >= 5 ? 100 : bars * 20;
        }

        /** Audi's RegistrationState value, or KEEP. */
        public int bapRegistration() {
            if (airplane) {
                return NOT_REGISTERED_NOT_SEARCHING;
            }
            switch (registration) {
                case 1: return NOT_REGISTERED_NOT_SEARCHING;
                case 2: return NOT_REGISTERED_SEARCHING;
                case 3: return REGISTRATION_DENIED;
                case 4: return REGISTERED;
                case 5: return REGISTERED_ROAMING;
                case 6: return EMERGENCY_CALLS_ONLY;
                default: return KEEP;
            }
        }

        /** The operator for the cockpit, "" for none (airplane mode: none). */
        public String bapOperator() {
            return airplane ? "" : operator;
        }

        /** Tells a change from a repetition. */
        String key() {
            return percents() + "|" + bapRegistration() + "|" + bapOperator();
        }

        /** For the log: no operator name, its length only. */
        public String describe() {
            return bars + " bars (" + percents() + " %), registration " + registration + " -> " + bapRegistration()
                    + (airplane ? ", airplane mode" : "") + ", operator " + bapOperator().length() + " chars";
        }
    }

    private static volatile State current;
    private static String lastLog;

    private CarPlayNetwork() {
    }

    /** CarPlayTelephonyWatch, with what CarPlay reports. Never throws. */
    public static void set(int bars, int registration, boolean airplane, String operator) {
        try {
            State s = new State(bars, registration, airplane, operator);
            current = s;
            String line = s.describe();
            synchronized (CarPlayNetwork.class) {
                if (line.equals(lastLog)) {
                    return;
                }
                lastLog = line;
            }
            CarPlayPhoneProbe.note("network: carplay reports " + line);
        } catch (Throwable t) {
        }
    }

    /** CarPlay ended: what it reported no longer holds. */
    public static void clear() {
        current = null;
        synchronized (CarPlayNetwork.class) {
            lastLog = null;
        }
    }

    /** What CarPlay reported last, or null. */
    public static State current() {
        return current;
    }
}
