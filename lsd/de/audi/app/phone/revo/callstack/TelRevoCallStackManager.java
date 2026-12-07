/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711), decompiled with CFR 0.152: Audi's call stack
 * manager. It turns each phone instance's Bluetooth call lists (answered, dialed, missed) into
 * TelRevoCallStackGroups and hands them to its listeners, among them the cockpit's call list
 * (TelRevoCallStackModelHandler, model 301016). Shadowed through the mod's jar on the boot classpath.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4 (tel12):
 * - the groups go out through CarPlayCallList.shown(...): the iPhone's recents while CarPlay runs and
 *   carplay_phone.so delivered them, else Audi's own groups unchanged; the Bluetooth groups are kept
 *   as they are in instanceGroups, so they are back as soon as CarPlay ends;
 * - the constructor registers the manager with CarPlayCallList;
 * - new methods at the end for CarPlayCallList: tell every listener again, the cockpit time and the
 *   log channel (for Audi's TelRevoCallStackSorter).
 * Everything else is unchanged.
 */
package de.audi.app.phone.revo.callstack;

import de.audi.app.phone.common.dsi.GlobalTelephoneDsiStateStruct;
import de.audi.app.phone.common.dsi.IGlobalTelephoneDsiStateListener;
import de.audi.app.phone.common.dsi.mobileequipment.DsiMeStateStruct;
import de.audi.app.phone.revo.AbstractTelComponentRevo;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.callhandling.TelCallHandlingUtils;
import de.audi.app.phone.revo.terminal.AbstractTelRevoTerminalComponent;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallList;
import de.audi.atip.log.LogChannel;
import de.audi.phone.string.StringUtils;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.LinkedList;
import java.util.List;
import java.util.Map;
import java.util.Set;
import org.dsi.ifc.telephoneng.CallStackEntry;
import org.dsi.ifc.telephoneng.EmergencyNumbers;

public class TelRevoCallStackManager
extends AbstractTelComponentRevo
implements ITelRevoCallStackManager,
IGlobalTelephoneDsiStateListener {
    private final LogChannel log;
    private final Map instanceGroups = new HashMap();
    private final List listeners;

    public TelRevoCallStackManager(ITelRevoApplication application) {
        super(application);
        this.log = this.getLogChannel("App.Phone.Revo.CallStack");
        this.listeners = new LinkedList();
        // CarPlay calls in the cockpit: CarPlayCallList reaches the manager through this; whatever
        // happens there must not stop Audi's phone application.
        try {
            CarPlayCallList.register(this);
        } catch (Throwable t) {
        }
    }

    public void initInternal() {
    }

    public void deinitInternal() {
    }

    public void initExternal() {
        this.registerGlobalTelephoneStateListener(this);
    }

    public void deinitExternal() {
        this.removeGlobalTelephoneStateListener(this);
    }

    public void updateGlobalTelephoneDsiState(int dsi, int instance, GlobalTelephoneDsiStateStruct dsiState) {
        DsiMeStateStruct dsiMeState = dsiState.getDsiMeState(instance);
        if (dsiMeState != null) {
            this.updateCallStack(instance, dsiMeState);
        }
    }

    public void updateGlobalTelephoneDsiState(int dsi, int attribute, int instance, GlobalTelephoneDsiStateStruct dsiState) {
        if (attribute == 313 || attribute == 314 || attribute == 315) {
            this.updateGlobalTelephoneDsiState(dsi, instance, dsiState);
        }
    }

    public void updateGlobalTelephoneDsiState(GlobalTelephoneDsiStateStruct dsiState) {
        DsiMeStateStruct[] dsiMeStates = dsiState.getDsiMeStates();
        for (int i = 0; i < dsiMeStates.length; ++i) {
            DsiMeStateStruct dsiMeState = dsiMeStates[i];
            int instance = dsiMeState.getInstanceID();
            this.updateCallStack(instance, dsiMeState);
        }
    }

    public void addListener(ITelRevoCallStackListener listener) {
        this.listeners.add(listener);
        Iterator iter = this.instanceGroups.entrySet().iterator();
        while (iter.hasNext()) {
            Map.Entry entry = (Map.Entry)iter.next();
            int instance = ((Integer)entry.getKey()).intValue();
            TelRevoCallStackGroup[] groups = (TelRevoCallStackGroup[])entry.getValue();
            listener.updateCallStackGroups(instance, CarPlayCallList.shown(groups));
        }
    }

    public void removeListener(ITelRevoCallStackListener listener) {
        this.listeners.remove(listener);
    }

    public void updateCallStack(int instance, DsiMeStateStruct dsiMeState) {
        if (dsiMeState == null) {
            this.log.log(100000, "[TelRevoCallStackManager#updateCallStack] called with dsiMeState == null");
            return;
        }
        TelRevoCallStackWeaver weaver = new TelRevoCallStackWeaver(this.log);
        TelRevoCallStackSorter sorter = new TelRevoCallStackSorter(this.log);
        CallStackEntry[] lastAnswered = dsiMeState.getLastAnsweredNumbersRaw();
        CallStackEntry[] lastDialed = dsiMeState.getLastDialedNumbersRaw();
        CallStackEntry[] missed = dsiMeState.getMissedNumbersRaw();
        weaver.addInterwovenCallStacks(new CallStackEntry[][]{lastAnswered == null ? new CallStackEntry[]{} : lastAnswered, lastDialed == null ? new CallStackEntry[]{} : lastDialed, missed == null ? new CallStackEntry[]{} : missed});
        sorter.addCallStackEntries(weaver.getCallStackEntries());
        TelRevoCallStackGroup[] groups = sorter.getCallStackGroups();
        this.markCallStacksContainingEmergencyNumbers(groups, dsiMeState);
        this.log.log(1000000, "[TelRevoCallStackManager#updateCallStack] call stacks for DSI instance %1 updated (%2 entries)", (long)instance, (long)groups.length);
        this.setCallStackGroups(instance, groups);
    }

    private void markCallStacksContainingEmergencyNumbers(TelRevoCallStackGroup[] groups, DsiMeStateStruct dsiMeState) {
        EmergencyNumbers emergencyNumbers = dsiMeState.getTelEmerNums();
        TelRevoCallStackGroup[] arr$ = groups;
        int len$ = arr$.length;
        for (int i$ = 0; i$ < len$; ++i$) {
            String number;
            TelRevoCallStackGroup group = arr$[i$];
            CallStackEntry firstEntry = group.getFirstEntry();
            String string = number = firstEntry != null ? firstEntry.getClNumber() : null;
            if (StringUtils.isNullOrEmpty(number) || !TelCallHandlingUtils.isEmergencyNumber(number, emergencyNumbers)) continue;
            group.setEmergencyCall(true);
        }
    }

    public void setCallStackGroups(int instance, TelRevoCallStackGroup[] groups) {
        this.instanceGroups.put(new Integer(instance), groups);
        Iterator iter = this.listeners.iterator();
        while (iter.hasNext()) {
            ITelRevoCallStackListener listener = (ITelRevoCallStackListener)iter.next();
            listener.updateCallStackGroups(instance, CarPlayCallList.shown(groups));
        }
    }

    public TelRevoCallStackGroup[] getCallStackGroups(int instance) {
        TelRevoCallStackGroup[] groups = (TelRevoCallStackGroup[])this.instanceGroups.get(new Integer(instance));
        if (groups != null) {
            return CarPlayCallList.shown(groups);
        }
        return CarPlayCallList.shown(new TelRevoCallStackGroup[0]);
    }

    public TelRevoCallStackGroup findCallStackGroup(int instance, String number) {
        TelRevoCallStackGroup[] groups = CarPlayCallList.shown((TelRevoCallStackGroup[])this.instanceGroups.get(new Integer(instance)));
        for (int i = 0; i < groups.length; ++i) {
            TelRevoCallStackGroup group = groups[i];
            if (!number.equals(group.getFirstEntry().getClNumber())) continue;
            return group;
        }
        return null;
    }

    // ---- CarPlay calls in the cockpit (CrEaK): used by CarPlayCallList, in Audi's phone thread ----

    /**
     * Tells every listener again what to show, for every phone instance the manager knows and for
     * instances 0 and 1 (the two phones Audi handles), so a phone instance in focus shows the CarPlay
     * list (or Audi's own again) whichever it is. Under CarPlay no Bluetooth phone is in focus and the
     * focus is -1 (A6, tel14): the call list, its call history and CallHistoryProvider also get the
     * list for -1 (the shadowed call list and history keep -1 for that; Audi itself never sends -1).
     * The search is left out of -1. Returns a line for the log: instances and each listener's focus.
     */
    public String carPlayRepublish() {
        StringBuffer b = new StringBuffer("instances");
        Set done = new HashSet();
        Iterator iter = this.instanceGroups.entrySet().iterator();
        while (iter.hasNext()) {
            Map.Entry entry = (Map.Entry)iter.next();
            int instance = ((Integer)entry.getKey()).intValue();
            this.carPlayTell(instance, (TelRevoCallStackGroup[])entry.getValue(), false);
            done.add(entry.getKey());
            b.append(' ').append(instance);
        }
        for (int instance = 0; instance < 2; ++instance) {
            if (done.contains(new Integer(instance))) continue;
            this.carPlayTell(instance, new TelRevoCallStackGroup[0], false);
            b.append(' ').append(instance).append("(no list)");
        }
        this.carPlayTell(CarPlayCallList.NO_PHONE_IN_FOCUS, new TelRevoCallStackGroup[0], true);
        b.append(' ').append(CarPlayCallList.NO_PHONE_IN_FOCUS).append("(no phone in focus)");
        b.append(", listeners ").append(this.listeners.size());
        Iterator l = this.listeners.iterator();
        while (l.hasNext()) {
            Object listener = l.next();
            String name = listener.getClass().getName();
            b.append(", ").append(name.substring(name.lastIndexOf('.') + 1));
            if (listener instanceof AbstractTelRevoTerminalComponent) {
                AbstractTelRevoTerminalComponent c = (AbstractTelRevoTerminalComponent)listener;
                b.append(" terminal ").append(c.getTerminalID()).append(" focus ").append(c.getDsiInstanceInFocus());
            }
        }
        return b.toString();
    }

    private void carPlayTell(int instance, TelRevoCallStackGroup[] audi, boolean noPhoneInFocus) {
        Iterator iter = this.listeners.iterator();
        while (iter.hasNext()) {
            ITelRevoCallStackListener listener = (ITelRevoCallStackListener)iter.next();
            if (noPhoneInFocus && !(listener instanceof TelRevoCallStackModelHandler
                    || listener instanceof TelRevoCallHistoryModelHandler || listener instanceof CallHistoryProvider)) continue;
            listener.updateCallStackGroups(instance, CarPlayCallList.shown(audi));
        }
    }

    /** The cockpit time, as Audi's call list compares entries with it. */
    public long carPlayKombiTime() {
        return this.getApplication().getFramework().getKombiTime();
    }

    /** Audi's log channel of the call stack, for TelRevoCallStackSorter. */
    public LogChannel carPlayLog() {
        return this.log;
    }
}
