package de.audi.app.terminalmode.interapp;

import de.audi.app.car.api.services.ICarGeneralVehicleStatesService;
import de.audi.app.car.api.services.ICarParkingSystemService;
import de.audi.app.car.api.sys.resources.parkingsystem.IParkingSystemStateResource;
import de.audi.app.car.api.typedef.parkingsystem.IParkingSystemTypeCollection;
import de.audi.app.terminalmode.IContext;
import de.audi.app.terminalmode.device.TMDevice;
import de.audi.app.terminalmode.osgi.IServiceManager;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ParkAutoCameraPolicy;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ParkReverseViewPolicy;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ParkScreenPolicy;
import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ParkWatch;
import de.audi.atip.utils.generics.Consumer;
import de.audi.atip.utils.reactive.observables.Subscription;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;
import org.osgi.util.tracker.ServiceTracker;
import org.osgi.util.tracker.ServiceTrackerCustomizer;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

/**
 * Replaces Audi's anonymous class HighPriorityResourceTracker$6, the OSGi
 * customizer that hands the tracker the parking service (plan:
 * PLAN-carplay-parksensoren.md, stage 2). Only this class is replaced; the
 * tracker itself stays Audi's (P2711 and P2873 have the same code here).
 *
 * Audi's $6 subscribes to state().systemActive() (= pdc || vps || pla || ara)
 * and passes every change to the tracker's private activateParkingSystem,
 * which takes the MMI screen from the phone. This one subscribes to
 * state().displayStatus() and lets ParkScreenPolicy decide, so that CarPlay
 * stays beside Audi's sensor popup. Camera, park assist and manoeuvre assist
 * take the screen at once as before; the parking display itself, its popup
 * and its tones are not touched (they do not run through this class).
 *
 * With CarPlay the takeover leaves out one step of Audi's
 * activateParkingSystem(true): the toggle of SWITCH_TO_MAIN_WIZARD_CHOICE,
 * Audi's jump to the MMI main menu. Without it the MMI stays on CarPlay
 * behind the camera, so CarPlay is there again when the camera closes (with
 * Audi's jump the driver lands in the main menu). The other steps are
 * Audi's: screen blocked by the camera, rvcActive, MURVCActive. If any of
 * them cannot be reached, Audi's method runs, jump included.
 *
 * It also starts ParkAutoCameraPolicy: with the park_auto_camera switch,
 * when the sensors come on by themselves it presses Audi's camera button
 * once, with the request Audi's CameraOnOffHandler builds after a display
 * that was off.
 *
 * And ParkReverseViewPolicy: it logs the camera view and the reverse gear
 * (from ICarGeneralVehicleStatesService, found by name), and with the
 * park_reverse_view switch presses Audi's rear view button once when the
 * camera still shows the front view in reverse gear, and Audi's front view
 * button once when reverse gear goes out while it shows the rear view.
 *
 * It ships in its own jar (ClusterIntegration_ParkSensors.jar), which the
 * installer adds only with carplay_park_sensors=1 on Audi P2711/P2873;
 * without the jar Audi's class runs unchanged.
 *
 * Anything this class cannot do the way it was checked on P2711 falls back
 * to Audi's behaviour: if the policy cannot be set up, it subscribes to
 * systemActive exactly like Audi's $6. Only if the tracker's private method
 * cannot be reached at all is there no screen takeover (logged).
 */
class HighPriorityResourceTracker$6 implements ServiceTrackerCustomizer {

    private final HighPriorityResourceTracker tracker;
    private Method activate;
    private Subscription subscription;
    private ParkScreenPolicy policy;
    private ParkAutoCameraPolicy autoCamera;
    private volatile IParkingSystemStateResource stateResource;
    private volatile ICarParkingSystemService parkingService;
    /* the last pdcMode that was not the automatic activation (DEFAULT, FLANKGUARD) */
    private volatile IParkingSystemTypeCollection.PdcModes basePdcMode;
    private ParkReverseViewPolicy reverseView;
    private volatile IParkingSystemTypeCollection.DisplayStatus lastStatus;
    private String lastViewLine;
    private String lastReverse;
    private ServiceTracker vehicleTracker;
    private Subscription reverseSubscription;

    private static final String VEHICLE_STATES_SERVICE = "de.audi.app.car.api.services.ICarGeneralVehicleStatesService";

