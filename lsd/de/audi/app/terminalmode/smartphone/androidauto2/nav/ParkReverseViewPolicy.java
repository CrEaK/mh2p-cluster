package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;

/**
 * Decides when to press Audi's "rear view" or "front view" button for the driver (plan:
 * PLAN-carplay-parksensoren.md, "Erweiterung 2"). Plain Java, no Audi types,
 * so it is tested on the Mac.
 *
 * On some cars (an A6 C8 on P2711 among them) the camera stays on the front
 * view when the driver engages reverse gear; on others the parking control
 * unit switches to the rear view by itself. In the camera view Audi offers
 * buttons for front and rear; the rear one sends the current display status
 * with vpsView REARVIEW (ParkingSystemDisplayComponentRevo$VpsPresetSetConsumer).
 * This policy asks for that press once each time reverse gear is engaged:
 *  - reverse gear engaged: armed until the camera is seen in this reverse
 *    engagement (it may already run, or come on a moment later);
 *  - the camera shows the front view (in the parking box or crossing mode,
 *    the two modes Audi's buttons pair with the rear view): wait DELAY_MS,
 *    then press once if it still does. If the control unit switches by
 *    itself meanwhile, nothing is sent;
 *  - any other view (rear, bird's eye, side) is left alone, it is the
 *    driver's or Audi's choice;
 *  - after the press, or after the first camera view in this reverse
 *    engagement, it is disarmed: the driver switching back to the front view
 *    in reverse gear stays.
 *  - reverse gear out while the camera runs and shows the rear view (same two
 *    modes): the same the other way round, one press on Audi's front view
 *    button after DELAY_MS (idea and first version: fantao888, issue 23). Only
 *    a camera that runs at that moment counts; one the driver opens later is
 *    left alone. Neutral and park count as "out" too: the car only tells
 *    whether reverse gear is engaged.
 *
 * It presses while the automatic camera is on (park_auto_camera, in
 * settings.txt or the cockpit menu: whoever wants the camera by itself wants
 * it facing the right way) or the switch file exists (park_reverse_view=1,
 * set by the installer); both are checked at every press. Otherwise it writes
 * what it would have done, so the log shows whether a car needs it.
 */
public final class ParkReverseViewPolicy {

    /** What the policy drives: send Audi's rear view request, write a log line. */
    public interface Press {
        void press();

        /** Audi's front view button. */
        void pressFront();

        void note(String msg);
    }

    /** Whether the driver switched the rule on. */
    public interface Switch {
        boolean on();
    }

    public static final long DELAY_MS = 300L;
    public static final String SWITCH_FILE = "/mnt/app/eso/bin/apps/cluster/park_reverse_view";
    public static final String FRONTVIEW = "FRONTVIEW";
    public static final String REARVIEW = "REARVIEW";

    private final Press press;
    private final Switch sw;
    private final long delayMs;
    private boolean reverse;
    private boolean armed;
    private boolean vps;
    private String mode = "NONE";
    private String view = "NONE";
    private boolean pending;
    private boolean pendingRear;    /* the waiting press: true = to the rear view, false = to the front view */
    /* one id per press that waits; a waiting thread only fires its own */
    private long requests;
    private long pendingRequest;

    public ParkReverseViewPolicy(Press press) {
        this(press, new Switch() {
            public boolean on() {
                try {
                    if (new File(System.getProperty("park.reverse.switch", SWITCH_FILE)).exists()) {
                        return true;
                    }
                } catch (Throwable t) {
                    // no file: the automatic camera decides
                }
                try {
                    return ParkAutoCameraPolicy.switchedOn();
                } catch (Throwable t) {
                    return false;
                }
            }
        }, DELAY_MS);
    }

    ParkReverseViewPolicy(Press press, Switch sw, long delayMs) {
        this.press = press;
        this.sw = sw;
        this.delayMs = delayMs;
    }

    /** Reverse gear engaged or not (Audi's reverseGearEngaged). */
    public void onReverse(boolean engaged) {
        Decision d;
        synchronized (this) {
            if (engaged == reverse) {
                return;
            }
            reverse = engaged;
            String cancelled = !pending ? null : engaged ? "forward: not pressed (reverse gear in again)"
                    : "reverse: not pressed (reverse gear out again)";
            pending = false;
            /* out: only a camera that runs now counts, so nothing stays armed for one opened later */
            armed = engaged;
            d = engaged || vps ? evaluate(engaged, cancelled) : new Decision(cancelled, false, 0L);
        }
        d.run();
    }

