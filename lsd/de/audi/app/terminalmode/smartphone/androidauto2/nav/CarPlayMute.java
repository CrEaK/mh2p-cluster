/*
 * CarPlayMute - CarPlay calls in the cockpit, mute (tel18): "Mikrofon stumm" in the cockpit's call
 * menu mutes a CarPlay call.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. Audi's listener of the mute entry (MicMuteStateChoiceListener, model 300975) asks the Bluetooth
 * phone that leads the call; under CarPlay there is none, and Audi's CarPlay interface (DSICarplay)
 * has no mute. The iPhone mutes the frontmost call when the accessory sends the iAP2 message
 * MuteStatusUpdate, which only carplay_phone.so can send (see src/carplay_phone/carplay_phone.c).
 *
 * How.
 * - pressed(): the shadowed listener, on Audi's phone thread, while the cockpit shows a CarPlay call.
 *   The wish is the opposite of what the model shows. It goes into /tmp/carplay_phone_cmd in one
 *   write (/tmp is RAM), and the model shows it at once. Without an accepted Identify that announces
 *   MuteStatusUpdate (carplay_phone.so's state file) nothing is written and Audi's own path runs as
 *   before.
 * - poll(): CarPlayCallFeeder's timer, twice a second, reads /tmp/carplay_phone_state:
 *   - the command was sent: logged with the time it waited (carplay_phone.so sends only together with
 *     one of Audi's own outgoing messages);
 *   - the iPhone reported its MuteStatus (also after muting on the CarPlay screen): the model follows,
 *     unless a command is still on its way (the report is older than the wish);
 *   - a command not sent within GIVE_UP_MS is withdrawn, and the model shows the old state again;
 *   - a call begins: the model shows "not muted" (iOS starts every call unmuted); the call is over:
 *     the model gets back the value it had before the call.
 * The model: MIC_MUTE_STATE_CHOICE 300975, 1 muted, 0 not muted (Audi's MicMuteStateModelHandler and
 * TelAudioManager: DSI state 0 is "mute on"). The log gets states and times only.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;

public final class CarPlayMute {
    static final int MUTED = 1;
    static final int NOT_MUTED = 0;
    /** How long a command may wait for carplay_phone.so to send it. */
    static final long GIVE_UP_MS = 3000L;
    static final int MAX_FILE = 256;

    static String cmdFile = "/tmp/carplay_phone_cmd";
    static String stateFile = "/tmp/carplay_phone_state";

    /** The cockpit's model 300975. */
    public interface Mic {
        /** The model's value, -1 if it cannot be read. */
        int get();

        void set(int value);
    }

    /** carplay_phone.so's state file. */
    static final class State {
        final int cycle;
        final boolean avail;
        final long sentSeq;
        final int sentValue;
        final long reports;
        final int reported;

        State(int cycle, boolean avail, long sentSeq, int sentValue, long reports, int reported) {
            this.cycle = cycle;
            this.avail = avail;
            this.sentSeq = sentSeq;
            this.sentValue = sentValue;
            this.reports = reports;
            this.reported = reported;
        }
    }

    // all under the class lock
    private static State last;          // the state file as poll() last read it
    private static long seq;            // the last command written
    private static boolean inCall;
    private static boolean ready;       // in this call the state was available and the model set up
    private static int before = -1;     // the model before the call
    private static boolean touched;     // we wrote the model in this call
    private static boolean pending;     // a command is written and not yet seen as sent
    private static long pendingSince;
    private static int pendingTarget;
    private static int pendingFrom;
    private static int cycle = -1;
    private static long reports = -1L;

    private CarPlayMute() {
    }

    /**
     * The file's text for one command: value MUTED, NOT_MUTED, or -1 for "withdrawn". The format is
     * carplay_phone.so's (cp_parse_command).
     */
    static String command(long seq, int value, long now) {
        return "cpcmd\t1\nmute\t" + seq + "\t" + (value == MUTED ? "1" : value == NOT_MUTED ? "0" : "-") + "\t" + now + "\nend\n";
    }

    /** The state file's content, null unless it is whole and well-formed (cp_format_state). */
    static State parse(byte[] data) {
        if (data == null) {
            return null;
        }
        String text;
        try {
            text = new String(data, "UTF-8");
        } catch (Exception e) {
            return null;
        }
        int cycle = -1;
        State s = null;
        boolean ended = false;
        int start = 0;
        int line = 0;
        try {
            while (start < text.length()) {
                int nl = text.indexOf('\n', start);
                if (nl < 0 || ended) {
                    return null; // the last line has no newline, or a line after "end"
                }
                String[] f = CarPlayRecents.fields(text.substring(start, nl));
                start = nl + 1;
                if (line == 0) {
                    if (f.length != 3 || !f[0].equals("cpstate") || !f[1].equals("1")) {
                        return null;
                    }
                    cycle = Integer.parseInt(f[2]);
                } else if (line == 1) {
                    if (f.length != 6 || !f[0].equals("mute")) {
                        return null;
                    }
                    int avail = Integer.parseInt(f[1]);
                    int sentValue = Integer.parseInt(f[3]);
                    int reported = Integer.parseInt(f[5]);
                    if (avail < 0 || avail > 1 || sentValue < -1 || sentValue > 1 || reported < -1 || reported > 1) {
                        return null;
                    }
                    s = new State(cycle, avail == 1, Long.parseLong(f[2]), sentValue, Long.parseLong(f[4]), reported);
                } else if (line == 2) {
                    if (f.length != 1 || !f[0].equals("end")) {
                        return null;
                    }
                    ended = true;
                }
                line++;
            }
        } catch (NumberFormatException e) {
            return null;
        }
        return ended && cycle >= 0 ? s : null;
    }

    /**
     * The mute entry was pressed while the cockpit shows a CarPlay call (callShown). shownValue is the
     * model's value as Audi's listener read it. True: the wish is on its way to the iPhone and the
     * model shows it; Audi's Bluetooth request is not needed. False: nothing done, Audi's path runs.
     * Audi's phone thread; never throws.
     */
    public static synchronized boolean pressed(int shownValue, boolean callShown, Mic mic, long now) {
        try {
            if (!callShown || mic == null) {
                return false;
            }
            State s = last;
            if (s == null || !s.avail) {
                note("mute: pressed in a carplay call, but " + (s == null ? "carplay_phone.so wrote no state"
                        : "the iphone accepted no Identify with MuteStatusUpdate") + ", left to audi");
                return false;
            }
            if (!inCall) {
                begin(mic); // pressed before the first poll of this call
            }
            int target = shownValue == MUTED ? NOT_MUTED : MUTED;
            if (seq == 0L) {
                seq = now % 100000000L; // not 1 again after a restart of the HMI alone
            }
            seq++;
            if (!write(cmdFile, command(seq, target, now))) {
                note("mute: command file not written, left to audi");
                return false;
            }
            if (!pending) {
                pendingFrom = shownValue == MUTED ? MUTED : NOT_MUTED;
            }
            pending = true;
            pendingSince = now;
            pendingTarget = target;
            mic.set(target);
            touched = true;
            note("mute: cockpit asks for " + word(target) + " (command " + seq + ")");
            return true;
        } catch (Throwable t) {
            note("mute: " + t);
            return false;
        }
    }

    /** CarPlayCallFeeder's tick. callShown: the cockpit shows a CarPlay call. Never throws. */
    static synchronized void poll(boolean callShown, Mic mic, long now) {
        try {
            if (!callShown) {
                if (inCall) {
                    endCall(mic);
                }
                return;
            }
            State s = parse(read(stateFile));
            last = s;
            if (!inCall) {
                begin(mic);
            }
            if (s == null || !s.avail || mic == null) {
                return;
            }
            if (!ready) {
                // iOS starts every call unmuted
                ready = true;
                cycle = s.cycle;
                reports = s.reports;
                if (before != NOT_MUTED && !pending) {
                    mic.set(NOT_MUTED);
                    touched = true;
                }
                note("mute: carplay call begins, cockpit shows not muted (model was " + before + ")");
            }
            if (s.cycle != cycle) {
                cycle = s.cycle; // a new Identify during the call: its counters start anew
                reports = s.reports;
            }
            if (pending && s.sentSeq == seq && s.sentValue == pendingTarget) {
                pending = false;
                note("mute: " + word(pendingTarget) + " sent to the iphone, seen " + (now - pendingSince) + " ms after the press");
            }
            if (s.reports != reports) {
                reports = s.reports;
                if (pending) {
                    note("mute: the iphone reports " + reportWord(s.reported) + ", older than the wish, not shown");
                } else if (s.reported >= 0) {
                    int v = s.reported == 1 ? MUTED : NOT_MUTED;
                    boolean change = mic.get() != v;
                    if (change) {
                        mic.set(v);
                        touched = true;
                    }
                    note("mute: the iphone reports " + reportWord(s.reported) + (change ? ", cockpit follows" : ""));
                }
            }
            if (pending && now - pendingSince >= GIVE_UP_MS) {
                pending = false;
                write(cmdFile, command(seq, -1, now));
                mic.set(pendingFrom);
                note("mute: " + word(pendingTarget) + " not sent within " + GIVE_UP_MS
                        + " ms (carplay_phone.so had no outgoing message to send it with), withdrawn, cockpit shows "
                        + word(pendingFrom) + " again");
            }
        } catch (Throwable t) {
            note("mute: " + t);
        }
    }

    private static void begin(Mic mic) {
        inCall = true;
        ready = false;
        touched = false;
        pending = false;
        before = mic == null ? -1 : mic.get();
    }

    private static void endCall(Mic mic) {
        inCall = false;
        if (pending) {
            pending = false;
            new File(cmdFile).delete();
            note("mute: call over before the command was sent, withdrawn");
        }
        if (touched && mic != null && before >= 0 && mic.get() != before) {
            mic.set(before);
            note("mute: call over, model back to " + before);
        }
        touched = false;
        ready = false;
    }

    private static String word(int value) {
        return value == MUTED ? "mute" : "unmute";
    }

    private static String reportWord(int reported) {
        return reported == 1 ? "muted" : reported == 0 ? "not muted" : "nothing";
    }

    /** The file's content, null if it is not there, empty or too long. */
    private static byte[] read(String path) {
        try {
            File f = new File(path);
            long len = f.length();
            if (len <= 0L || len > MAX_FILE) {
                return null;
            }
            byte[] b = new byte[(int) len];
            FileInputStream in = new FileInputStream(f);
            try {
                int off = 0;
                while (off < b.length) {
                    int n = in.read(b, off, b.length - off);
                    if (n < 0) {
                        return null; // shorter than a moment ago: being rewritten
                    }
                    off += n;
                }
            } finally {
                in.close();
            }
            return b;
        } catch (Throwable t) {
            return null;
        }
    }

    /** One write, so carplay_phone.so reads the whole command or a prefix without its "end" line. */
    private static boolean write(String path, String text) {
        try {
            FileOutputStream out = new FileOutputStream(path);
            try {
                out.write(text.getBytes("UTF-8"));
            } finally {
                out.close();
            }
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