    private static final int SWITCH_TO_MAIN_WIZARD_CHOICE = 3200014;
    private static final int SMARTPHONE_SCREEN_BLOCKED_CHOICE = 3200013;

    HighPriorityResourceTracker$6(HighPriorityResourceTracker tracker) {
        this.tracker = tracker;
    }

    public Object addingService(ServiceReference reference) {
        IServiceManager sm = (IServiceManager) field("serviceManager");
        if (sm == null) {
            note("HighPriorityResourceTracker.serviceManager not readable: no parking screen takeover");
            return null;
        }
        Object service = sm.getService(reference);
        if (!(service instanceof ICarParkingSystemService)) {
            sm.releaseService(reference);
            return service;
        }
        ICarParkingSystemService parking = (ICarParkingSystemService) service;
        setField("carParkingSystemService", parking);
        IParkingSystemStateResource state = parking.state();
        setField("parkingSystemStateResource", state);
        stateResource = state;
        parkingService = parking;
        activate = activateMethod();
        if (activate == null) {
            note("HighPriorityResourceTracker.activateParkingSystem not found: no parking screen takeover");
            return parking;
        }
        cancel();
        try {
            policy = new ParkScreenPolicy(new ParkScreenPolicy.Takeover() {
                public void set(boolean take, String why) {
                    note("screen " + (take ? "to Audi" : "to the phone") + " (" + why + ")");
                    callActivate(take);
                }
            });
            try {
                autoCamera = new ParkAutoCameraPolicy(new ParkAutoCameraPolicy.Press() {
                    public void press() {
                        pressCamera();
                    }

                    public void note(String msg) {
                        log(msg);
                    }
                });
            } catch (Throwable t) {
                autoCamera = null;
                note("automatic camera not set up: " + t);
            }
            try {
                reverseView = new ParkReverseViewPolicy(new ParkReverseViewPolicy.Press() {
                    public void press() {
                        pressView(true);
                    }

                    public void pressFront() {
                        pressView(false);
                    }

                    public void note(String msg) {
                        log(msg);
                    }
                });
            } catch (Throwable t) {
                reverseView = null;
                note("rear view rule not set up: " + t);
            }
            subscription = state.displayStatus().subscribe(new Consumer() {
                public void accept(Object status) {
                    onDisplayStatus(status);
                }
            });
            note("rule on: CarPlay stays beside the sensor popup (ClusterIntegration_ParkSensors.jar)");
            openVehicleTracker(sm);
        } catch (Throwable t) {
            note("rule not set up (" + t + "), Audi's rule instead");
            policy = null;
            subscribeStock(state);
        }
        return parking;
    }

    public void modifiedService(ServiceReference reference, Object service) {
    }

    public void removedService(ServiceReference reference, Object service) {
        cancel();
        closeVehicleTracker();
        setField("carParkingSystemService", null);
        IServiceManager sm = (IServiceManager) field("serviceManager");
        if (sm != null) {
            sm.releaseService(reference);
        }
    }

    // ---- the rule --------------------------------------------------------------

    private void onDisplayStatus(Object status) {
        ParkScreenPolicy p = policy;
        if (p == null || status == null) {
            return;
        }
        if (!(status instanceof IParkingSystemTypeCollection.DisplayStatus)) {
            p.onStatus(false, false, false, false, false, true);
            return;
        }
        IParkingSystemTypeCollection.DisplayStatus d = (IParkingSystemTypeCollection.DisplayStatus) status;
        boolean carPlay = carPlayActive();
        p.onStatus(d.pdcActive, d.vpsActive, d.plaActive, d.araActive, carPlay, false);
        autoCameraStatus(d);
        reverseViewStatus(d);
    }

    // ---- the rear view in reverse gear --------------------------------------------

    private void reverseViewStatus(IParkingSystemTypeCollection.DisplayStatus d) {
        lastStatus = d;
        try {
            String line = "view vps=" + d.vpsActive + " vpsMode=" + d.vpsMode + " vpsScreen=" + d.vpsScreen
                    + " vpsView=" + d.vpsView + " bowl=" + d.vpsBowl;
            boolean changed;
            synchronized (this) {
                changed = !line.equals(lastViewLine);
                lastViewLine = line;
            }
            if (changed) {
                log(line);
            }
            ParkReverseViewPolicy r = reverseView;
            if (r != null) {
                r.onView(d.vpsActive, String.valueOf(d.vpsMode), String.valueOf(d.vpsView));
            }
        } catch (Throwable t) {
            note("rear view rule: " + t);
        }
    }

