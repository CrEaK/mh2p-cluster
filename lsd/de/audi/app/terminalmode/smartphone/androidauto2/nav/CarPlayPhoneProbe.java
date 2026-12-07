/*
 * CarPlayPhoneProbe - stage 0 of CarPlay calls in the cockpit: read and log, change nothing.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why. While CarPlay runs, the cockpit's phone tab shows only Audi's note ("Your iPhone is in Apple
 * CarPlay mode ..."). The note is decided in the HMI, not in the cockpit:
 * de.audi.app.phone.common.bap.instance.BapPropertyMobileConnectionType.calculateState() returns
 * APPLE_LINK (5) while a terminal-mode device with connection method 1 (CarPlay) is active, and
 * AppConnectorPhone.updateMobileConnectionType() writes it into BAP function 14 (FSG_Setup) of PHONE
 * 0x28 (read in the P2711 image). luka-dev's mib2q-carplay-rgi (GPL-3.0-or-later, MIB2Q) wraps that
 * service, sends 3 (hands-free) instead and fills the calls from CarPlay, see
 * docs/cluster-and-rgi/CARPLAY_TELEPHONY.md there.
 *
 * On the MH2p the CarPlay calls reach the HMI already: dio_manager hands iAP2 CallStateUpdate to
 * DSICarplayListener.updateCallState, CarplayDSILifecycleController puts it on the terminal-mode event
 * bus, and TMInterAppHandler passes it to every OSGi service registered as ITerminalModeUpdateListener.
 * Nobody on Audi passes it on to the cockpit. Seen in the code only; this class checks it on a car.
 *
 * What it does. It registers itself as ITerminalModeUpdateListener and writes one line per change to
 * carplay-phone.log in the ModKit log folder (copied to the card by the next ModKit run): the calls
 * CarPlay reports (state, direction, the end of the call id; number and name only as length and last
 * two digits) and the active terminal-mode device (method and connection type, no name). A watcher
 * thread reads, once a second, what the cockpit's phone services last sent (function 14 connection
 * type, 15 phone state, 22 call states, on every PHONE module it finds; on 0x29 also the types and
 * states of phones 2 and 3) and writes it when it changes,
 * plus a one-off inventory of the phone services. It sends nothing to the cockpit or the phone.
 * Everything that touches Audi's cockpit classes goes by reflection inside catch-alls.
 *
 * For the release (Beta 6) the log, which every CarPlay phone class writes through note(), and the
 * watcher run only with carplay_phone_log=1 or diag.txt (LOG_SWITCH); the listener is registered always.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.List;

import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

import de.audi.app.terminalmode.IContext;
import de.audi.atip.interapp.terminalmode.CallStateChanged;
import de.audi.atip.interapp.terminalmode.DefaultTerminalModeUpdateListener;
import de.audi.atip.interapp.terminalmode.TerminalModeDevice;

public class CarPlayPhoneProbe extends DefaultTerminalModeUpdateListener implements Runnable {

    private static final String LOG_DIR = "/mnt/ota/modkit/Logs";
    private static final String LOG_MAIN = LOG_DIR + "/carplay-phone.log";
    private static final String LOG_TMP = "/tmp/carplay-phone.log";
    /**
     * The log is written only while this marker exists (carplay_phone_log=1 in settings.txt, or diag.txt
     * on the card). Without it no line is written and the watcher (cockpit values, BAP dump, inventory)
     * does not run; only the CarPlay listener is registered, which the call feeder needs.
     */
    private static final String LOG_SWITCH = "/mnt/app/eso/bin/apps/cluster/carplay_phone_log";
    /** -1: not looked at yet; 0: off; 1: on. Looked at once, at the first line or the start. */
    private static int logOn = -1;
    private static final long LOG_LIMIT = 1024L * 1024L;
    /** The log queue (see log()); lines waiting for the writer thread. */
    private static final java.util.LinkedList LOG_QUEUE = new java.util.LinkedList();
    private static final int LOG_QUEUE_MAX = 4000;
    private static int logDropped;
    private static boolean logWriting;
    private static Thread logWriter;

    private static final String LISTENER_CLASS = "de.audi.atip.interapp.terminalmode.ITerminalModeUpdateListener";
    private static final String PHONE_CLASS = "de.audi.atip.interapp.combi.bap.phone.CombiBAPServicePhone";

    /** Waits for the bundle context: at most this many tries, one a second. */
    private static final int REGISTER_TRIES = 120;
    /** The inventory is written once, this long after the start (the phone bundle comes up late). */
    private static final long INVENTORY_AFTER_MS = 30000L;
    private static final long POLL_MS = 1000L;
    /** Polls between two look-ups of the cockpit's BAP modules. */
    private static final int DUMP_REFRESH = 60;

    private static CarPlayPhoneProbe instance;

    /** Receives every CarPlay call update (CarPlayCallFeeder, stage 2); null until it is started. */
    public interface CallSink {
        void calls(CallStateChanged[] calls);
    }

    static volatile CallSink callSink;

    private final IContext context;
    private BundleContext bundleContext;
    private String lastCalls;
    private String lastDevice;
    private String lastCockpit;
    private int callUpdates;
    private int polls;
    private final BapStatusDump dump = new BapStatusDump();
    private String dumpModules;

    CarPlayPhoneProbe(IContext context) {
        this.context = context;
    }

    /** Called once from AndroidAuto2Subsystem; never throws. */
    public static synchronized void start(IContext context) {
        if (instance != null) {
            return;
        }
        try {
            instance = new CarPlayPhoneProbe(context);
            Thread t = new Thread(instance, "CarPlayPhoneProbe");
            t.setDaemon(true);
            // Not MIN_PRIORITY: QNX schedules strictly by priority, and while the MMI starts and CarPlay
            // comes up such a thread got no CPU for 9 to 43 s (KombiMapGuard, A6 2026-10-31; this probe
            // and the call feeder in tel9, 2026-12-01). This thread registers the CarPlay listener that
            // feeds CarPlayCallFeeder. Below normal, as HudTurnFeed: it also runs the BAP dump.
            t.setPriority(Thread.NORM_PRIORITY - 1);
            t.start();
        } catch (Throwable t) {
            log("not started: " + t);
        }
    }

    // ---- what CarPlay reports (called by TMInterAppHandler on its dispatcher) ----------------------

    public void updateCallState(CallStateChanged[] calls) {
        try {
            CallSink sink = callSink;
            if (sink != null) {
                sink.calls(calls);
            }
        } catch (Throwable t) {
            log("call sink failed: " + t);
        }
        try {
            String line = describeCalls(calls);
            synchronized (this) {
                callUpdates++;
                if (line.equals(lastCalls)) {
                    return;
                }
                lastCalls = line;
            }
            log("carplay calls: " + line);
        } catch (Throwable t) {
            log("updateCallState failed: " + t);
        }
    }

    public void updateActiveDeviceState(TerminalModeDevice device) {
        try {
            String line = describeDevice(device);
            synchronized (this) {
                if (line.equals(lastDevice)) {
                    return;
                }
                lastDevice = line;
            }
            log("active device: " + line);
        } catch (Throwable t) {
            log("updateActiveDeviceState failed: " + t);
        }
    }

    // ---- the watcher thread -------------------------------------------------------------------------

    public void run() {
        boolean watch = logging();
        log("started (carplay phone; log on: carplay_phone_log or diag.txt; watching cockpit values and bap)");
        register();
        if (!watch) {
            // No log: the listener is all the call feeder needs, the watcher only writes lines.
            return;
        }
        long inventoryAt = System.currentTimeMillis() + INVENTORY_AFTER_MS;
        boolean inventoryDone = false;
        while (true) {
            try {
                Thread.sleep(POLL_MS);
            } catch (InterruptedException e) {
                return;
            }
            try {
                if (!inventoryDone && System.currentTimeMillis() >= inventoryAt) {
                    inventoryDone = true;
                    inventory();
                }
                String line = readCockpit();
                if (line != null && !line.equals(lastCockpit)) {
                    lastCockpit = line;
                    log("cockpit: " + line + " (carplay call updates so far: " + callUpdates + ")");
                }
                dumpBap(++polls);
            } catch (Throwable t) {
                log("watcher: " + t);
            }
        }
    }

    /**
     * Every second poll: all cockpit BAP property functions (BapStatusDump), first all, then the ones
     * that changed. The module list is looked up again every DUMP_REFRESH polls.
     */
    private void dumpBap(int poll) {
        if (poll % 2 != 0) {
            return;
        }
        if (dump.size() == 0 || poll % DUMP_REFRESH == 0) {
            List modules = findModules();
            if (modules.isEmpty()) {
                return;
            }
            String names = dump.setUp(modules.get(0));
            if (!names.equals(dumpModules)) {
                dumpModules = names;
                log("bap modules: " + names);
            }
        }
        List lines = dump.changes();
        for (int i = 0; i < lines.size(); i++) {
            log((String) lines.get(i));
        }
    }

    private void register() {
        for (int i = 0; i < REGISTER_TRIES; i++) {
            try {
                bundleContext = context.getServiceManager().getBundleContext();
            } catch (Throwable t) {
                bundleContext = null;
            }
            if (bundleContext != null) {
                break;
            }
            try {
                Thread.sleep(1000L);
            } catch (InterruptedException e) {
                return;
            }
        }
        if (bundleContext == null) {
            log("no bundle context, listener not registered");
            return;
        }
        try {
            bundleContext.registerService(LISTENER_CLASS, this, null);
            log("registered as " + LISTENER_CLASS);
        } catch (Throwable t) {
            log("register failed: " + t);
        }
    }

    // ---- the cockpit side, by reflection -------------------------------------------------------------

    /** One line with what every phone module found last sent to the cockpit, or null without any. */
    private String readCockpit() {
        List modules = findModules();
        if (modules.isEmpty()) {
            return null;
        }
        StringBuffer b = new StringBuffer();
        for (int i = 0; i < modules.size(); i++) {
            Object module = modules.get(i);
            if (b.length() > 0) {
                b.append("; ");
            }
            b.append(lsgName(module)).append(':');
            Object setup = lastStatus(module, 14);
            b.append(" connectionType=").append(fieldOf(setup, "mobileConnectionType"));
            if (setup != null && hasField(setup, "mobileConnectionType2")) {
                // 0x29 carries phones 2 and 3: their connection types in function 14, their phone
                // states in functions 28 and 36 (AppConnectorPhone2, P2711).
                b.append(" connectionType2=").append(fieldOf(setup, "mobileConnectionType2"));
                b.append(" connectionType3=").append(fieldOf(setup, "mobileConnectionType3"));
                b.append(" telState2=").append(fieldOf(lastStatus(module, 28), "tel_State"));
                b.append(" telState3=").append(fieldOf(lastStatus(module, 36), "tel_State"));
            }
            Object op = lastStatus(module, 15);
            b.append(" telState=").append(fieldOf(op, "tel_State"));
            b.append(" opState=").append(fieldOf(op, "op_State"));
            Object calls = lastStatus(module, 22);
            if (calls != null && hasField(calls, "callState0")) {
                b.append(" callStates=");
                for (int n = 0; n < 7; n++) {
                    if (n > 0) {
                        b.append(',');
                    }
                    b.append(fieldOf(calls, "callState" + n));
                }
            }
        }
        return b.toString();
    }

    /** The CombiModulePhone / CombiModulePhone2 objects behind the registered phone services. */
    private List findModules() {
        List out = new ArrayList();
        Object[] services = phoneServices();
        for (int i = 0; i < services.length; i++) {
            Object s = services[i];
            if (s == null) {
                continue;
            }
            Method[] ms = s.getClass().getMethods();
            for (int m = 0; m < ms.length; m++) {
                if (!ms[m].getName().startsWith("getAppConnector") || ms[m].getParameterTypes().length != 0) {
                    continue;
                }
                try {
                    Object connector = ms[m].invoke(s, new Object[0]);
                    Object module = connector == null ? null : fieldOf(connector, "module");
                    if (module != null && !containsSame(out, module)) {
                        out.add(module);
                    }
                } catch (Throwable t) {
                }
            }
        }
        return out;
    }

    private Object[] phoneServices() {
        if (bundleContext == null) {
            return new Object[0];
        }
        try {
            ServiceReference[] refs = bundleContext.getServiceReferences(PHONE_CLASS, null);
            if (refs == null) {
                return new Object[0];
            }
            Object[] out = new Object[refs.length];
            for (int i = 0; i < refs.length; i++) {
                out[i] = bundleContext.getService(refs[i]);
            }
            return out;
        } catch (Throwable t) {
            return new Object[0];
        }
    }

    private void inventory() {
        if (bundleContext == null) {
            log("inventory: no bundle context");
            return;
        }
        try {
            ServiceReference[] refs = bundleContext.getServiceReferences(PHONE_CLASS, null);
            log("inventory: " + (refs == null ? 0 : refs.length) + " x " + PHONE_CLASS);
            for (int i = 0; refs != null && i < refs.length; i++) {
                Object s = bundleContext.getService(refs[i]);
                log("inventory:   PhoneId=" + refs[i].getProperty("PhoneId") + " class="
                        + (s == null ? "null" : s.getClass().getName()));
            }
            ServiceReference[] listeners = bundleContext.getServiceReferences(LISTENER_CLASS, null);
            log("inventory: " + (listeners == null ? 0 : listeners.length) + " x " + LISTENER_CLASS);
            for (int i = 0; listeners != null && i < listeners.length; i++) {
                Object s = bundleContext.getService(listeners[i]);
                log("inventory:   " + (s == null ? "null" : s.getClass().getName()));
            }
            List modules = findModules();
            for (int i = 0; i < modules.size(); i++) {
                log("inventory: module " + lsgName(modules.get(i)) + " = " + modules.get(i).getClass().getName());
            }
        } catch (Throwable t) {
            log("inventory failed: " + t);
        }
    }

    private static String lsgName(Object module) {
        try {
            Object d = module.getClass().getMethod("getLSGDescription", new Class[0]).invoke(module, new Object[0]);
            return String.valueOf(d);
        } catch (Throwable t) {
            return module.getClass().getName();
        }
    }

    /** The status the module last sent for a BAP function, or null. */
    private static Object lastStatus(Object module, int fct) {
        try {
            Method get = module.getClass().getMethod("getBAPFunctionPropertyFSG", new Class[] { Integer.TYPE });
            Object property = get.invoke(module, new Object[] { new Integer(fct) });
            if (property == null) {
                return null;
            }
            Object available = property.getClass().getMethod("isLastStatusAvailable", new Class[0])
                    .invoke(property, new Object[0]);
            if (!Boolean.TRUE.equals(available)) {
                return null;
            }
            return property.getClass().getMethod("getLastStatusReference", new Class[0]).invoke(property, new Object[0]);
        } catch (Throwable t) {
            return null;
        }
    }

    static Object fieldOf(Object o, String name) {
        if (o == null) {
            return "-";
        }
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            try {
                Field f = c.getDeclaredField(name);
                f.setAccessible(true);
                return f.get(o);
            } catch (NoSuchFieldException e) {
            } catch (Throwable t) {
                return "?";
            }
        }
        return "-";
    }

    private static boolean hasField(Object o, String name) {
        for (Class c = o.getClass(); c != null; c = c.getSuperclass()) {
            try {
                c.getDeclaredField(name);
                return true;
            } catch (Throwable t) {
            }
        }
        return false;
    }

    private static boolean containsSame(List l, Object o) {
        for (int i = 0; i < l.size(); i++) {
            if (l.get(i) == o) {
                return true;
            }
        }
        return false;
    }

    // ---- formatting (no personal data in the log) -----------------------------------------------------

    static String describeCalls(CallStateChanged[] calls) {
        if (calls == null) {
            return "null";
        }
        StringBuffer b = new StringBuffer();
        b.append(calls.length).append(calls.length == 1 ? " call" : " calls");
        for (int i = 0; i < calls.length; i++) {
            CallStateChanged c = calls[i];
            b.append(" | #").append(i).append(' ');
            if (c == null) {
                b.append("null");
                continue;
            }
            b.append(stateName(c.getStatus())).append(' ').append(directionName(c.getDirection()));
            b.append(" id=").append(tail(c.getUniqueCallID(), 6));
            b.append(" number=").append(maskNumber(c.getPhoneNumber()));
            b.append(" name=").append(maskName(c.getCallerName(), c.getPhoneNumber()));
        }
        return b.toString();
    }

    static String describeDevice(TerminalModeDevice d) {
        if (d == null) {
            return "none";
        }
        return methodName(d.getConnectionMethod()) + (d.isActive() ? " active" : " inactive")
                + " " + typeName(d.getConnectionType())
                + (d.isAttached() ? " attached" : "")
                + " name=" + maskName(d.getDeviceName(), null);
    }

    /** CarPlay's call states (org.dsi.ifc.carplay.DSICarplay.CALLSTATE_*). */
    static String stateName(int s) {
        switch (s) {
        case 0: return "DISCONNECTED";
        case 1: return "ACTIVE";
        case 2: return "HOLDING";
        case 3: return "CONNECTING";
        default: return "STATE" + s;
        }
    }

    /** CarPlay's call directions (org.dsi.ifc.carplay.DSICarplay.CALLDIRECTION_*). */
    static String directionName(int d) {
        switch (d) {
        case 0: return "incoming";
        case 1: return "outgoing";
        case 2: return "unknown-direction";
        default: return "direction" + d;
        }
    }

    /** TerminalModeDevice.CONN_METHOD_* in the P2711 image. */
    static String methodName(int m) {
        switch (m) {
        case 0: return "unknown";
        case 1: return "carplay";
        case 2: return "androidauto";
        case 3: return "carlife";
        case 4: return "alibox";
        default: return "method" + m;
        }
    }

    /** TerminalModeDevice.CONN_TYPE_* in the P2711 image. */
    static String typeName(int t) {
        switch (t) {
        case 0: return "unknown-type";
        case 1: return "wired";
        case 2: return "wireless";
        case 3: return "wired+wireless";
        default: return "type" + t;
        }
    }

    /** "null", "empty" or the length with the last two characters, e.g. "11 chars ..47". */
    static String maskNumber(String n) {
        if (n == null) {
            return "null";
        }
        if (n.length() == 0) {
            return "empty";
        }
        if (n.length() <= 4) {
            return n.length() + " chars";
        }
        return n.length() + " chars .." + n.substring(n.length() - 2);
    }

    /** "null", "empty", "same as number" or the length only. */
    static String maskName(String name, String number) {
        if (name == null) {
            return "null";
        }
        if (name.length() == 0) {
            return "empty";
        }
        if (number != null && name.equals(number)) {
            return "same as number";
        }
        return name.length() + " chars";
    }

    static String tail(String s, int n) {
        if (s == null) {
            return "null";
        }
        if (s.length() == 0) {
            return "empty";
        }
        return s.length() <= n ? s : ".." + s.substring(s.length() - n);
    }

    /**
     * The first OSGi service registered under className, or null (no probe yet, no bundle context,
     * none registered). For CarPlayCallEnder; never throws.
     */
    static Object firstService(String className) {
        try {
            CarPlayPhoneProbe p = instance;
            BundleContext bc = p == null ? null : p.bundleContext;
            if (bc == null) {
                return null;
            }
            ServiceReference[] refs = bc.getServiceReferences(className, null);
            if (refs == null || refs.length == 0) {
                return null;
            }
            if (refs.length > 1) {
                log("service " + className + ": " + refs.length + " registered, using the first");
            }
            return bc.getService(refs[0]);
        } catch (Throwable t) {
            log("service " + className + ": " + t);
            return null;
        }
    }

    /**
     * The DSI service className of DSI instance dsiInstance, filtered as Audi's AbstractDSIController
     * does (properties DEVICE_INSTANCE and DEVICE_NAME; CarplayDSILifecycleController uses instance 0),
     * or null. Never throws.
     */
    static Object dsiService(String className, int dsiInstance) {
        try {
            CarPlayPhoneProbe p = instance;
            BundleContext bc = p == null ? null : p.bundleContext;
            if (bc == null) {
                return null;
            }
            ServiceReference[] refs = bc.getServiceReferences(className, null);
            for (int i = 0; refs != null && i < refs.length; i++) {
                Object inst = refs[i].getProperty("DEVICE_INSTANCE");
                Object name = refs[i].getProperty("DEVICE_NAME");
                if (inst instanceof Integer && ((Integer) inst).intValue() == dsiInstance && className.equals(name)) {
                    return bc.getService(refs[i]);
                }
            }
            log("dsi " + className + " instance " + dsiInstance + ": not registered (" + (refs == null ? 0 : refs.length) + " candidates)");
            return null;
        } catch (Throwable t) {
            log("dsi " + className + ": " + t);
            return null;
        }
    }

    /** For CarPlayPhoneGate and the shadowed Phone1: one line into the same log; never throws. */
    public static void note(String line) {
        log(line);
    }

    /**
     * Queues one line; never touches the file and never waits, because it is also called on Audi's
     * threads (BAP facades, the cockpit state machine's guards). On the A6 (tel8, 01.12.2026) writing
     * to /mnt/ota once blocked for about 15 s shortly after boot; with the old synchronous log every
     * caller waited that long. LOG_QUEUE_MAX lines at most; more are counted and reported as dropped.
     */
    private static void log(String line) {
        if (!logging()) {
            return;
        }
        String text =System.currentTimeMillis() / 1000L + " s  " + line + "\n";
        synchronized (LOG_QUEUE) {
            if (LOG_QUEUE.size() >= LOG_QUEUE_MAX) {
                logDropped++;
                return;
            }
            LOG_QUEUE.add(text);
            if (logWriter == null) {
                try {
                    logWriter = new Thread(new Runnable() {
                        public void run() {
                            writeLogForever();
                        }
                    }, "CarPlayPhoneLog");
                    logWriter.setDaemon(true);
                    // Lowest on purpose: a late log line costs nothing (time stamps are taken when queued).
                    logWriter.setPriority(Thread.MIN_PRIORITY);
                    logWriter.start();
                } catch (Throwable t) {
                    logWriter = null;
                }
            }
            LOG_QUEUE.notifyAll();
        }
    }

    /** Whether the log is on (LOG_SWITCH); the marker is looked at once. Never throws. */
    static boolean logging() {
        synchronized (LOG_QUEUE) {
            if (logOn < 0) {
                try {
                    logOn = new File(LOG_SWITCH).exists() ? 1 : 0;
                } catch (Throwable t) {
                    logOn = 0;
                }
            }
            return logOn == 1;
        }
    }

    /** For tests: waits until every queued line is in the file (at most timeoutMs). */
    static void flushLog(long timeoutMs) {
        long until = System.currentTimeMillis() + timeoutMs;
        synchronized (LOG_QUEUE) {
            while ((!LOG_QUEUE.isEmpty() || logWriting) && System.currentTimeMillis() < until) {
                try {
                    LOG_QUEUE.wait(20L);
                } catch (InterruptedException e) {
                    return;
                }
            }
        }
    }

    private static void writeLogForever() {
        while (true) {
            StringBuffer batch = new StringBuffer();
            synchronized (LOG_QUEUE) {
                while (LOG_QUEUE.isEmpty()) {
                    try {
                        LOG_QUEUE.wait();
                    } catch (InterruptedException e) {
                        return;
                    }
                }
                while (!LOG_QUEUE.isEmpty()) {
                    batch.append((String) LOG_QUEUE.removeFirst());
                }
                if (logDropped > 0) {
                    batch.append(System.currentTimeMillis() / 1000L).append(" s  (").append(logDropped)
                            .append(" log lines dropped, queue full)\n");
                    logDropped = 0;
                }
                logWriting = true;
            }
            writeToFile(batch.toString());
            synchronized (LOG_QUEUE) {
                logWriting = false;
                LOG_QUEUE.notifyAll();
            }
        }
    }

    /** For tests: makes every file write this slow, as /mnt/ota was on the A6 shortly after boot. */
    static volatile long testWriteDelayMs;

    private static void writeToFile(String text) {
        if (testWriteDelayMs > 0L) {
            try {
                Thread.sleep(testWriteDelayMs);
            } catch (InterruptedException e) {
            }
        }
        String path = new File(LOG_DIR).isDirectory() ? LOG_MAIN : LOG_TMP;
        FileOutputStream out = null;
        try {
            File f = new File(path);
            if (f.length() > LOG_LIMIT) {
                File old = new File(path + ".old");
                old.delete();
                f.renameTo(old);
            }
            out = new FileOutputStream(path, true);
            out.write(text.getBytes());
        } catch (Throwable t) {
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (Throwable t) {
                }
            }
        }
    }
}
