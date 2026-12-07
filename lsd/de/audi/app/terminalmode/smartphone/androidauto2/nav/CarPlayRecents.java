/*
 * CarPlayRecents - CarPlay calls in the cockpit, stage 4 (tel12): the iPhone's recents as
 * carplay_phone.so writes them, and what Audi's call list makes of them. No Audi classes here, so it
 * is tested on a Mac; CarPlayCallList turns the result into Audi's call stack entries.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The file (/tmp/carplay_lists, UTF-8, see src/carplay_phone/cp_lists.h):
 *   cplists TAB 1 TAB cycle
 *   R TAB index TAB type TAB service TAB occurrences TAB unix-seconds TAB remote TAB name TAB label
 *   F TAB index TAB 0 TAB service TAB 0 TAB 0 TAB remote TAB name TAB label
 *   end TAB recents TAB favorites
 * A file without its end line, or with counts that do not match, is not taken.
 *
 * What the cockpit shows, as Audi's CombinedCallStackRow does for a Bluetooth entry:
 * - type: Audi's clEntryType 0 dialed, 1 received, 2 missed (iAP2 2 outgoing, 1 incoming, 3 missed);
 * - name: the contact name; iOS sends the formatted number as the name of an unknown caller, which
 *   would show the number twice, so a name made only of number characters counts as no name;
 * - number: the RemoteID without spaces and Unicode direction marks; it is what CarPlay dials;
 * - count: iOS combines repeated calls into one entry with an occurrence count; Audi counts the
 *   entries of a group, so an entry goes in as that many copies;
 * - time: iOS sends Unix seconds (UTC). Audi's call list wants the car's local wall time in
 *   year..second (it reads them back with a GregorianCalendar and compares with the cockpit time,
 *   getKombiTime, which is that local wall time too). The local offset comes from Audi's clock
 *   (ISysServices.clock(): localTime - utcTime, the zone and summer time set in the car); the
 *   system clock of the unit is no help, it stood at 1970 on the A6 (tel14). Without Audi's clock
 *   a plausible system clock gives the offset (cockpit minus system time, to 15 minutes); without
 *   either the entry has no time, which Audi shows as no date rather than a wrong one.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.UnsupportedEncodingException;
import java.util.ArrayList;
import java.util.Calendar;
import java.util.GregorianCalendar;
import java.util.List;
import java.util.TimeZone;

public final class CarPlayRecents {
    /** Audi's CallStackEntry.clEntryType. */
    public static final int AUDI_DIALED = 0;
    public static final int AUDI_RECEIVED = 1;
    public static final int AUDI_MISSED = 2;
    /** Most copies of one entry (iOS counts up to 255). */
    static final int MAX_COPIES = 20;

    private CarPlayRecents() {
    }

    /** One entry of the file. */
    public static final class Entry {
        public final boolean favorite;
        public final int index;
        public final int type;
        public final int service;
        public final int occurrences;
        public final long timestamp;
        public final String remote;
        public final String name;
        public final String label;

        Entry(boolean favorite, int index, int type, int service, int occurrences, long timestamp, String remote,
                String name, String label) {
            this.favorite = favorite;
            this.index = index;
            this.type = type;
            this.service = service;
            this.occurrences = occurrences;
            this.timestamp = timestamp;
            this.remote = remote;
            this.name = name;
            this.label = label;
        }
    }

    /** The whole file. */
    public static final class Lists {
        public final int cycle;
        public final Entry[] recents;
        public final Entry[] favorites;

        Lists(int cycle, Entry[] recents, Entry[] favorites) {
            this.cycle = cycle;
            this.recents = recents;
            this.favorites = favorites;
        }

        /** For the log: counts only, no names or numbers. */
        public String describe() {
            int copies = 0;
            for (int i = 0; i < recents.length; i++) {
                copies += copies(recents[i]);
            }
            return "recents " + recents.length + " (" + copies + " calls), favorites " + favorites.length + ", cycle "
                    + cycle;
        }
    }

    /** The file's bytes -> lists, or null if it is not complete. */
    public static Lists parse(byte[] data) {
        if (data == null) {
            return null;
        }
        String text;
        try {
            text = new String(data, "UTF-8");
        } catch (UnsupportedEncodingException e) {
            return null;
        }
        List recents = new ArrayList();
        List favorites = new ArrayList();
        int cycle = -1;
        boolean ended = false;
        int start = 0;
        while (start < text.length()) {
            int nl = text.indexOf('\n', start);
            if (nl < 0) {
                return null; // the last line has no newline: not the whole file
            }
            String line = text.substring(start, nl);
            start = nl + 1;
            if (ended) {
                return null;
            }
            String[] f = fields(line);
            try {
                if (f[0].equals("cplists")) {
                    if (f.length != 3 || !f[1].equals("1") || cycle >= 0) {
                        return null;
                    }
                    cycle = Integer.parseInt(f[2]);
                } else if (f[0].equals("R") || f[0].equals("F")) {
                    if (f.length != 9 || cycle < 0) {
                        return null;
                    }
                    boolean fav = f[0].equals("F");
                    Entry e = new Entry(fav, Integer.parseInt(f[1]), Integer.parseInt(f[2]), Integer.parseInt(f[3]),
                            Integer.parseInt(f[4]), Long.parseLong(f[5]), f[6], f[7], f[8]);
                    (fav ? favorites : recents).add(e);
                } else if (f[0].equals("end")) {
                    if (f.length != 3 || cycle < 0 || Integer.parseInt(f[1]) != recents.size()
                            || Integer.parseInt(f[2]) != favorites.size()) {
                        return null;
                    }
                    ended = true;
                } else {
                    return null;
                }
            } catch (NumberFormatException e) {
                return null;
            }
        }
        if (!ended) {
            return null;
        }
        return new Lists(cycle, (Entry[]) recents.toArray(new Entry[recents.size()]),
                (Entry[]) favorites.toArray(new Entry[favorites.size()]));
    }

    /**
     * The line split at every tab, empty fields kept. Own code: the HMI's IBM J9 runs Foundation 1.1
     * (-jcl:foun11), which has no String.split (NoSuchMethodError on the A6, tel13).
     */
    static String[] fields(String line) {
        List out = new ArrayList();
        int start = 0;
        while (true) {
            int tab = line.indexOf('\t', start);
            if (tab < 0) {
                out.add(line.substring(start));
                break;
            }
            out.add(line.substring(start, tab));
            start = tab + 1;
        }
        return (String[]) out.toArray(new String[out.size()]);
    }

    /** iAP2 recents type -> Audi's clEntryType. */
    public static int audiType(int iap2Type) {
        switch (iap2Type) {
            case 1: return AUDI_RECEIVED;
            case 3: return AUDI_MISSED;
            default: return AUDI_DIALED; // 2 outgoing, and 0 "other" as Audi shows an unknown type
        }
    }

    /**
     * For the log (tel23), one line per entry, never a name or a number: kind, service, count, the
     * local time, the shape of the number, whether there is a name, and which earlier entry has the
     * same number. Audi's call list puts all entries with the same number into one row
     * (TelRevoCallStackSorter.findGroup), so "same number as entry k" means "no row of its own".
     */
    public static String[] describeEntries(Entry[] recents, long offsetMs) {
        String[] out = new String[recents == null ? 0 : recents.length];
        for (int i = 0; i < out.length; i++) {
            Entry e = recents[i];
            String number = dialable(e.remote);
            int same = -1;
            for (int k = 0; k < i && number.length() > 0; k++) {
                if (number.equals(dialable(recents[k].remote))) {
                    same = k;
                    break;
                }
            }
            int[] t = fields(e.timestamp, offsetMs);
            String time = t[0] == 0 ? "no time" : two(t[2]) + "." + two(t[1]) + ". " + two(t[3]) + ":" + two(t[4]);
            String nameShape = e.name == null || e.name.trim().length() == 0 ? "no name"
                    : displayName(e) == null ? "name is the number" : "a name";
            out[i] = "entry " + e.index + ": " + typeName(e.type) + ", " + serviceName(e.service) + ", x" + e.occurrences
                    + ", " + time + ", number " + shape(e.remote) + ", " + nameShape + ", label "
                    + (e.label == null ? 0 : e.label.length()) + " chars, "
                    + (number.length() == 0 ? "no number: a row of its own" : same < 0 ? "a row of its own"
                            : "same number as entry " + recents[same].index + ": shown in that row");
        }
        return out;
    }

    static String typeName(int t) {
        return t == 1 ? "incoming" : t == 2 ? "outgoing" : t == 3 ? "missed" : "type " + t;
    }

    static String serviceName(int s) {
        return s == 1 ? "phone" : s == 2 ? "facetime audio" : s == 3 ? "facetime video" : s == 0 ? "service 0 (other)" : "service " + s;
    }

    /** The number's shape: "+13 digits", "11 digits", "24 chars: letters @", "none". */
    static String shape(String remote) {
        if (remote == null || remote.length() == 0) {
            return "none";
        }
        int digits = 0, letters = 0, other = 0;
        boolean plus = false, at = false;
        for (int i = 0; i < remote.length(); i++) {
            char c = remote.charAt(i);
            if (c >= '0' && c <= '9') {
                digits++;
            } else if (i == 0 && c == '+') {
                plus = true;
            } else if (c == '@') {
                at = true;
            } else if (Character.isLetter(c)) {
                letters++;
            } else if (!Character.isWhitespace(c) && !isDirectionMark(c)) {
                other++;
            }
        }
        if (letters == 0 && !at) {
            return (plus ? "+" : "") + digits + " digits" + (other > 0 ? " and " + other + " signs" : "");
        }
        return remote.length() + " chars: " + (letters > 0 ? letters + " letters " : "") + (at ? "@ " : "") + digits + " digits";
    }

    private static String two(int v) {
        return v < 10 ? "0" + v : String.valueOf(v);
    }

    /** How many of Audi's entries this one stands for. */
    public static int copies(Entry e) {
        if (e.occurrences <= 1) {
            return 1;
        }
        return e.occurrences > MAX_COPIES ? MAX_COPIES : e.occurrences;
    }

    /** The number to show and to dial: no spaces, no Unicode direction marks. Handles (mail) stay. */
    public static String dialable(String remote) {
        if (remote == null) {
            return "";
        }
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < remote.length(); i++) {
            char c = remote.charAt(i);
            if (Character.isWhitespace(c) || c == ' ' || isDirectionMark(c)) {
                continue;
            }
            b.append(c);
        }
        return b.toString();
    }

    /** The name Audi shows above the number; null when there is none or it is only a formatted number. */
    public static String displayName(Entry e) {
        String n = e.name == null ? "" : e.name.trim();
        if (n.length() == 0 || looksLikeNumber(n)) {
            return null;
        }
        return n;
    }

    static boolean looksLikeNumber(String s) {
        boolean digit = false;
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c >= '0' && c <= '9') {
                digit = true;
            } else if ("+ ()-./*#,".indexOf(c) < 0 && c != ' ' && c != '‑' && !isDirectionMark(c)) {
                return false;
            }
        }
        return digit;
    }

    private static boolean isDirectionMark(char c) {
        return (c >= '‎' && c <= '‏') || (c >= '‪' && c <= '‮') || (c >= '⁦' && c <= '⁩');
    }

    /** No local offset known: entries get no time. */
    public static final long NO_OFFSET = Long.MIN_VALUE;
    /** A system clock before 2020-01-01 is not set (the A6 boots at 1970). */
    static final long PLAUSIBLE_SYSTEM_MS = 1577836800000L;
    private static final long QUARTER_HOUR_MS = 15L * 60L * 1000L;
    private static final TimeZone UTC = TimeZone.getTimeZone("GMT");

    /**
     * The car's local time minus UTC in ms. From Audi's clock when it is adjusted and has both times
     * (adjusted, localTime, utcTime as its properties hand them out: Boolean, Long, Long); else from a
     * plausible system clock (kombiMs - systemMs, to the nearest quarter hour); else NO_OFFSET.
     */
    public static long localOffset(Object adjusted, Object localTime, Object utcTime, long kombiMs, long systemMs) {
        if (Boolean.TRUE.equals(adjusted) && localTime instanceof Long && utcTime instanceof Long) {
            // the two properties are not read at one instant: 59 min instead of 60 on the A6 (tel15)
            return toQuarterHour(((Long) localTime).longValue() - ((Long) utcTime).longValue());
        }
        if (systemMs >= PLAUSIBLE_SYSTEM_MS) {
            return toQuarterHour(kombiMs - systemMs);
        }
        return NO_OFFSET;
    }

    /** Time zone offsets are whole quarter hours. */
    static long toQuarterHour(long d) {
        long q = (d >= 0L ? d + QUARTER_HOUR_MS / 2L : d - QUARTER_HOUR_MS / 2L) / QUARTER_HOUR_MS;
        return q * QUARTER_HOUR_MS;
    }

    /**
     * year, month (1..12), day, hour, minute, second of the entry in the car's local wall time, for
     * Audi's CallStackEntry. All 0 without a timestamp or offset, which Audi treats as "no time".
     */
    public static int[] fields(long unixSeconds, long offsetMs) {
        int[] r = new int[6];
        if (unixSeconds <= 0L || offsetMs == NO_OFFSET) {
            return r;
        }
        GregorianCalendar c = new GregorianCalendar(UTC);
        c.setTimeInMillis(unixSeconds * 1000L + offsetMs);
        r[0] = c.get(Calendar.YEAR);
        r[1] = c.get(Calendar.MONTH) + 1;
        r[2] = c.get(Calendar.DAY_OF_MONTH);
        r[3] = c.get(Calendar.HOUR_OF_DAY);
        r[4] = c.get(Calendar.MINUTE);
        r[5] = c.get(Calendar.SECOND);
        return r;
    }
}
