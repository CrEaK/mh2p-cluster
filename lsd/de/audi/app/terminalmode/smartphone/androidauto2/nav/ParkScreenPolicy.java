package de.audi.app.terminalmode.smartphone.androidauto2.nav;

/**
 * Decides when Audi's HighPriorityResourceTracker may take the MMI screen
 * from the phone for the parking display (plan: PLAN-carplay-parksensoren.md,
 * stage 2). Plain Java, no Audi types, so it is tested on the Mac.
 *
 * Audi takes the screen for every parking display (pdc || vps || pla || ara),
 * also for the sensors alone, which Audi itself shows as a partial popup on
 * the right half. With CarPlay as the active device this policy differs in
 * one case only, the sensors alone:
 *  - camera (vps), park assist (pla), manoeuvre assist (ara): take the screen
 *    at once, as Audi does;
 *  - nothing shown: give it back at once, as Audi does;
 *  - sensors alone from the start (while driving): never take it;
 *  - sensors alone after the screen was taken (camera switched to the
 *    sensors): give it back once that lasted RELEASE_DELAY_MS, so a quick
 *    switch back to the camera does not flip the screen twice.
 * Without CarPlay (Android Auto, nothing) it is Audi's rule. Taking the
 * screen is never delayed; only giving it back is.
 */
public final class ParkScreenPolicy {

    /** What the policy drives: Audi's activateParkingSystem(boolean). */
    public interface Takeover {
        void set(boolean takeScreen, String why);
    }

    public static final long RELEASE_DELAY_MS = 2000L;

    private final Takeover takeover;
    private final long releaseDelayMs;
    /* null until the first decision, then Boolean.TRUE/FALSE as last passed on */
    private Boolean held;
    /* bumped on every status; a pending release only runs if it still matches */
    private long generation;
    private boolean releaseThreadRunning;
    private long releaseDue;
    private long releaseGeneration;

    public ParkScreenPolicy(Takeover takeover) {
        this(takeover, RELEASE_DELAY_MS);
    }

    ParkScreenPolicy(Takeover takeover, long releaseDelayMs) {
        this.takeover = takeover;
        this.releaseDelayMs = releaseDelayMs;
    }

    /**
     * A new parking display status. unknown = the status could not be read:
     * then Audi's rule (take the screen if anything at all may be shown).
     */
    public void onStatus(boolean pdc, boolean vps, boolean pla, boolean ara, boolean carPlay, boolean unknown) {
        boolean active = pdc || vps || pla || ara;
        boolean decided;
        boolean take = false;
        String why;
        synchronized (this) {
            if (unknown) {
                take = true;
                why = "status unreadable, Audi takeover";
                decided = true;
            } else if (!active) {
                take = false;
                why = "parking display off";
                decided = true;
            } else if (vps || pla || ara) {
                take = true;
                why = vps ? "camera" : (pla ? "park assist" : "manoeuvre assist");
                decided = true;
            } else if (!carPlay) {
                take = true;
                why = "sensors, no CarPlay: Audi takeover";
                decided = true;
            } else if (held == null || !held.booleanValue()) {
                take = false;
                why = "sensors only: CarPlay stays";
                decided = true;
            } else {
                /* sensors only while the screen is taken: release later; a
                 * repeat of the same status keeps the pending release */
                if (!(releaseThreadRunning && releaseGeneration == generation)) {
                    generation++;
                    scheduleRelease();
                }
                why = null;
                decided = false;
            }
            if (decided) {
                /* any other status cancels a pending release */
                generation++;
            }
            if (decided && held != null && held.booleanValue() == take) {
                return;
            }
            if (decided) {
                held = take ? Boolean.TRUE : Boolean.FALSE;
            }
        }
        if (decided) {
            takeover.set(take, why);
        }
    }

    /** True while the policy has Audi's takeover in force (for logs and tests). */
    public synchronized boolean isHeld() {
        return held != null && held.booleanValue();
    }

    private void scheduleRelease() {
        /* called with the lock held */
        releaseDue = System.currentTimeMillis() + releaseDelayMs;
        releaseGeneration = generation;
        if (releaseThreadRunning) {
            notifyAll();
            return;
        }
        releaseThreadRunning = true;
        try {
            Thread t = new Thread(new Runnable() {
                public void run() {
                    releaseLoop();
                }
            }, "ParkScreenRelease");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            /* no thread: keep Audi's takeover, the safe side */
            releaseThreadRunning = false;
        }
    }

    private void releaseLoop() {
        boolean release = false;
        synchronized (this) {
            try {
                while (true) {
                    long wait = releaseDue - System.currentTimeMillis();
                    if (wait <= 0L) {
                        break;
                    }
                    wait(wait);
                }
            } catch (InterruptedException e) {
                /* keep Audi's takeover */
            }
            releaseThreadRunning = false;
            if (releaseGeneration == generation && held != null && held.booleanValue()) {
                held = Boolean.FALSE;
                release = true;
            }
        }
        if (release) {
            takeover.set(false, "sensors only for " + releaseDelayMs + " ms: CarPlay back");
        }
    }
}
