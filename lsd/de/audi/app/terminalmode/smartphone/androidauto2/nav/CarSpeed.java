/*
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK)
 *
 * Licensed under CC BY-NC-SA 4.0
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 * NOT FOR COMMERCIAL USE
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;

import org.dsi.ifc.base.DSIBase;
import org.dsi.ifc.base.DSIListener;
import org.dsi.ifc.carvehiclestates.DynamicVehicleInfoHighFrequent;
import org.dsi.ifc.global.CarBCSpeed;
import org.osgi.framework.ServiceReference;
import org.osgi.util.tracker.ServiceTrackerCustomizer;

import de.audi.app.terminalmode.IContext;

/**
 * The car's own speed for the turn animation, which starts earlier the faster
 * the car is (TurnAnimation.limitFor).
 *
 * DSICarVehicleStates, attribute 14 (dynamicVehicleInfoHighFrequent): Audi's
 * system bundle listens to the same one for its speed thresholds
 * (de.audi.bl.system.state.SysDSICVSListener, the classes are the same on
 * P2711 and P2873) and takes realVehicleSpeed, as this class does. Subscribed
 * like EvDataFeed: a java.lang.reflect.Proxy as the listener and a service
 * tracker on the interface.
 *
 * Without the service, or while it has no valid speed, TurnAnimation takes
 * the speed from the phone's distances. Runs only with the turn animation
 * installed. The log (hud-feed.log) has the first speed and every change
 * between a valid and no valid one, LOG_MAX lines a run.
 *
 * Java 1.4 source level. Never throws into the HMI.
 */
public final class CarSpeed implements InvocationHandler, ServiceTrackerCustomizer {

    private static final String SERVICE = "org.dsi.ifc.carvehiclestates.DSICarVehicleStates";
    private static final String LISTENER = "org.dsi.ifc.carvehiclestates.DSICarVehicleStatesListener";
    private static final int ATTR_HIGH_FREQUENT = 14;
    private static final String UPDATE = "updateDynamicVehicleInfoHighFrequent";
    private static final int VALID = 1;         /* the update's flag and CarConstants.BCVALUESTATE_VALID */
    private static final int MPH = 1;           /* CarConstants.SPEEDUNIT_MPH; 0 = km/h */
    private static final int LOG_MAX = 20;

    private static CarSpeed instance;

    private final IContext context;
    private Object listener;
    private int lines;
    private int known = -1;     /* the last update: 1 = a valid speed, 0 = none, -1 = no update yet */

    private CarSpeed(IContext context) {
        this.context = context;
    }

    /** Subscribes once, when the turn animation is installed. */
    public static synchronized void start(IContext context) {
        if (instance != null || !TurnAnimation.on()) {
            return;
        }
        instance = new CarSpeed(context);
        try {
            instance.open();
        } catch (Throwable t) {
            HudTurnFeed.log("car speed: not subscribed, the phone's distances give it: " + t);
        }
    }

    private void open() throws Exception {
        ClassLoader cl = getClass().getClassLoader();
        listener = Proxy.newProxyInstance(cl, new Class[] { Class.forName(LISTENER, true, cl) }, this);
        try {
            context.getServiceManager().registerDSIListener(0, LISTENER, (DSIListener) listener);
        } catch (Throwable t) {
            HudTurnFeed.log("car speed: registerDSIListener failed (continuing): " + t);
        }
        context.getServiceManager().createServiceTracker(Class.forName(SERVICE, true, cl), this).open();
    }

    public Object addingService(ServiceReference reference) {
        Object service = null;
        try {
            service = context.getServiceManager().getService(reference);
            ((DSIBase) service).setNotification(new int[] { ATTR_HIGH_FREQUENT }, (DSIListener) listener);
            HudTurnFeed.log("car speed: subscribed");
        } catch (Throwable t) {
            HudTurnFeed.log("car speed: not subscribed, the phone's distances give it: " + t);
        }
        return service;
    }

    public void modifiedService(ServiceReference reference, Object service) {
    }

    public void removedService(ServiceReference reference, Object service) {
        TurnAnimation.carSpeed(-1);
        HudTurnFeed.log("car speed: service gone, the phone's distances give it");
    }

    /* every callback of the listener lands here; all but one are of no interest */
    public Object invoke(Object proxy, Method method, Object[] args) {
        String name = method.getName();
        if (UPDATE.equals(name)) {
            try {
                update(args);
            } catch (Throwable t) {
                TurnAnimation.carSpeed(-1);
                log("car speed: update failed: " + t);
            }
        } else if ("hashCode".equals(name)) {
            return new Integer(System.identityHashCode(proxy));
        } else if ("equals".equals(name)) {
            return Boolean.valueOf(args != null && args.length == 1 && proxy == args[0]);
        } else if ("toString".equals(name)) {
            return "CarSpeed$listener";
        }
        return null;
    }

    private void update(Object[] args) {
        CarBCSpeed s = null;
        if (((Integer) args[1]).intValue() == VALID && args[0] != null) {
            s = ((DynamicVehicleInfoHighFrequent) args[0]).getRealVehicleSpeed();
        }
        int mms = millimetres(s);
        TurnAnimation.carSpeed(mms);
        int now = mms >= 0 ? 1 : 0;
        if (now != known) {
            known = now;
            log(s == null ? "car speed: update without a speed"
                    : "car speed: " + (mms >= 0 ? "valid" : "not valid") + ", value " + s.getSpeedValue() + ", unit "
                            + s.getSpeedUnit() + ", state " + s.getSpeedValueState());
        }
    }

    /** Millimetres a second, -1 without a valid speed. */
    static int millimetres(CarBCSpeed s) {
        if (s == null || s.getSpeedValueState() != VALID) {
            return -1;
        }
        double kmh = s.getSpeedUnit() == MPH ? s.getSpeedValue() * 1.609344 : s.getSpeedValue();
        return kmh >= 0.0 && kmh < 400.0 ? (int) (kmh * 1000000.0 / 3600.0) : -1;
    }

    private void log(String line) {
        if (lines < LOG_MAX) {
            ++lines;
            HudTurnFeed.log(line);
        }
    }
}
