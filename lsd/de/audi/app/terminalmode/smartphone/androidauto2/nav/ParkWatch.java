package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.app.car.api.services.ICarParkingSystemService;
import de.audi.app.car.api.sys.resources.parkingsystem.IParkingSystemStateResource;
import de.audi.app.car.api.typedef.parkingsystem.IParkingSystemTypeCollection;
import de.audi.app.terminalmode.IContext;
import de.audi.app.terminalmode.actionproxy.IActionProxyListener;
import de.audi.app.terminalmode.device.TMDevice;
import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.atip.utils.generics.Consumer;
import de.audi.atip.utils.reactive.observables.Subscription;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;
import org.osgi.util.tracker.ServiceTracker;
import org.osgi.util.tracker.ServiceTrackerCustomizer;

import java.util.Iterator;
import java.util.LinkedList;
import java.util.Map;

/**
 * Read-only observer for "CarPlay leaves the MMI when the parking sensors
 * show" (plan: PLAN-carplay-parksensoren.md, stage 1). It changes nothing.
 *
 * Audi's HighPriorityResourceTracker takes the MMI screen from the phone as
 * soon as ICarParkingSystemService.state().systemActive() is true, and that
 * is DisplayStatus.isActive() = pdc || vps || pla || ara, so plain sensors
 * are enough. This class logs, as "PARK:" lines in cluster.log:
 *  - every DisplayStatus and systemActive change,
 *  - what the planned rule would decide (keep CarPlay only for pdc alone),
 *  - Audi's screen-blocked / main-wizard choices and the active device,
 *    right away and 0.5 s and 2 s later (Audi applies them asynchronously),
 *  - the HMI action-proxy calls TerminalMode listens to (1001 activated,
 *    1002 deactivated, 1011 hidden by popup, 1012 visible again), to see
 *    whether the sensor popup also hides CarPlay on a second path.
 *
 * Safety: the callbacks run on Audi's threads, so they only copy values and
 * queue a line; the file is written by this class's own daemon thread. A
 * second subscriber and a second action-proxy listener are additive in
 * Audi's code (property subscriber list, LinkedList per proxy method).
 * Everything is caught: a failure here only loses log lines.
 */
public final class ParkWatch implements Runnable, ServiceTrackerCustomizer {

    private static final String BUILD = "parkwatch2";
    private static final String PARKING_SERVICE = "de.audi.app.car.api.services.ICarParkingSystemService";

    /* ICoreTerminalModeModelBank */
    private static final int SMARTPHONE_SCREEN_BLOCKED_CHOICE = 3200013;
    private static final int SWITCH_TO_MAIN_WIZARD_CHOICE = 3200014;

    /* ExternalEventsListener's action-proxy methods */
    private static final int[] PROXY_METHODS = {1001, 1002, 1011, 1012};

    private static final long[] SNAPSHOT_DELAYS_MS = {0L, 500L, 2000L};
    /* snapshot times closer than this to a pending one are merged into it */
    private static final long SNAPSHOT_MERGE_MS = 200L;
    private static final int MAX_SNAPSHOTS = 30;
    private static final int MAX_QUEUE = 200;

    private final IContext context;
    private final AndroidAutoClusterIntegration logTarget;
    /* static: HighPriorityResourceTracker$6 logs through note() before or
     * without a ParkWatch; the lines wait here until the writer runs */
    private static final LinkedList queue = new LinkedList();
    /* absolute times (Long) at which to log a choice snapshot */
    private static final LinkedList snapshots = new LinkedList();

    private BundleContext bundleContext;
    private ServiceTracker tracker;
    private Subscription displaySubscription;
    private Subscription activeSubscription;
    private volatile Object lastDisplay;
    /* lines lost because the queue was full; reported once there is room */
    private static int dropped;

    private ParkWatch(IContext context, AndroidAutoClusterIntegration logTarget) {
        this.context = context;
        this.logTarget = logTarget;
    }

    /** Starts the observer. Never throws. */
    public static void start(IContext context, AndroidAutoClusterIntegration logTarget) {
        try {
            ParkWatch w = new ParkWatch(context, logTarget);
            Thread t = new Thread(w, "ParkWatch");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            write(logTarget, "PARK: watch not started: " + t);
        }
    }

    public void run() {
        log(BUILD + " started (watching only; the screen rule is HighPriorityResourceTracker$6)");
        addProxyListeners();
        openTracker();
        while (true) {
            try {
                drain();
            } catch (Throwable t) {
                write(logTarget, "PARK: writer error: " + t);
            }
        }
    }

