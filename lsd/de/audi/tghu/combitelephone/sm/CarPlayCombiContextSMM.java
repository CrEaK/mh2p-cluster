/*
 * CarPlayCombiContextSMM - Audi's state machine of the cockpit's phone tab (CombiContextSMM, terminal
 * 1 "Cluster"), unchanged except for the models it reads while CarPlay runs.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * Why and what: see nav/CarPlayCockpitView. While CarPlay is the active smartphone, every guard of
 * this state machine sees a ready hands-free phone (no CarPlay in 301401 and 2500509, power state 9,
 * lock state 2), so neither the tab nor the call-list popup goes to KOMBI_PHONE_INIT_CARPLAY. The models themselves are not touched: the MMI's own phone, which reads
 * the same models, sees the real values. Only reads made while a guard is checked (checkGuard) are
 * changed; mediators and actions that look models up (and may register listeners on them) always get
 * the real ones. Built by the shadowed Activator of this package. Any failure falls back to the real
 * model.
 */
package de.audi.tghu.combitelephone.sm;

import java.util.NoSuchElementException;

import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCockpitView;
import de.audi.atip.base.IFrameworkAccess;
import de.audi.atip.hmi.model.ChoiceModel;
import de.audi.atip.hmi.model.HMIModel;

public class CarPlayCombiContextSMM
extends CombiContextSMM {
    /** Fixed models the guards see while CarPlay runs, one per changed model (see CarPlayCockpitView). */
    private final FixedChoice phoneAsiView = new FixedChoice(CarPlayCockpitView.ASI_DEVICE_TYPE, CarPlayCockpitView.ASI_NOT_CONNECTED);
    private final FixedChoice conAsiView = new FixedChoice(CarPlayCockpitView.CON_ASI_DEVICE_TYPE, CarPlayCockpitView.ASI_NOT_CONNECTED);
    private final FixedChoice powerView = new FixedChoice(CarPlayCockpitView.POWER_STATE, CarPlayCockpitView.POWER_ATTACHED);
    private final FixedChoice lockView = new FixedChoice(CarPlayCockpitView.DSI_LOCK_STATE, CarPlayCockpitView.LOCK_NONE);
    /** fav1: the options menu (see CarPlayCockpitView). */
    private final FixedChoice smartphoneView = new FixedChoice(CarPlayCockpitView.ACTIVE_SMARTPHONE, CarPlayCockpitView.SMARTPHONE_NONE);
    private final FixedChoice foregroundView = new FixedChoice(CarPlayCockpitView.FOREGROUND_PHONE, CarPlayCockpitView.PHONE_IN_FOREGROUND);

    /** Set while checkGuard runs on this thread. */
    private final ThreadLocal inGuard = new ThreadLocal();

    public CarPlayCombiContextSMM(IFrameworkAccess framework, int terminalID, String terminalName) {
        super(framework, terminalID, terminalName);
    }

    public boolean checkGuard(int transitionID, int trgtStateIdx) {
        if (this.inGuard == null) {
            // still inside Audi's constructor: fields of this class are not set yet
            return super.checkGuard(transitionID, trgtStateIdx);
        }
        Object before = this.inGuard.get();
        this.inGuard.set(Boolean.TRUE);
        try {
            return super.checkGuard(transitionID, trgtStateIdx);
        } finally {
            this.inGuard.set(before);
        }
    }

    public HMIModel getModel(int modelID) throws NoSuchElementException {
        HMIModel real = super.getModel(modelID);
        try {
            if (this.inGuard.get() == null || !CarPlayCockpitView.concerns(modelID)) {
                return real;
            }
            int phoneAsi = valueOf(modelID == CarPlayCockpitView.ASI_DEVICE_TYPE ? real : super.getModel(CarPlayCockpitView.ASI_DEVICE_TYPE));
            int conAsi = valueOf(modelID == CarPlayCockpitView.CON_ASI_DEVICE_TYPE ? real : super.getModel(CarPlayCockpitView.CON_ASI_DEVICE_TYPE));
            if (CarPlayCockpitView.view(modelID, phoneAsi, conAsi) == CarPlayCockpitView.REAL) {
                return real;
            }
            switch (modelID) {
                case CarPlayCockpitView.ASI_DEVICE_TYPE:
                    return this.phoneAsiView;
                case CarPlayCockpitView.CON_ASI_DEVICE_TYPE:
                    return this.conAsiView;
                case CarPlayCockpitView.POWER_STATE:
                    return this.powerView;
                case CarPlayCockpitView.ACTIVE_SMARTPHONE:
                    CarPlayCockpitView.noteReal(modelID, valueOf(real));
                    return this.smartphoneView;
                case CarPlayCockpitView.FOREGROUND_PHONE:
                    CarPlayCockpitView.noteReal(modelID, valueOf(real));
                    return this.foregroundView;
                default:
                    return this.lockView;
            }
        } catch (Throwable t) {
            return real;
        }
    }

    /** The value of a choice model, or -1 if it is none (or missing). */
    private static int valueOf(HMIModel model) {
        return model instanceof ChoiceModel ? ((ChoiceModel) model).getValue() : -1;
    }

    /** A detached choice model with a fixed value; only its value is ever read by the guards. */
    static final class FixedChoice
    extends ChoiceModel {
        private final int fixed;

        FixedChoice(int id, int fixed) {
            super(id);
            this.fixed = fixed;
        }

        public int getValue() {
            return this.fixed;
        }
    }
}