    /** A new parking display status: camera on or off, its mode and view (Audi's names). */
    public void onView(boolean vpsActive, String vpsMode, String vpsView) {
        Decision d;
        synchronized (this) {
            String m = String.valueOf(vpsMode);
            String v = String.valueOf(vpsView);
            if (vpsActive == vps && m.equals(mode) && v.equals(view)) {
                return;
            }
            vps = vpsActive;
            mode = m;
            view = v;
            String cancelled = null;
            if (pending) {
                cancelled = from(pendingRear).equals(v) && vpsActive
                        ? null
                        : label(pendingRear) + ": not pressed (view changed first: vps=" + vpsActive + " vpsMode=" + m
                                + " vpsView=" + v + ")";
            }
            if (cancelled != null) {
                pending = false;
                d = new Decision(cancelled, false, 0L);
            } else if (pending) {
                /* still the same view, only the mode changed: keep waiting */
                d = new Decision(null, false, 0L);
            } else {
                d = reverse && armed ? evaluate(true, null) : new Decision(null, false, 0L);
            }
        }
        d.run();
    }

    /** True while a press is waiting for its delay (for logs and tests). */
    public synchronized boolean isPending() {
        return pending;
    }

    /* the view a press leaves: the front view when it goes to the rear, and the other way round */
    private static String from(boolean toRear) {
        return toRear ? FRONTVIEW : REARVIEW;
    }

    private static String label(boolean toRear) {
        return toRear ? "reverse" : "forward";
    }

    /* under the lock. toRear: reverse gear is in and the rule is armed; else it just went out. first: a line to log before */
    private Decision evaluate(boolean toRear, String first) {
        if (!vps) {
            return new Decision(first, false, 0L);
        }
        armed = false;
        if (!toRear) {
            return evaluateFront(first);
        }
        if (!FRONTVIEW.equals(view)) {
            return new Decision("reverse: nothing to do (camera shows " + view + " in reverse gear)", false, 0L);
        }
        if (!"PARKBOX".equals(mode) && !"CROSSING".equals(mode)) {
            return new Decision("reverse: front view in mode " + mode + ", left alone (Audi's rear view button"
                    + " goes with PARKBOX and CROSSING only)", false, 0L);
        }
        if (!sw.on()) {
            return new Decision("reverse: camera shows the front view in reverse gear; neither park_reverse_view"
                    + " nor the automatic camera is on, nothing sent", false, 0L);
        }
        return schedule(true, first);
    }

    /* under the lock: reverse gear just went out and the camera runs */
    private Decision evaluateFront(String first) {
        String why = null;
        if (!REARVIEW.equals(view)) {
            why = "forward: nothing to do (camera shows " + view + ")";
        } else if (!"PARKBOX".equals(mode) && !"CROSSING".equals(mode)) {
            why = "forward: rear view in mode " + mode + ", left alone";
        } else if (!sw.on()) {
            why = "forward: camera shows the rear view; neither park_reverse_view nor the automatic camera is on,"
                    + " nothing sent";
        }
        if (why != null) {
            return new Decision(first != null ? first : why, false, 0L);
        }
        return schedule(false, first);
    }

    private Decision schedule(boolean toRear, String first) {
        pending = true;
        pendingRear = toRear;
        pendingRequest = ++requests;
        return new Decision(first, true, pendingRequest);
    }

    private final class Decision {
        final String say;
        final boolean schedule;
        final long id;

        Decision(String say, boolean schedule, long id) {
            this.say = say;
            this.schedule = schedule;
            this.id = id;
        }

        void run() {
            if (say != null) {
                press.note(say);
            }
            if (schedule) {
                start(id);
            }
        }
    }

    private void start(final long id) {
        try {
            Thread t = new Thread(new Runnable() {
                public void run() {
                    later(id);
                }
            }, "ParkReverseView");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            synchronized (this) {
                pending = false;
            }
            press.note("view: not pressed (no thread: " + t + ")");
        }
    }

    private void later(long id) {
        try {
            Thread.sleep(delayMs);
        } catch (InterruptedException e) {
            // go on: the checks below decide
        }
        boolean toRear;
        synchronized (this) {
            if (!pending || pendingRequest != id) {
                return;
            }
            pending = false;
            toRear = pendingRear;
            if (reverse != toRear || !vps || !from(toRear).equals(view)) {
                return;
            }
        }
        press.note(toRear
                ? "reverse: camera still shows the front view in reverse gear, pressing Audi's rear view button"
                : "forward: reverse gear is out and the camera still shows the rear view, pressing Audi's front view button");
        try {
            if (toRear) {
                press.press();
            } else {
                press.pressFront();
            }
        } catch (Throwable t) {
            press.note(label(toRear) + ": press failed: " + t);
        }
    }
}