    private void onReverseGear(Object engaged) {
        boolean on = Boolean.TRUE.equals(engaged);
        String v = String.valueOf(engaged);
        boolean changed;
        synchronized (this) {
            changed = !v.equals(lastReverse);
            lastReverse = v;
        }
        if (changed) {
            log("reverse gear=" + v);
        }
        ParkReverseViewPolicy r = reverseView;
        if (r != null && engaged instanceof Boolean) {
            r.onReverse(on);
        }
    }

    /**
     * Audi's rear view button in the camera view
     * (ParkingSystemDisplayComponentRevo$VpsPresetSetConsumer, items 3 and 4):
     * the current status with vpsView REARVIEW and bowl 0, the mode kept.
     */
    private void pressView(boolean rear) {
        String who = rear ? "reverse" : "forward";
        IParkingSystemStateResource state = stateResource;
        IParkingSystemTypeCollection.DisplayStatus d = lastStatus;
        if (state == null || d == null || !d.vpsActive) {
            log(who + ": not pressed (no parking service or no camera)");
            return;
        }
        if (!rear && noFrontCamera()) {
            log("forward: not pressed (no front camera on this car)");
            return;
        }
        IParkingSystemTypeCollection.VpsViews view = rear ? IParkingSystemTypeCollection.VpsViews.REARVIEW
                : IParkingSystemTypeCollection.VpsViews.FRONTVIEW;
        IParkingSystemTypeCollection.DisplayStatus request = new IParkingSystemTypeCollection.DisplayStatus(
                d.pdcActive, d.pdcMode, d.vpsActive, d.vpsMode, d.vpsScreen,
                view, 0,
                d.plaActive, d.plaMode, d.araActive, d.araMode);
        log(who + ": request vpsMode=" + d.vpsMode + " vpsScreen=" + d.vpsScreen + " vpsView=" + view);
        state.displayCtrl().accept(request);
    }

    /* ICarGeneralVehicleStatesService by name, as ParkWatch finds the parking service */
    private void openVehicleTracker(IServiceManager sm) {
        try {
            final BundleContext ctx = sm.getBundleContext();
            if (ctx == null) {
                note("reverse gear not watched (no bundle context)");
                return;
            }
            closeVehicleTracker();
            vehicleTracker = new ServiceTracker(ctx, VEHICLE_STATES_SERVICE, new ServiceTrackerCustomizer() {
                public Object addingService(ServiceReference ref) {
                    Object s = ctx.getService(ref);
                    if (s instanceof ICarGeneralVehicleStatesService) {
                        subscribeReverse((ICarGeneralVehicleStatesService) s);
                    } else {
                        note("vehicle states service has an unexpected class: "
                                + (s == null ? "null" : s.getClass().getName()));
                    }
                    return s;
                }

                public void modifiedService(ServiceReference ref, Object s) {
                }

                public void removedService(ServiceReference ref, Object s) {
                    cancelReverse();
                    try {
                        ctx.ungetService(ref);
                    } catch (Throwable t) {
                        // nothing to do
                    }
                }
            });
            vehicleTracker.open();
        } catch (Throwable t) {
            note("reverse gear not watched: " + t);
        }
    }

    private void subscribeReverse(ICarGeneralVehicleStatesService s) {
        try {
            cancelReverse();
            reverseSubscription = s.generalVehicleStates().reverseGearEngaged().subscribe(new Consumer() {
                public void accept(Object engaged) {
                    onReverseGear(engaged);
                }
            });
            note("reverse gear watched (" + s.getClass().getName() + ")");
        } catch (Throwable t) {
            note("reverse gear not watched: " + t);
        }
    }

    private void cancelReverse() {
        try {
            if (reverseSubscription != null) {
                reverseSubscription.cancel();
            }
        } catch (Throwable t) {
            // nothing to do
        }
        reverseSubscription = null;
    }

    private void closeVehicleTracker() {
        cancelReverse();
        try {
            if (vehicleTracker != null) {
                vehicleTracker.close();
            }
        } catch (Throwable t) {
            // nothing to do
        }
        vehicleTracker = null;
    }

    // ---- the automatic camera ---------------------------------------------------

