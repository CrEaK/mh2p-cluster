/*
 * CarPlayCallList - CarPlay calls in the cockpit, stage 4 (tel12): the iPhone's recents in the
 * cockpit's call list, and dialing one of them through CarPlay.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. The cockpit's call list (model 301016, TelRevoCallStackModelHandler) shows the call stack of
 * the phone instance in focus, which Audi's TelRevoCallStackManager fills from the Bluetooth phone
 * book only; under CarPlay it is empty ("Es sind keine Anrufe vorhanden."). carplay_phone.so in
 * dio_manager asks the iPhone for its recents over iAP2 and writes them to /tmp/carplay_lists.
 *
 * How.
 * - CarPlayCallFeeder's timer calls poll() twice a second. While CarPlay is the active smartphone
 *   device (301401 == 1) it reads the file (a few KB in RAM) and compares the bytes with the last
 *   read: carplay_phone.so writes it in place (no rename on /dev/shmem, A6 tel12), so a read can
 *   catch it half-written, which CarPlayRecents rejects; the next read then gets the whole file.
 *   A changed, complete file becomes Audi's call stack groups: CallStackEntry
 *   objects (CarPlayRecents decides type, name, number, copies and time) grouped by Audi's own
 *   TelRevoCallStackSorter, as the manager does for Bluetooth.
 * - The shadowed TelRevoCallStackManager hands shown(...) to its listeners instead of the Bluetooth
 *   groups: the CarPlay list while one is set, else Audi's own. Setting or clearing the list makes
 *   it tell every listener again, for every phone instance, so the instance in focus shows it
 *   whichever it is. Building and telling run in Audi's phone thread (enqueueInternalJob).
 * - A missing file while CarPlay runs keeps the last list: carplay_phone.so deletes it on every
 *   iAP2 Identify, and the phone sends a list only when it changes. When CarPlay ends, the list is
 *   cleared and Audi's Bluetooth lists come back.
 * - The file of the last connection is not shown again: it stays in /tmp until the ignition is off,
 *   and wired CarPlay runs its iAP2 session outside dio_manager, so carplay_phone.so neither deletes
 *   nor rewrites it then (A6 tel27: cable after wireless showed the wireless list, three calls by
 *   cable never reached it). poll() notes the file's time and length when CarPlay ends and skips it
 *   until carplay_phone.so writes it anew (a new connection through dio_manager, or a new list).
 *   A gap under 3 s is no new connection (A6 tel1: CarPlay flickered off and on for 1 s), the
 *   file stays shown.
 * - Dialing: the shadowed DialHandler asks dialViaCarPlay() first. While CarPlay runs, the number
 *   goes to Audi's own CarPlay path ITerminalModeUpdateService.callNumberViaTM, which sends
 *   requestUI("tel:" + number) to the iPhone, and the caller gets "dialed" (result 0), so Audi
 *   closes the call-list popup as after a Bluetooth dial.
 * The log has counts, instances and lengths, never names or numbers.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.app.phone.common.dsi.mobileequipment.ITelCallHandlingResponseListener;
import de.audi.app.phone.revo.callstack.IClusterCallStackPopupService;
import de.audi.app.phone.revo.callstack.TelRevoCallStackGroup;
import de.audi.app.phone.revo.callstack.TelRevoCallStackManager;
import de.audi.app.phone.revo.callstack.TelRevoCallStackSorter;
import de.audi.atip.interapp.terminalmode.ITerminalModeUpdateService;
import de.audi.mib.system.ISysServices;
import de.audi.mib.system.clock.IClock;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.Arrays;
import java.util.HashSet;
import org.dsi.ifc.telephoneng.CallStackEntry;

public final class CarPlayCallList {
    /**
     * The phone instance Audi's phone components have in focus when no Bluetooth phone is there, as
     * under CarPlay (TelephoneDeviceFocusManager; A6, tel14). The shadowed call list and its history
     * keep groups for it, which only the shadowed manager sends.
     */
    public static final int NO_PHONE_IN_FOCUS = -1;

    static String listsFile = "/tmp/carplay_lists";
    static final int MAX_FILE = 64 * 1024;

    /** The CarPlay list Audi's manager shows instead of its own; null: Audi's own lists. */
    private static volatile TelRevoCallStackGroup[] carplayGroups;
    /** The numbers of that list's entries, as they stand in the entries; null with carplayGroups. */
    private static volatile HashSet carplayNumbers;
    private static volatile TelRevoCallStackManager manager;
    /** The local offset the last list was built with (for the log). */
    private static volatile long lastOffset = CarPlayRecents.NO_OFFSET;

    // poll() state, feeder thread only
    private static boolean active;
    private static byte[] lastContent;
    private static boolean wasCarplay;
    /** Time and length of the file when CarPlay last ended; staleLength -1: none to skip. */
    private static long staleModified;
    private static long staleLength = -1L;
    private static boolean notedStale;
    private static long endedAt;
    static final long FLICKER_MS = 3000L;
    private static boolean warnedNoManager;

    private CarPlayCallList() {
    }

    /** Audi's call stack manager, from the shadow's constructor. */
    public static void register(TelRevoCallStackManager m) {
        manager = m;
        // tel19: the ringing CarPlay call goes to the cockpit from Audi's phone thread
        CarPlayKombiCall.runner = new CarPlayKombiCall.Runner() {
            public boolean run(Runnable job) {
                TelRevoCallStackManager now = manager;
                if (now == null) {
                    return false;
                }
                now.enqueueInternalJob(job);
                return true;
            }
        };
        note("call list: audi's call stack manager registered");
    }

    /** What the manager hands out: the CarPlay list while one is set, else Audi's groups as they are. */
    public static TelRevoCallStackGroup[] shown(TelRevoCallStackGroup[] audi) {
        TelRevoCallStackGroup[] g = carplayGroups;
        return g != null ? g : audi;
    }

    /** CarPlayCallFeeder's timer, twice a second. Never throws. */
    static void poll(boolean carplay) {
        try {
            if (!carplay) {
                if (wasCarplay) {
                    wasCarplay = false;
                    File f = new File(listsFile);
                    long len = f.length();
                    staleLength = len > 0L ? len : -1L;
                    staleModified = len > 0L ? f.lastModified() : 0L;
                    notedStale = false;
                    endedAt = System.currentTimeMillis();
                }
                lastContent = null;
                if (active) {
                    active = false;
                    publish(null, "carplay ended, audi's lists again");
                }
                return;
            }
            if (!wasCarplay) {
                wasCarplay = true;
                long gap = System.currentTimeMillis() - endedAt;
                if (staleLength >= 0L && gap >= 0L && gap < FLICKER_MS) {
                    staleLength = -1L; // carplay flickered, same connection
                }
            }
            File f = new File(listsFile);
            long len = f.length();
            if (len <= 0L) {
                return; // no file (yet, or deleted at a new Identify), or caught empty: keep what is shown
            }
            if (staleLength >= 0L) {
                if (len == staleLength && f.lastModified() == staleModified) {
                    if (!notedStale) {
                        notedStale = true;
                        note("call list: " + listsFile + " is from the last connection, not shown (wired: no lists)");
                    }
                    return;
                }
                staleLength = -1L;
            }
            if (len > MAX_FILE) {
                note("call list: " + listsFile + " has " + len + " bytes, not read");
                return;
            }
            byte[] content = read(f, (int) len);
            if (Arrays.equals(content, lastContent)) {
                return;
            }
            lastContent = content;
            CarPlayRecents.Lists lists = CarPlayRecents.parse(content);
            if (lists == null) {
                note("call list: " + listsFile + " incomplete (" + content.length + " bytes), waiting for the next read");
                return;
            }
            active = true;
            publish(lists, lists.describe());
        } catch (Throwable t) {
            note("call list: " + t);
        }
    }

    private static byte[] read(File f, int len) throws IOException {
        byte[] b = new byte[len];
        FileInputStream in = new FileInputStream(f);
        try {
            int off = 0;
            while (off < len) {
                int n = in.read(b, off, len - off);
                if (n < 0) {
                    break;
                }
                off += n;
            }
            if (off < len) {
                byte[] s = new byte[off];
                System.arraycopy(b, 0, s, 0, off);
                return s;
            }
            return b;
        } finally {
            in.close();
        }
    }

    /** Builds the groups and tells Audi's listeners, in Audi's phone thread. lists null: Audi's own again. */
    private static void publish(final CarPlayRecents.Lists lists, final String why) {
        // fav1: the favourites of the same list go to the cockpit's favourites list
        CarPlayFavorites.set(lists == null ? null : lists.favorites);
        final TelRevoCallStackManager m = manager;
        if (m == null) {
            if (!warnedNoManager) {
                warnedNoManager = true;
                note("call list: audi's call stack manager not registered, nothing shown (" + why + ")");
            }
            return;
        }
        m.enqueueInternalJob(new Runnable() {
            public void run() {
                try {
                    HashSet numbers = new HashSet();
                    TelRevoCallStackGroup[] groups = lists == null ? null : build(m, lists, numbers);
                    carplayNumbers = groups == null ? null : numbers;
                    carplayGroups = groups;
                    String told = m.carPlayRepublish();
                    note("call list: " + (groups == null ? why : why + " -> " + groups.length + " groups") + "; told " + told);
                    if (lists != null) {
                        // tel23: each entry's shape, to find calls that get no row (A6: a WhatsApp call)
                        String[] lines = CarPlayRecents.describeEntries(lists.recents, lastOffset);
                        for (int i = 0; i < lines.length; i++) {
                            note("call list:   " + lines[i]);
                        }
                    }
                } catch (Throwable t) {
                    note("call list (audi thread): " + t);
                }
            }
        });
    }

    private static TelRevoCallStackGroup[] build(TelRevoCallStackManager m, CarPlayRecents.Lists lists, HashSet numbers) {
        long offset = localOffset(m);
        lastOffset = offset;
        TelRevoCallStackSorter sorter = new TelRevoCallStackSorter(m.carPlayLog());
        int id = 1;
        for (int i = 0; i < lists.recents.length; i++) {
            CarPlayRecents.Entry e = lists.recents[i];
            int[] t = CarPlayRecents.fields(e.timestamp, offset);
            String number = CarPlayRecents.dialable(e.remote);
            if (number.length() > 0) {
                numbers.add(number);
            }
            String name = CarPlayRecents.displayName(e);
            int type = CarPlayRecents.audiType(e.type);
            CallStackEntry[] copies = new CallStackEntry[CarPlayRecents.copies(e)];
            for (int k = 0; k < copies.length; k++) {
                copies[k] = new CallStackEntry(id++, number, name, 0, type, (short) t[0], (short) t[1], (short) t[2],
                        (short) t[3], (short) t[4], (short) t[5], null, 0L, 0, 0, 0, 0);
            }
            sorter.addCallStackEntries(copies);
        }
        return sorter.getCallStackGroups();
    }

    /** The car's local offset to UTC (see CarPlayRecents.localOffset); logged when its source changes. */
    private static long localOffset(TelRevoCallStackManager m) {
        Object adjusted = null, local = null, utc = null;
        String clock = "no hmi clock";
        try {
            Object sys = CarPlayPhoneProbe.firstService("de.audi.mib.system.ISysServices");
            IClock c = sys instanceof ISysServices ? ((ISysServices) sys).clock() : null;
            if (c != null) {
                adjusted = c.adjusted().get();
                local = c.localTime().get();
                utc = c.utcTime().get();
                clock = "hmi clock adjusted=" + adjusted;
            }
        } catch (Throwable t) {
            clock = "hmi clock: " + t;
        }
        long kombi = m.carPlayKombiTime();
        long system = System.currentTimeMillis();
        long offset = CarPlayRecents.localOffset(adjusted, local, utc, kombi, system);
        String line = "call list: time " + (offset == CarPlayRecents.NO_OFFSET ? "unknown, entries without time"
                : "offset to utc " + offset / 60000L + " min") + " (" + clock + ", system clock "
                + (system >= CarPlayRecents.PLAUSIBLE_SYSTEM_MS ? "set" : "not set") + ")";
        if (!line.equals(lastTimeNote)) {
            lastTimeNote = line;
            note(line);
        }
        return offset;
    }

    private static String lastTimeNote;

    /**
     * The shadowed DialHandler, where Audi has no phone that can dial a number from the call list or
     * its call history (Audi's phone thread). While CarPlay runs: dials through CarPlay, answers
     * "dialed" and returns true. Otherwise, or if CarPlay's service is not there, false: Audi answers
     * "no dialing capability" as always.
     */
    public static boolean dialViaCarPlay(String telNumber, ITelCallHandlingResponseListener listener) {
        String number;
        try {
            if (!CarPlayCallFeeder.enabled || !CarPlayCallFeeder.carPlayActive()) {
                return false;
            }
            number = CarPlayRecents.dialable(telNumber);
            if (number.length() == 0) {
                note("call list: dial via carplay: no number, left to audi");
                return false;
            }
            Object tm = CarPlayPhoneProbe.firstService("de.audi.atip.interapp.terminalmode.ITerminalModeUpdateService");
            if (!(tm instanceof ITerminalModeUpdateService)) {
                note("call list: dial via carplay: terminal-mode service not found, left to audi");
                return false;
            }
            ((ITerminalModeUpdateService) tm).callNumberViaTM(number);
        } catch (Throwable t) {
            note("call list: dial via carplay failed, left to audi: " + t);
            return false;
        }
        note("call list: dial via carplay (callNumberViaTM), number " + number.length() + " chars");
        CarPlayLatestOp.dialed(System.currentTimeMillis()); // tel22: dialed from the cockpit, it goes to the phone tab
        try {
            if (listener != null) {
                listener.responseDialNumber(0, null); // dialed: Audi closes the call-list popup
            }
        } catch (Throwable t) {
            note("call list: dial response: " + t);
        }
        return true; // CarPlay dials; Audi must not answer "no dialing capability" as well
    }

    /**
     * A CarPlay call begins (CarPlayCallFeeder): closes Audi's call-list popup in the cockpit if it is
     * open. The steering-wheel phone key opens that popup when no call is on; its part of the cockpit's
     * state machine has no trigger for the call state (P2711), so a call that comes in while it is open
     * was not shown until the tab was changed (A6, tel15). Audi itself closes the popup this way after
     * dialing from it (TelRevoCallStackModelHandler). Runs in Audi's phone thread; never throws.
     */
    static void closePopupForCall() {
        try {
            final TelRevoCallStackManager m = manager;
            if (m == null) {
                return;
            }
            m.enqueueInternalJob(new Runnable() {
                public void run() {
                    try {
                        Object s = CarPlayPhoneProbe.firstService("de.audi.app.phone.revo.callstack.IClusterCallStackPopupService");
                        if (!(s instanceof IClusterCallStackPopupService)) {
                            note("call list: a carplay call begins, popup service not found");
                        } else if (((IClusterCallStackPopupService) s).isPopupActive()) {
                            ((IClusterCallStackPopupService) s).removePopup();
                            note("call list: popup closed, a carplay call begins");
                        } else {
                            note("call list: a carplay call begins, popup not open");
                        }
                    } catch (Throwable t) {
                        note("call list: closing the popup: " + t);
                    }
                }
            });
        } catch (Throwable t) {
            note("call list: closing the popup: " + t);
        }
    }

    /**
     * The shadowed TelRevoCallStackModelHandler (tel17): the steering-wheel phone key was pressed while
     * the cockpit shows the call list and Audi has no valid phone in focus, where Audi does nothing.
     * True while the list shown is CarPlay's, the entry in focus is one of its entries and the press
     * is not CarPlay's own (it answers and hangs up CarPlay calls, CarPlayCallFeeder): the handler
     * then dials the entry as it does for a Bluetooth phone, and the shadowed DialHandler sends it
     * through CarPlay. Audi's phone thread; never throws.
     */
    public static boolean telKeyDials(CallStackEntry focused) {
        try {
            HashSet numbers = carplayNumbers;
            if (numbers == null || !CarPlayCallFeeder.enabled || !CarPlayCallFeeder.carPlayActive()) {
                return false;
            }
            if (CarPlayCallFeeder.telKeyBelongsToCarPlay()) {
                note("call list: phone key with the list open belongs to a carplay call, nothing dialed");
                return false;
            }
            String number = focused == null ? null : focused.getClNumber();
            if (number == null || !numbers.contains(number)) {
                note("call list: phone key with the list open, " + (focused == null ? "no entry in focus"
                        : "the entry in focus is not from the carplay list") + ", nothing dialed");
                return false;
            }
            note("call list: phone key with the list open, dialing the entry in focus");
            return true;
        } catch (Throwable t) {
            return false;
        }
    }

    /** dialViaCarPlay for a call stack entry (its number). */
    public static boolean dialViaCarPlay(CallStackEntry entry, ITelCallHandlingResponseListener listener) {
        return entry != null && dialViaCarPlay(entry.getClNumber(), listener);
    }

    private static void note(String line) {
        try {
            CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }
}
