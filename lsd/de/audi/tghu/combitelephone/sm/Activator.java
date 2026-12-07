/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152: the bundle activator of
 * the MMI application that draws the cockpit's phone tab. Shadowed through the mod's jar on the boot
 * classpath.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later): it builds
 * CarPlayCombiContextSMM, a subclass of Audi's CombiContextSMM that differs only in getModel, instead
 * of CombiContextSMM itself. Same terminal (1, "Cluster"), same action proxies.
 */
package de.audi.tghu.combitelephone.sm;

import de.audi.atip.activator.AbstractSMMActivator;
import de.audi.atip.statemachine.AbstractSMM;

public class Activator
extends AbstractSMMActivator {
    public void init() {
        this.smmList = new AbstractSMM[10];
        this.smmList[1] = new CarPlayCombiContextSMM(this.framework, 1, "Cluster");
        this.reqActionProxies = CombiContextSMMActions.REQUIRED_ACTION_PROXY_MODULE_IDS;
    }
}