    private void autoCameraStatus(IParkingSystemTypeCollection.DisplayStatus d) {
        ParkAutoCameraPolicy a = autoCamera;
        if (a == null) {
            return;
        }
        try {
            IParkingSystemTypeCollection.PdcModes m = d.pdcMode;
            if (m == IParkingSystemTypeCollection.PdcModes.DEFAULT
                    || m == IParkingSystemTypeCollection.PdcModes.FLANKGUARD) {
                basePdcMode = m;
            }
            String mode = m == IParkingSystemTypeCollection.PdcModes.AUTO_ACTIVATION
                    ? ParkAutoCameraPolicy.AUTO_ACTIVATION : String.valueOf(m);
            a.onStatus(d.pdcActive, mode, d.vpsActive, d.plaActive, d.araActive);
        } catch (Throwable t) {
            note("automatic camera: " + t);
        }
    }

    /**
     * Audi's camera button in the sensor popup, as CameraOnOffHandler$1/$4
     * build it after a display that was off: sensors on in Audi's own mode
     * (FLANKGUARD with 360-degree sensors, else DEFAULT), camera on, parking
     * box, split screen with the front view (full screen rear view if the car
     * has no front camera), nothing else.
     */
    private void pressCamera() {
        IParkingSystemStateResource state = stateResource;
        if (state == null) {
            log("autocam: not pressed (no parking service)");
            return;
        }
        IParkingSystemTypeCollection.PdcModes pdcMode = basePdcMode;
        String modeFrom = "seen before";
        if (pdcMode == null) {
            pdcMode = IParkingSystemTypeCollection.PdcModes.FLANKGUARD;
            modeFrom = "not seen yet, assumed";
        }
        IParkingSystemTypeCollection.VpsScreens screen = IParkingSystemTypeCollection.VpsScreens.SPLITSCREEN;
        IParkingSystemTypeCollection.VpsViews view = IParkingSystemTypeCollection.VpsViews.FRONTVIEW;
        if (noFrontCamera()) {
            screen = IParkingSystemTypeCollection.VpsScreens.FULLSCREEN;
            view = IParkingSystemTypeCollection.VpsViews.REARVIEW;
        }
        IParkingSystemTypeCollection.DisplayStatus request = new IParkingSystemTypeCollection.DisplayStatus(
                true, pdcMode, true, IParkingSystemTypeCollection.VpsModes.PARKBOX, screen, view, 0,
                false, IParkingSystemTypeCollection.PlaModes.NONE,
                false, IParkingSystemTypeCollection.AraModes.NONE);
        log("autocam: request pdcMode=" + pdcMode + " (" + modeFrom + ") vpsScreen=" + screen
                + " vpsView=" + view);
        state.displayCtrl().accept(request);
    }

    private boolean noFrontCamera() {
        try {
            ICarParkingSystemService s = parkingService;
            Object c = s.vps().cameraStates().get();
            if (c instanceof IParkingSystemTypeCollection.VpsCameraStatesContainer) {
                return ((IParkingSystemTypeCollection.VpsCameraStatesContainer) c).getFrontCamera()
                        == IParkingSystemTypeCollection.VpsCameraStates.NOT_EXISTING;
            }
        } catch (Throwable t) {
            // unknown: Audi's default, the front view
        }
        return false;
    }

    /** Audi's $6: systemActive, distinct, straight to activateParkingSystem. */
    private void subscribeStock(IParkingSystemStateResource state) {
        try {
            subscription = state.systemActive().distinctUntilChanged().subscribe(new Consumer() {
                public void accept(Object active) {
                    callAudi(Boolean.TRUE.equals(active));
                    scheduleSnapshots();
                }
            });
        } catch (Throwable t) {
            note("Audi's rule not set up either: " + t);
        }
    }

    private void callActivate(boolean take) {
        if (!(take && takeKeepingCarPlay())) {
            callAudi(take);
        }
        scheduleSnapshots();
    }

    private void callAudi(boolean take) {
        try {
            activate.invoke(tracker, new Object[] {take ? Boolean.TRUE : Boolean.FALSE});
        } catch (Throwable t) {
            note("activateParkingSystem(" + take + ") failed: " + t);
        }
    }

