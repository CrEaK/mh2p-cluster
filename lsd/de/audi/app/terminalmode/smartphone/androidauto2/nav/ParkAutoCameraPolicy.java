package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.io.File;

/**
 * Decides when to press Audi's camera button for the driver (plan:
 * PLAN-carplay-parksensoren.md, "Erweiterung"). Plain Java, no Audi types,
 * so it is tested on the Mac.
 *
 * When the parking sensors come on by themselves while driving slowly
 * (pdcMode AUTO_ACTIVATION), Audi shows the sensor popup. The camera button
 * in that popup sends a display request to the parking control unit, which
 * then switches the camera on. This policy asks for that press once per
 * automatic activation:
 *  - armed when the parking display is off;
 *  - sensors alone with AUTO_ACTIVATION while armed: wait DELAY_MS, so that
 *    Audi's popup is up, then press once if nothing else changed meanwhile;
 *  - any other parking display (park button, reverse gear, camera, park
 *    assist) disarms it until the display is off again; so does the press.
 * The driver keeps the last word: switching back to the sensors is never
 * undone, and the press only ever asks for "camera on". The control unit
 * decides whether the camera comes.
 *
 * It only presses while the switch file exists (park_auto_camera=1, set by
 * the installer) or the cockpit menu's row "Auto Park Camera" is on
 * (ModSettings; the row wins once it was used); checked at every automatic
 * activation.
 */
public final class ParkAutoCameraPolicy {

    /** What the policy drives: send Audi's camera request, write a log line. */
    public interface Press {
        void press();

        void note(String msg);
    }

    /** Whether the driver switched the automatic camera on. */
    public interface Switch {
        boolean on();
    }

    public static final long DELAY_MS = 300L;
    public static final String SWITCH_FILE = "/mnt/app/eso/bin/apps/cluster/park_auto_camera";
    public static final String AUTO_ACTIVATION = "AUTO_ACTIVATION";

    private final Press press;
    private final Switch sw;
    private final long delayMs;
    private boolean armed;
    /* bumped on every status that is not the automatic activation itself */
    private long generation;
    private boolean pending;
    private long pendingGeneration;

    public ParkAutoCameraPolicy(Press press) {
        this(press, new Switch() {
            public boolean on() {
                return switchedOn();
            }
        }, DELAY_MS);
    }

    /**
     * Whether the driver switched the automatic camera on: what the cockpit
     * menu's row stored (ModSettings, in the navigation jar), else the switch
     * file. ParkReverseViewPolicy follows it too.
     */
    public static boolean switchedOn() {
        boolean file;
        try {
            file = new File(System.getProperty("park.autocam.switch", SWITCH_FILE)).exists();
        } catch (Throwable t) {
            return false;
        }
        try {
            return ModSettings.on(ModSettings.AUTO_CAMERA, file);
        } catch (Throwable t) {
            return file;
        }
    }

    ParkAutoCameraPolicy(Press press, Switch sw, long delayMs) {
        this.press = press;
        this.sw = sw;
        this.delayMs = delayMs;
    }

    /** A new parking display status; pdcMode is the name of Audi's PdcModes value. */
    public void onStatus(boolean pdc, String pdcMode, boolean vps, boolean pla, boolean ara) {
        String say = null;
        boolean schedule = false;
        long gen = 0L;
        synchronized (this) {
            boolean active = pdc || vps || pla || ara;
            boolean autoOnly = pdc && !vps && !pla && !ara && AUTO_ACTIVATION.equals(pdcMode);
            if (!active) {
                if (pending) {
                    say = "autocam: not pressed (parking display off again)";
                }
                generation++;
                pending = false;
                armed = true;
            } else if (autoOnly) {
                if (armed) {
                    armed = false;
                    if (sw.on()) {
                        generation++;
                        pending = true;
                        pendingGeneration = generation;
                        gen = generation;
                        schedule = true;
                    } else {
                        say = "autocam: off (sensors came by themselves, no park_auto_camera switch)";
                    }
                }
                /* a repeat of the same status keeps a pending press */
            } else {
                if (pending) {
                    say = "autocam: not pressed (display changed first: pdc=" + pdc + " pdcMode=" + pdcMode
                            + " vps=" + vps + " pla=" + pla + " ara=" + ara + ")";
                }
                generation++;
                pending = false;
                armed = false;
            }
        }
        if (say != null) {
            press.note(say);
        }
        if (schedule) {
            start(gen);
        }
    }

    /** True while a press is waiting for its delay (for logs and tests). */
    public synchronized boolean isPending() {
        return pending;
    }

    private void start(final long gen) {
        try {
            Thread t = new Thread(new Runnable() {
                public void run() {
                    later(gen);
                }
            }, "ParkAutoCamera");
            t.setDaemon(true);
            t.setPriority(Thread.NORM_PRIORITY);
            t.start();
        } catch (Throwable t) {
            synchronized (this) {
                pending = false;
            }
            press.note("autocam: not pressed (no thread: " + t + ")");
        }
    }

    private void later(long gen) {
        try {
            Thread.sleep(delayMs);
        } catch (InterruptedException e) {
            // go on: the generation check below decides
        }
        synchronized (this) {
            if (!pending || pendingGeneration != gen || generation != gen) {
                return;
            }
            pending = false;
        }
        press.note("autocam: sensors came by themselves, pressing Audi's camera button");
        try {
            press.press();
        } catch (Throwable t) {
            press.note("autocam: press failed: " + t);
        }
    }
}