    // ---- writer thread -------------------------------------------------------

    private void drain() throws InterruptedException {
        String line = null;
        boolean snap = false;
        int lost = 0;
        synchronized (queue) {
            if (dropped > 0 && queue.size() < MAX_QUEUE / 2) {
                lost = dropped;
                dropped = 0;
            }
        }
        if (lost > 0) {
            write(logTarget, "PARK: " + lost + " lines dropped (queue full)");
        }
        synchronized (queue) {
            long now = System.currentTimeMillis();
            long wait = 0L;
            if (!snapshots.isEmpty()) {
                long due = ((Long) snapshots.getFirst()).longValue();
                if (due <= now) {
                    snapshots.removeFirst();
                    snap = true;
                } else {
                    wait = due - now;
                }
            }
            if (!snap) {
                if (queue.isEmpty()) {
                    queue.wait(wait);
                    return;
                }
                line = (String) queue.removeFirst();
            }
        }
        if (snap) {
            write(logTarget, "PARK: " + choiceSnapshot());
        } else {
            write(logTarget, "PARK: " + line);
        }
    }

    private void log(String msg) {
        note(msg);
    }

    /**
     * Queues a PARK: line. Called from Audi's threads: queue only, never
     * block on the file. Without a running ParkWatch the lines wait (at most
     * MAX_QUEUE).
     */
    public static void note(String msg) {
        synchronized (queue) {
            if (queue.size() < MAX_QUEUE) {
                queue.addLast(msg);
            } else {
                dropped++;
            }
            queue.notifyAll();
        }
    }

    /** Logs Audi's CarPlay choices now, 0.5 s and 2 s later. */
    public static void scheduleSnapshots() {
        long now = System.currentTimeMillis();
        synchronized (queue) {
            for (int i = 0; i < SNAPSHOT_DELAYS_MS.length; i++) {
                long due = now + SNAPSHOT_DELAYS_MS[i];
                /* keep the list sorted and short: merge times close to a pending one */
                int pos = 0;
                boolean merged = false;
                for (Iterator it = snapshots.iterator(); it.hasNext(); pos++) {
                    long t = ((Long) it.next()).longValue();
                    if (Math.abs(t - due) < SNAPSHOT_MERGE_MS) {
                        merged = true;
                        break;
                    }
                    if (t > due) {
                        break;
                    }
                }
                if (!merged && snapshots.size() < MAX_SNAPSHOTS) {
                    snapshots.add(pos, new Long(due));
                }
            }
            queue.notifyAll();
        }
    }

    private String choiceSnapshot() {
        StringBuffer b = new StringBuffer("tm screenBlocked=");
        b.append(choice(SMARTPHONE_SCREEN_BLOCKED_CHOICE));
        b.append(" mainWizard=").append(choice(SWITCH_TO_MAIN_WIZARD_CHOICE));
        b.append(" device=").append(device());
        return b.toString();
    }

    private String choice(int id) {
        try {
            ChoiceModelApp m = context.getChoiceModel(id);
            return m == null ? "null" : String.valueOf(m.getValue());
        } catch (Throwable t) {
            return "?(" + t + ")";
        }
    }

    private String device() {
        try {
            TMDevice d = context.getDeviceManager().getActiveDevice();
            if (d == null) {
                return "none";
            }
            if (d.isCarplayDevice()) {
                return "CarPlay";
            }
            if (d.isAndroidAutoDevice()) {
                return "AndroidAuto";
            }
            return "other";
        } catch (Throwable t) {
            return "?(" + t + ")";
        }
    }

    private boolean carPlayActive() {
        try {
            TMDevice d = context.getDeviceManager().getActiveDevice();
            return d != null && d.isCarplayDevice();
        } catch (Throwable t) {
            return false;
        }
    }

    // ---- parking service -----------------------------------------------------

    private void openTracker() {
        try {
            bundleContext = context.getServiceManager().getBundleContext();
        } catch (Throwable t) {
            log("bundle context unavailable: " + t);
            return;
        }
        if (bundleContext == null) {
            log("bundle context is null, not watching the parking system");
            return;
        }
        try {
            tracker = new ServiceTracker(bundleContext, PARKING_SERVICE, this);
            tracker.open();
            log("tracking " + PARKING_SERVICE + " by name");
        } catch (Throwable t) {
            log("ServiceTracker failed: " + t);
        }
    }