    /**
     * Audi's activateParkingSystem(true) for CarPlay without the toggle of
     * SWITCH_TO_MAIN_WIZARD_CHOICE: screen blocked by the camera, rvcActive
     * (which makes the tracker take the screen), MURVCActive. False, and
     * nothing done, if the device is not CarPlay or a step is out of reach
     * before the first change; then the caller runs Audi's method.
     */
    private boolean takeKeepingCarPlay() {
        try {
            IContext ctx = (IContext) field("context");
            if (ctx == null) {
                return false;
            }
            TMDevice device = ctx.getDeviceManager().getActiveDevice();
            if (device == null || !device.isCarplayDevice()) {
                return false;
            }
            Method blockedBy = privateMethod("getScreenBlockedByRVCModel", 1);
            Object rvc = field("rvcActive");
            Object props = field("smartphoneProperties");
            if (blockedBy == null || !(rvc instanceof Consumer) || props == null) {
                note("CarPlay view not kept (tracker fields out of reach), Audi's takeover with the jump to the main menu");
                return false;
            }
            Method muGetter = publicMethod(props, "getPropertyMURVCActive");
            Object mu = muGetter == null ? null : muGetter.invoke(props, new Object[0]);
            ChoiceModelApp blocked = ctx.getChoiceModel(SMARTPHONE_SCREEN_BLOCKED_CHOICE);
            if (!(mu instanceof Consumer) || blocked == null) {
                note("CarPlay view not kept (MURVCActive or the blocked model out of reach), Audi's takeover with the jump to the main menu");
                return false;
            }
            int value = ((Integer) blockedBy.invoke(tracker, new Object[] {device})).intValue();
            blocked.setValue(value);
            ((Consumer) rvc).accept(Boolean.TRUE);
            ((Consumer) mu).accept(Boolean.TRUE);
            note("CarPlay view kept behind the camera (no jump to the main menu), screenBlocked=" + value);
            return true;
        } catch (Throwable t) {
            note("CarPlay view not kept (" + t + "), Audi's takeover with the jump to the main menu");
            return false;
        }
    }

    private void scheduleSnapshots() {
        try {
            ParkWatch.scheduleSnapshots();
        } catch (Throwable t) {
            // ParkWatch missing: no log, nothing else
        }
    }

    private boolean carPlayActive() {
        try {
            IContext ctx = (IContext) field("context");
            TMDevice d = ctx.getDeviceManager().getActiveDevice();
            return d != null && d.isCarplayDevice();
        } catch (Throwable t) {
            /* unknown: Audi's rule */
            return false;
        }
    }

    private void cancel() {
        try {
            if (subscription != null) {
                subscription.cancel();
            }
        } catch (Throwable t) {
            // nothing to do
        }
        subscription = null;
    }

    // ---- reaching into Audi's tracker -------------------------------------------

    private Method activateMethod() {
        try {
            Method m = tracker.getClass().getDeclaredMethod("activateParkingSystem",
                    new Class[] {Boolean.TYPE});
            m.setAccessible(true);
            return m;
        } catch (Throwable t) {
            return null;
        }
    }

    private Method privateMethod(String name, int params) {
        try {
            Method[] ms = tracker.getClass().getDeclaredMethods();
            for (int i = 0; i < ms.length; i++) {
                if (ms[i].getName().equals(name) && ms[i].getParameterTypes().length == params) {
                    ms[i].setAccessible(true);
                    return ms[i];
                }
            }
        } catch (Throwable t) {
            // out of reach
        }
        return null;
    }

    private static Method publicMethod(Object o, String name) {
        try {
            Method m = o.getClass().getMethod(name, new Class[0]);
            m.setAccessible(true);
            return m;
        } catch (Throwable t) {
            return null;
        }
    }

    private Object field(String name) {
        try {
            Field f = tracker.getClass().getDeclaredField(name);
            f.setAccessible(true);
            return f.get(tracker);
        } catch (Throwable t) {
            return null;
        }
    }

    private void setField(String name, Object value) {
        try {
            Field f = tracker.getClass().getDeclaredField(name);
            f.setAccessible(true);
            f.set(tracker, value);
        } catch (Throwable t) {
            // only Audi's bookkeeping; the tracker does not read these fields
        }
    }

    private static void note(String msg) {
        log("rule: " + msg);
    }

    private static void log(String msg) {
        try {
            ParkWatch.note(msg);
        } catch (Throwable t) {
            // ParkWatch missing: no log
        }
    }
}
