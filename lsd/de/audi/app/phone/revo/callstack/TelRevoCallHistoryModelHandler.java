/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152 and
 * written back without generics for this fork's Java 1.4 compiler: Audi's call history (the calls
 * behind one call list entry, model 301255). Shadowed through the mod's jar on the boot classpath,
 * together with its two inner listeners (their synthetic accessors are named by the compiler).
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4 (tel15): setCallStackGroups
 * keeps the groups for instance -1 as well. Under CarPlay no Bluetooth phone is in focus and the
 * phone components have focus -1 (Audi's TelephoneDeviceFocusManager, A6 tel14); the shadowed
 * TelRevoCallStackManager hands the iPhone's recents to instance -1, which only it sends. The rest
 * is unchanged.
 */
package de.audi.app.phone.revo.callstack;

import de.audi.app.phone.common.ITelComponent;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.callstack.CallHistoryRow;
import de.audi.app.phone.revo.callstack.CombinedCallStackRow;
import de.audi.app.phone.revo.callstack.ITelRevoCallStackListener;
import de.audi.app.phone.revo.callstack.TelRevoCallStackGroup;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalBaseListListener;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalOptionListener;
import de.audi.app.phone.revo.terminal.AbstractTelRevoTerminalComponent;
import de.audi.atip.hmi.model.ModelGroup;
import de.audi.atip.hmi.model.list.BaseListModelApp;
import de.audi.atip.hmi.model.list.EvoListRow;
import de.audi.atip.hmi.modelaccess.OptionModelApp;
import de.audi.atip.utils.generics.GIterator;
import de.audi.atip.utils.generics.GList;
import de.audi.atip.utils.generics.GMap;
import de.audi.atip.utils.generics.Generics;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallList;
import de.audi.phone.time.TimestampCategoryEvaluator;
import org.dsi.ifc.telephoneng.CallStackEntry;

public class TelRevoCallHistoryModelHandler
extends AbstractTelRevoTerminalComponent
implements ITelRevoCallStackListener {
    private final BaseListModelApp callHistoryList;
    private final OptionModelApp callHistoryOption;
    private final BaseListModelApp callStackList;
    private final AbstractTelRevoTerminalComponent[] subTerminalComponents;
    private final GMap instanceStackGroups = Generics.newHashMap();
    private String selectedNumber;
    private final TimestampCategoryEvaluator timestampCategoryEvaluator;

    public TelRevoCallHistoryModelHandler(ITelRevoApplication application, int terminalID) {
        super(application, terminalID);
        this.callHistoryList = this.getBaseListModel(301255, terminalID);
        this.callStackList = this.getBaseListModel(301016, terminalID);
        this.callHistoryOption = this.getOptionModelApp(301260);
        this.subTerminalComponents = new AbstractTelRevoTerminalComponent[]{new CallStackHistoryOptionListener(application, terminalID), new CallHistoryListListener(application, terminalID)};
        this.timestampCategoryEvaluator = new TimestampCategoryEvaluator();
    }

    public ITelComponent[] getSubComponents() {
        return this.subTerminalComponents;
    }

    public void initInternal() {
        this.getRevoApplication().getCallStackManager().addListener(this);
    }

    public void deinitInternal() {
        this.getRevoApplication().getCallStackManager().removeListener(this);
    }

    public void initExternal() {
    }

    public void deinitExternal() {
    }

    public void setSelectedNumber(String selectedNumber) {
        this.selectedNumber = selectedNumber;
        this.updateModels();
    }

    public String getSelectedNumber() {
        return this.selectedNumber;
    }

    public void setDsiInstanceInFocus(int dsiInstanceInFocus) {
        super.setDsiInstanceInFocus(dsiInstanceInFocus);
        this.updateModels();
    }

    public void updateCallStackGroups(int instance, TelRevoCallStackGroup[] groups) {
        this.setCallStackGroups(instance, groups);
    }

    public void setCallStackGroups(int instance, TelRevoCallStackGroup[] groups) {
        // CarPlay: also -1, the instance with no phone in focus (only the CarPlay list goes there)
        if (instance >= 0 || instance == CarPlayCallList.NO_PHONE_IN_FOCUS) {
            this.instanceStackGroups.put(new Integer(instance), Generics.newArrayList(groups));
        }
        if (instance == this.getDsiInstanceInFocus()) {
            this.updateModels();
        }
    }

    public GList getCallStackGroups(int instance) {
        GList groups = (GList)this.instanceStackGroups.get(new Integer(instance));
        if (groups == null) {
            return Generics.newArrayList();
        }
        return groups;
    }

    public GList getCallStackGroupsInFocus() {
        return this.getCallStackGroups(this.getDsiInstanceInFocus());
    }

    private void updateModels() {
        GList groups = this.getCallStackGroupsInFocus();
        long currentTime = this.getApplication().getFramework().getKombiTime();
        ModelGroup modelGroup = new ModelGroup();
        try {
            modelGroup.add(this.callHistoryList);
            this.callHistoryList.removeAll();
            GIterator iter = groups.iterator();
            while (iter.hasNext()) {
                TelRevoCallStackGroup group = (TelRevoCallStackGroup)iter.next();
                if (!this.isSelectedGroup(group)) continue;
                CallStackEntry[] entries = group.getEntries();
                for (int i = 0; i < entries.length; ++i) {
                    this.callHistoryList.append(new CallHistoryRow(this.getCallModelHelper(), entries[i], group.isEmergencyCall(), currentTime, this.timestampCategoryEvaluator));
                }
            }
        }
        finally {
            modelGroup.flush();
            modelGroup.removeAll();
        }
    }

    private boolean isSelectedGroup(TelRevoCallStackGroup group) {
        String selectedNumber = this.getSelectedNumber();
        return selectedNumber != null && group.getNumberOfEntries() > 0 && selectedNumber.equals(group.getFirstEntry().getClNumber());
    }

    public void onCallHistoryListItemSelected(CallStackEntry callStackEntry, int terminal) {
        this.getCallHandling().dialNumber(this.getDsiInstanceInFocus(), callStackEntry.getClNumber(), terminal, null);
    }

    private class CallHistoryListListener
    extends AbstractTelRevoTerminalBaseListListener {
        public CallHistoryListListener(ITelRevoApplication application, int terminalID) {
            super(application, TelRevoCallHistoryModelHandler.this.callHistoryList.getID(), terminalID);
        }

        public void itemSelected(EvoListRow row, int model, int index, int col, int terminal) {
            this.log.log(10000000, "[CallHistoryListListener#itemSelected] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
            if (row instanceof CallHistoryRow) {
                CallHistoryRow callHistoryRow = (CallHistoryRow)row;
                CallStackEntry callStackEntry = callHistoryRow.getCallStackEntry();
                TelRevoCallHistoryModelHandler.this.onCallHistoryListItemSelected(callStackEntry, terminal);
            }
        }

        public void itemFocused(EvoListRow row, int model, int index, int col, int terminal) {
            this.log.log(10000000, "[CallHistoryListListener#itemFocused] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
        }

        public void itemPressed(EvoListRow row, int id, int index, int col, int terminal) {
            this.log.log(10000000, "[CallHistoryListListener#itemPressed] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
        }
    }

    private class CallStackHistoryOptionListener
    extends AbstractTelRevoTerminalOptionListener {
        public CallStackHistoryOptionListener(ITelRevoApplication application, int terminalID) {
            super(application, TelRevoCallHistoryModelHandler.this.callHistoryOption.getID(), TelRevoCallHistoryModelHandler.this.callStackList.getID(), terminalID);
        }

        public void keyTyped(int modelID, int targetModelID, int targetRow, int targetWidgetID, int terminalID) {
            this.log.log(10000000, "[CallStackHistoryOptionListener#keyTyped] targetModelID=%1, targetRow=%2, terminal=%3", (long)targetModelID, (long)targetRow, (long)terminalID);
            EvoListRow row = TelRevoCallHistoryModelHandler.this.callStackList.getRow(targetRow);
            if (row instanceof CombinedCallStackRow) {
                CombinedCallStackRow callStackRow = (CombinedCallStackRow)row;
                CallStackEntry callStackEntry = callStackRow.getCallStackEntry();
                String selectedNumber = callStackEntry.getClNumber();
                this.log.log(1000000, "[CallStackHistoryOptionListener#keyTyped] setting selected number for history to %1", (Object)selectedNumber);
                TelRevoCallHistoryModelHandler.this.setSelectedNumber(selectedNumber);
                this.fireEvent(terminalID);
            }
        }
    }
}