    public Object addingService(ServiceReference reference) {
        Object s = null;
        try {
            s = bundleContext.getService(reference);
        } catch (Throwable t) {
            log("getService failed: " + t);
            return null;
        }
        if (!(s instanceof ICarParkingSystemService)) {
            log("parking service has an unexpected class: " + (s == null ? "null" : s.getClass().getName()));
            return s;
        }
        try {
            IParkingSystemStateResource state = ((ICarParkingSystemService) s).state();
            cancelSubscriptions();
            displaySubscription = state.displayStatus().subscribe(new Consumer() {
                public void accept(Object status) {
                    onDisplayStatus(status);
                }
            });
            activeSubscription = state.systemActive().subscribe(new Consumer() {
                public void accept(Object active) {
                    log("systemActive=" + active);
                }
            });
            log("parking service found (" + s.getClass().getName() + "), subscribed to displayStatus and systemActive");
        } catch (Throwable t) {
            log("subscribing to the parking state failed: " + t);
        }
        return s;
    }

    public void modifiedService(ServiceReference reference, Object service) {
    }

    public void removedService(ServiceReference reference, Object service) {
        cancelSubscriptions();
        try {
            bundleContext.ungetService(reference);
        } catch (Throwable t) {
            // nothing to do
        }
        log("parking service unregistered");
    }

    private void cancelSubscriptions() {
        try {
            if (displaySubscription != null) {
                displaySubscription.cancel();
            }
            if (activeSubscription != null) {
                activeSubscription.cancel();
            }
        } catch (Throwable t) {
            // nothing to do
        }
        displaySubscription = null;
        activeSubscription = null;
    }

    private void onDisplayStatus(Object status) {
        try {
            if (status == null) {
                log("display null");
                return;
            }
            if (status.equals(lastDisplay)) {
                return;
            }
            lastDisplay = status;
            if (!(status instanceof IParkingSystemTypeCollection.DisplayStatus)) {
                log("display (unexpected class " + status.getClass().getName() + ") " + status);
                return;
            }
            IParkingSystemTypeCollection.DisplayStatus d = (IParkingSystemTypeCollection.DisplayStatus) status;
            boolean other = d.vpsActive || d.plaActive || d.araActive;
            String rule;
            if (!d.isActive()) {
                rule = "nothing shown";
            } else if (d.pdcActive && !other) {
                rule = carPlayActive() ? "pdc only, fix would keep CarPlay" : "pdc only, no CarPlay";
            } else {
                rule = "Audi takeover stays";
            }
            log("display pdc=" + d.pdcActive + " vps=" + d.vpsActive + " pla=" + d.plaActive
                    + " ara=" + d.araActive + " active=" + d.isActive()
                    + " pdcMode=" + d.pdcMode + " vpsMode=" + d.vpsMode + " vpsScreen=" + d.vpsScreen
                    + " plaMode=" + d.plaMode + " araMode=" + d.araMode
                    + " -> " + rule);
            scheduleSnapshots();
        } catch (Throwable t) {
            log("display status could not be read: " + t);
        }
    }

    // ---- HMI action-proxy calls ------------------------------------------------

    private void addProxyListeners() {
        IActionProxyListener l = new IActionProxyListener() {
            public void actionProxyCallPerformed(int method, Map params) {
                log("hmi call " + method + " (" + proxyName(method) + ")"
                        + (params == null || params.isEmpty() ? "" : " " + params));
                scheduleSnapshots();
            }
        };
        for (int i = 0; i < PROXY_METHODS.length; i++) {
            try {
                context.addActionProxyListener(PROXY_METHODS[i], l);
            } catch (Throwable t) {
                log("listening to hmi call " + PROXY_METHODS[i] + " failed: " + t);
            }
        }
        log("listening to hmi calls 1001 1002 1011 1012");
    }

    private static String proxyName(int method) {
        switch (method) {
            case 1001: return "HMI activated";
            case 1002: return "HMI deactivated";
            case 1011: return "hidden by popup";
            case 1012: return "visible again";
            default: return "?";
        }
    }

    private static void write(AndroidAutoClusterIntegration target, String msg) {
        if (target == null) {
            return;
        }
        try {
            target.logCluster(msg);
        } catch (Throwable t) {
            // logging must never take the HMI down
        }
    }
}
