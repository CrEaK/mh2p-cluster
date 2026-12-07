/*
 * Stock MH2p class (lsd.jxe, MH2p_ER_AUG35_P2711; identical in P2873), decompiled with CFR 0.152 and
 * written back without generics for this fork's Java 1.4 compiler: Audi's call list (model 301016,
 * the list the cockpit's phone tab shows). Shadowed through the mod's jar on the boot classpath,
 * together with all its inner and anonymous classes (their synthetic accessors are named by the
 * compiler). The bridge methods javac generated (accept(Object)) are written out.
 *
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4 (tel15):
 * updateCallStackGroups keeps the groups for instance -1 as well. Under CarPlay no Bluetooth phone
 * is in focus and this component's focus is -1 (Audi's TelephoneDeviceFocusManager, A6 tel14), so the
 * list showed nothing; the shadowed TelRevoCallStackManager hands the iPhone's recents to instance
 * -1, which only it sends.
 * tel17: processMflTelephoneKeyTyped also dials the entry in focus when no Bluetooth phone is in
 * focus but the list shown is CarPlay's (CarPlayCallList.telKeyDials); Audi did nothing there
 * ("no valid focus device"). With a Bluetooth phone in focus the condition is Audi's.
 * The rest is unchanged.
 */
package de.audi.app.phone.revo.callstack;

import de.audi.app.phone.common.ITelComponent;
import de.audi.app.phone.common.dsi.mobileequipment.DefaultTelCallHandlingResponseListener;
import de.audi.app.phone.common.dsi.mobileequipment.DsiMeStateStruct;
import de.audi.app.phone.common.dsi.mobileequipment.ITelCallState;
import de.audi.app.phone.common.keyevent.ITelHardKeyListener;
import de.audi.app.phone.common.osgi.ITelServiceReference;
import de.audi.app.phone.common.osgi.ITelServiceTrackerListener;
import de.audi.app.phone.common.util.ConfidentialModeUtils;
import de.audi.app.phone.common.util.TelUtils;
import de.audi.app.phone.presentation.api.callhandling.NumberKeypad;
import de.audi.app.phone.presentation.api.callhandling.NumberKeypadResult;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.actionproxy.DefaultActionProxyReceiver;
import de.audi.app.phone.revo.actionproxy.IActionProxyReceiver;
import de.audi.app.phone.revo.callstack.CombinedCallStackRow;
import de.audi.app.phone.revo.callstack.IClusterCallStackPopupService;
import de.audi.app.phone.revo.callstack.ITelRevoCallStackListener;
import de.audi.app.phone.revo.callstack.TelRevoCallStackAdbAccess;
import de.audi.app.phone.revo.callstack.TelRevoCallStackGroup;
import de.audi.app.phone.revo.list.EditModeList;
import de.audi.app.phone.revo.list.ItemCheckState;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalBaseListListener;
import de.audi.app.phone.revo.terminal.AbstractTelRevoTerminalComponent;
import de.audi.atip.hmi.model.HMIResourceLocator;
import de.audi.atip.hmi.model.list.BaseListModelApp;
import de.audi.atip.hmi.model.list.EvoListRow;
import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.atip.hmi.modelaccess.ResourceLocatorModelApp;
import de.audi.atip.log.LogChannel;
import de.audi.atip.utils.generics.Consumer;
import de.audi.atip.utils.generics.GList;
import de.audi.atip.utils.generics.GListWrapper;
import de.audi.atip.utils.reactive.observables.Observable;
import de.audi.atip.utils.reactive.properties.Property;
import de.audi.phone.enumeration.CustomValueEnum;
import de.audi.phone.time.TimestampCategoryEvaluator;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayCallList;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Map;
import org.dsi.ifc.global.ResourceLocator;
import org.dsi.ifc.telephoneng.CallStackEntry;
import org.dsi.ifc.telephoneng.SuppServiceResponseStruct;

public class TelRevoCallStackModelHandler
extends AbstractTelRevoTerminalComponent
implements ITelRevoCallStackListener,
EditModeList {
    private static final int COL_ADB_INFO = 2;
    private static final int COL_APPLY_TO_NUMBER_KEYPAD = 100;
    private static final int COL_CHECK_BOX = 101;
    private static final long UPDATE_DELAY_MS = 100L;
    // declared ahead of log: Audi's class initialises them first
    private boolean isHFP = false;
    private long uniqueID = 0L;
    private final LogChannel log = this.getLogChannel("App.Phone.Revo.CallStack");
    private final BaseListModelApp combinedCallStackList;
    private TelRevoCallStackGroup[] combinedCallStackListData;
    private final ResourceLocatorModelApp clusterContactPictureLocator;
    private final ChoiceModelApp callstackEntryActionChoice;
    private final ChoiceModelApp deleteOptionsVisibility;
    private final Property editModeActivation;
    private final Property itemCheckState;
    private final GList checkedItems;
    private final AbstractTelRevoTerminalComponent[] subTerminalComponents;
    private final Map instanceStackGroups;
    private final TelRevoCallStackAdbAccess adbAccess;
    private final NumberKeypad numberKeypad;
    private CallStackListListener callStackListListener;
    private IClusterCallStackPopupService callStackPopupService;
    private CallStackEntry currentlyFocusedCallStackEntry;
    private final MflKeyPressedHandler mflKeyPressedHandler;
    private boolean clusterCallStackEntered;
    private final IActionProxyReceiver callStackClusterEnteredReceiver;
    private final TimestampCategoryEvaluator timestampCategoryEvaluator;
    private final boolean isHigh;
    static Class class$de$audi$app$phone$revo$callstack$IClusterCallStackPopupService;

    public TelRevoCallStackModelHandler(ITelRevoApplication application, int terminalID, NumberKeypad numberKeypad) {
        super(application, terminalID);
        this.adbAccess = new TelRevoCallStackAdbAccess(application, terminalID);
        this.numberKeypad = numberKeypad;
        this.callStackClusterEnteredReceiver = new ClusterCallStackActionProxyReceiver();
        this.timestampCategoryEvaluator = new TimestampCategoryEvaluator();
        this.editModeActivation = application.getPropertyFactory().createProperty("TelRevoCallStackModelHandler#editModeActivation", new Boolean(false));
        this.itemCheckState = application.getPropertyFactory().createProperty("TelRevoCallStackModelHandler#itemCheckState", ItemCheckState.NONE_CHECKED);
        this.checkedItems = new GListWrapper(new ArrayList());
        this.instanceStackGroups = new HashMap();
        this.mflKeyPressedHandler = new MflKeyPressedHandler();
        this.combinedCallStackList = this.getBaseListModel(301016, terminalID);
        this.combinedCallStackListData = new TelRevoCallStackGroup[0];
        this.clusterContactPictureLocator = this.getResourceLocatorModelApp(301226, 1);
        this.callstackEntryActionChoice = this.getChoiceModel(301339, terminalID);
        this.deleteOptionsVisibility = this.getChoiceModel(301376, terminalID);
        this.setCallStackListListener(new CallStackListListener(application, terminalID));
        this.subTerminalComponents = new AbstractTelRevoTerminalComponent[]{this.adbAccess, this.getCallStackListListener()};
        this.isHigh = application.getFramework().getHmiInfo().isHigh();
    }

    public ITelComponent[] getSubComponents() {
        return new ITelComponent[]{this.getCallStackListListener(), this.adbAccess};
    }

    protected AbstractTelRevoTerminalComponent[] getSubTerminalComponents() {
        return this.subTerminalComponents;
    }

    public void initInternal() {
        this.getRevoApplication().getCallStackManager().addListener(this);
    }

    public void deinitInternal() {
        this.getRevoApplication().getCallStackManager().removeListener(this);
    }

    public void initExternal() {
        this.getCallModelHelper().invalidateModelValues().subscribe(new Consumer(){

            public void accept(Void dontcare) {
                TelRevoCallStackModelHandler.this.updateCallStackListData();
            }

            public void accept(Object x0) {
                this.accept((Void)x0);
            }
        });
        this.trackCallStackPopupService();
        this.registerMflTelephoneKeyListener();
        this.registerActionProxyListener();
    }

    public void deinitExternal() {
        this.unregisterMflTelephoneKeyListener();
    }

    private void registerMflTelephoneKeyListener() {
        this.getRevoApplication().getHardKeyManager().registerHardKeyListener(14, this.getMflKeyPressedHandler());
    }

    private void unregisterMflTelephoneKeyListener() {
        this.getRevoApplication().getHardKeyManager().unregisterHardKeyListener(14, this.getMflKeyPressedHandler());
    }

    private void registerActionProxyListener() {
        this.getRevoApplication().getActionProxyService().addReceiver(this.getCallStackClusterEnteredReceiver());
    }

    private void trackCallStackPopupService() {
        this.trackService((class$de$audi$app$phone$revo$callstack$IClusterCallStackPopupService == null ? (class$de$audi$app$phone$revo$callstack$IClusterCallStackPopupService = TelRevoCallStackModelHandler.class$("de.audi.app.phone.revo.callstack.IClusterCallStackPopupService")) : class$de$audi$app$phone$revo$callstack$IClusterCallStackPopupService).getName(), new ITelServiceTrackerListener(){

            public void serviceRemoved(ITelServiceReference reference, Object service) {
                TelRevoCallStackModelHandler.this.enqueueInternalJob(new Runnable(){

                    public void run() {
                        TelRevoCallStackModelHandler.this.setCallStackPopupManagement(null);
                    }
                });
            }

            public boolean serviceAdded(ITelServiceReference reference, final Object service) {
                TelRevoCallStackModelHandler.this.enqueueInternalJob(new Runnable(){

                    public void run() {
                        TelRevoCallStackModelHandler.this.setCallStackPopupManagement((IClusterCallStackPopupService)service);
                    }
                });
                return true;
            }
        });
    }

    void setCurrentlyFocusedCallStackEntry(CallStackEntry currentlyFocusedCallStackEntry) {
        this.currentlyFocusedCallStackEntry = currentlyFocusedCallStackEntry;
    }

    protected void setCallStackPopupManagement(IClusterCallStackPopupService service) {
        this.log.log(10000000, "[TelRevoCallStackModelHandler#setCallStackPopupManagement] service=%1", (Object)service);
        this.callStackPopupService = service;
    }

    public void setDsiInstanceInFocus(int dsiInstanceInFocus) {
        boolean isFocusChange = dsiInstanceInFocus != this.getDsiInstanceInFocus();
        super.setDsiInstanceInFocus(dsiInstanceInFocus);
        if (isFocusChange) {
            this.log.log(100000000, "[TelRevoCallStackModelHandler#setDsiInstanceInFocus] dsiInstanceInFocus=%1", (long)dsiInstanceInFocus);
            this.setEditModeActivation(false);
            this.determinePhoneMode();
            this.updateCallStackListData();
            this.setCurrentlyFocusedCallStackEntry(null);
        }
    }

    private void determinePhoneMode() {
        this.isHFP = this.getDsiMeStateInFocus().getUsageType() == 1;
        this.deleteOptionsVisibility.setValue(this.isHFP ? 0 : 1);
    }

    public void updateCallStackGroups(int instance, TelRevoCallStackGroup[] groups) {
        // CarPlay: also -1, the instance with no phone in focus (only the CarPlay list goes there)
        if (instance >= 0 || instance == CarPlayCallList.NO_PHONE_IN_FOCUS) {
            this.instanceStackGroups.put(new Integer(instance), groups);
        }
        if (instance == this.getDsiInstanceInFocus()) {
            this.updateCallStackListData();
        }
    }

    private void updateCallStackListData() {
        Runnable updater = new Runnable(){

            public void run() {
                TelRevoCallStackModelHandler.this.checkedItems.clear();
                TelRevoCallStackGroup[] callStackListDataFocusDevice = (TelRevoCallStackGroup[])TelRevoCallStackModelHandler.this.instanceStackGroups.get(new Integer(TelRevoCallStackModelHandler.this.getDsiInstanceInFocus()));
                TelRevoCallStackModelHandler.this.combinedCallStackListData = callStackListDataFocusDevice != null ? callStackListDataFocusDevice : new TelRevoCallStackGroup[]{};
                TelRevoCallStackModelHandler.this.refresh();
                if (TelRevoCallStackModelHandler.this.combinedCallStackListData.length == 0) {
                    TelRevoCallStackModelHandler.this.setEditModeActivation(false);
                }
            }
        };
        this.enqueueInternalJob(updater, 100L);
    }

    private void refresh() {
        this.log.log(100000000, "[TelRevoCallStackModelHandler#refresh]");
        this.refreshListModel();
        this.recomputeItemCheckedState();
    }

    private void refreshListModel() {
        this.log.log(100000000, "[TelRevoCallStackModelHandler#refreshListModel]");
        boolean isEditModeEnabled = ((Boolean)this.editModeActivation.get()).booleanValue();
        long currentTime = this.getApplication().getFramework().getKombiTime();
        BaseListModelApp copy = this.combinedCallStackList.getEmptyCopy();
        for (int i = 0; i < this.combinedCallStackListData.length; ++i) {
            TelRevoCallStackGroup telRevoCallStackGroup = this.combinedCallStackListData[i];
            boolean checkListRow = this.checkedItems.contains(telRevoCallStackGroup);
            copy.append(new CombinedCallStackRow(this.uniqueID++, this.getCallModelHelper(), telRevoCallStackGroup, isEditModeEnabled, checkListRow, !this.isHFP, currentTime, this.timestampCategoryEvaluator, this.isHigh));
        }
        this.combinedCallStackList.update(copy);
    }

    private void recomputeItemCheckedState() {
        this.log.log(100000000, "[TelRevoCallStackModelHandler#recomputeItemCheckedState]");
        ItemCheckState itemCheckStateValue = this.checkedItems.isEmpty() ? ItemCheckState.NONE_CHECKED : (this.checkedItems.size() >= this.combinedCallStackListData.length ? ItemCheckState.ALL_CHECKED : ItemCheckState.SOME_CHECKED);
        this.setItemCheckedState(itemCheckStateValue);
    }

    private void setItemCheckedState(ItemCheckState itemCheckState) {
        if (this.itemCheckState.get() != itemCheckState) {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#setItemCheckedState] itemCheckState = %1", (Object)itemCheckState);
            this.itemCheckState.set("", itemCheckState);
        }
    }

    void dialCallStackEntry(CallStackEntry callStackEntry, int terminal) {
        DsiMeStateStruct dsiMeState = this.getDsiMeStateInFocus();
        this.setActionChoiceValue(CallstackEntryActionChoiceValue.CALL);
        this.getCallHandling().dialNumberFromCallStackEntry(dsiMeState.getInstanceID(), callStackEntry, terminal, new DefaultTelCallHandlingResponseListener(){

            public void responseDialNumber(int result, SuppServiceResponseStruct telSuppServResult) {
                if (result == 0 && TelRevoCallStackModelHandler.this.isCallStackPopupActive()) {
                    TelRevoCallStackModelHandler.this.removeCallStackPopup();
                }
            }
        });
    }

    public void callStackAdbInfoSelected(CallStackEntry callStackEntry, int terminal) {
        this.log.log(100000000, "[TelRevoCallStackModelHandler#callStackAdbInfoSelected]");
        this.setActionChoiceValue(CallstackEntryActionChoiceValue.SHOW_DETAILS);
        this.adbAccess.showAdbDetailsForCallStackEntry(callStackEntry);
    }

    private void applyToNumberKeypad(CallStackEntry callStackEntry, int terminal) {
        this.log.log(100000000, "[TelRevoCallStackModelHandler#applyToNumberKeypad] callStackEntry = %1", (Object)callStackEntry);
        this.setActionChoiceValue(CallstackEntryActionChoiceValue.APPLY_TO_NUMBER_KEYPAD);
        this.numberKeypad.setPhoneNumber(callStackEntry.getClNumber()).subscribe(new Consumer(){

            public void accept(NumberKeypadResult numberKeypadResult) {
                TelRevoCallStackModelHandler.this.responseSetPhoneNumber(numberKeypadResult);
            }

            public void accept(Object x0) {
                this.accept((NumberKeypadResult)x0);
            }
        });
        this.combinedCallStackList.fireEvent(terminal);
        this.setEditModeActivation(false);
    }

    private void responseSetPhoneNumber(NumberKeypadResult numberKeypadResult) {
        this.log.log(1000000, "[TelRevoCallStackModelHandler#responseSetPhoneNumber] numberKeypadResult = %1", (Object)numberKeypadResult);
    }

    private void toggleCheckBox(CombinedCallStackRow combinedCallStackRow) {
        TelRevoCallStackGroup group = combinedCallStackRow.getCallStackGroup();
        if (this.checkedItems.contains(group)) {
            this.checkedItems.remove(group);
        } else {
            this.checkedItems.add(group);
        }
        this.refresh();
    }

    private void setActionChoiceValue(CallstackEntryActionChoiceValue callstackEntryActionChoiceValue) {
        this.log.log(1000000, "[TelRevoCallStackModelHandler#setActionChoiceValue] callstackEntryActionChoiceValue = %1", (Object)callstackEntryActionChoiceValue);
        this.callstackEntryActionChoice.setValue(callstackEntryActionChoiceValue.value());
    }

    public void callStackFocused(CallStackEntry callStackEntry, int terminal) {
        if (terminal == 1) {
            ResourceLocator picture = callStackEntry.getAdbPictureID();
            if (picture != null && (picture.isIntResource() || TelUtils.isStringNotEmpty(picture.getUrl()))) {
                this.clusterContactPictureLocator.setResourceLocator(picture.getId(), picture.getUrl());
            } else {
                this.clusterContactPictureLocator.setResourceLocator(new HMIResourceLocator(0));
            }
        }
    }

    ITelHardKeyListener getMflKeyPressedHandler() {
        return this.mflKeyPressedHandler;
    }

    public Observable editModeActivation() {
        return this.editModeActivation.distinctUntilChanged();
    }

    public void setEditModeActivation(boolean enableEditMode) {
        if (((Boolean)this.editModeActivation.get()).booleanValue() != enableEditMode) {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#setEditModeActivation] enableEditMode = %1", enableEditMode);
            this.editModeActivation.set("", new Boolean(enableEditMode));
            if (!enableEditMode) {
                this.checkedItems.clear();
            }
            this.refresh();
        }
    }

    public Observable itemCheckState() {
        return this.itemCheckState.distinctUntilChanged();
    }

    public GList getCheckedItems() {
        GList checkedItemsCopy = new GListWrapper(new ArrayList(this.checkedItems.size()));
        checkedItemsCopy.addAll(this.checkedItems);
        return checkedItemsCopy;
    }

    public void checkAllItems() {
        this.checkedItems.clear();
        TelRevoCallStackGroup[] arr$ = this.combinedCallStackListData;
        int len$ = arr$.length;
        for (int i$ = 0; i$ < len$; ++i$) {
            TelRevoCallStackGroup entry = arr$[i$];
            this.checkedItems.add(entry);
        }
        this.refresh();
    }

    public void uncheckAllItems() {
        this.checkedItems.clear();
        this.refresh();
    }

    private void processMflTelephoneKeyTyped(int keyCode) {
        boolean callStackShownInCluster = this.callStackScreenShownInCluster();
        if (!this.isCallStateIdle()) {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] a call currently exists --> NOP!");
        } else if (this.isConfidentialModeActive()) {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] confidential mode is active --> NOP!");
        } else if (callStackShownInCluster) {
            DsiMeStateStruct dsiState = this.getDsiMeStateInFocus();
            // CarPlay (tel17): no Bluetooth phone in focus, but the list shown is CarPlay's
            if (dsiState.isValid() || CarPlayCallList.telKeyDials(this.getCurrentlyFocusedCallStackEntry())) {
                CallStackEntry currentlyFocusedCallStackEntry = this.getCurrentlyFocusedCallStackEntry();
                if (currentlyFocusedCallStackEntry != null) {
                    this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] callStackShownInCluster=%2", (Object)new Integer(keyCode), (Object)new Boolean(callStackShownInCluster));
                    this.dialCallStackEntry(this.getCurrentlyFocusedCallStackEntry(), 1);
                } else {
                    this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] callStackShownInCluster=%1, but currentlyFocusedCallStackEntry is NULL --> NOP", callStackShownInCluster);
                }
            } else {
                this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] callStackShownInCluster=%1, but no valid focus device --> NOP", callStackShownInCluster);
            }
        } else {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#processMflTelephoneKeyTyped] callStackShownInCluster = %1 --> NOP!", callStackShownInCluster);
        }
    }

    private boolean isConfidentialModeActive() {
        DsiMeStateStruct dsiStateInFocus = this.getDsiMeStateInFocus();
        return dsiStateInFocus != null && ConfidentialModeUtils.isConfidentialModeEnabled(dsiStateInFocus.getConfidentialMode());
    }

    private boolean callStackScreenShownInCluster() {
        return this.clusterCallStackEntered || this.isCallStackPopupActive();
    }

    private boolean isCallStackPopupActive() {
        IClusterCallStackPopupService popupService = this.getCallStackPopupManagement();
        return popupService != null && popupService.isPopupActive();
    }

    private void removeCallStackPopup() {
        IClusterCallStackPopupService popupService = this.getCallStackPopupManagement();
        if (popupService != null) {
            this.log.log(1000000, "[TelRevoCallStackModelHandler#removeCallStackPopup]");
            popupService.removePopup();
        } else {
            this.log.log(100000, "[TelRevoCallStackModelHandler#removeCallStackPopup] ICallStackPopupService is null --> NOP!");
        }
    }

    IClusterCallStackPopupService getCallStackPopupManagement() {
        return this.callStackPopupService;
    }

    IActionProxyReceiver getCallStackClusterEnteredReceiver() {
        return this.callStackClusterEnteredReceiver;
    }

    CallStackListListener getCallStackListListener() {
        return this.callStackListListener;
    }

    void setCallStackListListener(CallStackListListener callStackListListener) {
        this.callStackListListener = callStackListListener;
    }

    CallStackEntry getCurrentlyFocusedCallStackEntry() {
        return this.currentlyFocusedCallStackEntry;
    }

    private boolean isCallStateIdle() {
        DsiMeStateStruct[] dsiStates = this.getGlobaleTelephoneDsiState().getDsiMeStates();
        for (int i = 0; i < dsiStates.length; ++i) {
            ITelCallState callState;
            if (dsiStates[i] == null || (callState = dsiStates[i].getCallState()).isIdle()) continue;
            return false;
        }
        return true;
    }

    static Class class$(String x0) {
        try {
            return Class.forName(x0);
        }
        catch (ClassNotFoundException x1) {
            throw (NoClassDefFoundError) new NoClassDefFoundError().initCause(x1);
        }
    }


    class MflKeyPressedHandler
    implements ITelHardKeyListener {
        MflKeyPressedHandler() {
        }

        public void keyTyped(final int keyCode) {
            TelRevoCallStackModelHandler.this.enqueueInternalJob(new Runnable(){

                public void run() {
                    TelRevoCallStackModelHandler.this.processMflTelephoneKeyTyped(keyCode);
                }
            });
        }
    }

    class CallStackListListener
    extends AbstractTelRevoTerminalBaseListListener {
        public CallStackListListener(ITelRevoApplication application, int terminalID) {
            super(application, 301016, terminalID);
        }

        public void initExternal() {
            super.initExternal();
        }

        public void deinitExternal() {
            super.deinitExternal();
        }

        public void itemSelected(EvoListRow row, int model, int index, int col, int terminal) {
            this.log.log(1000000, "[CallStackListListener#itemSelected] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
            if (row instanceof CombinedCallStackRow) {
                CombinedCallStackRow combinedCallStackRow = (CombinedCallStackRow)row;
                CallStackEntry callStackEntry = combinedCallStackRow.getCallStackEntry();
                if (col == 101) {
                    TelRevoCallStackModelHandler.this.toggleCheckBox(combinedCallStackRow);
                } else if (col == 2) {
                    TelRevoCallStackModelHandler.this.callStackAdbInfoSelected(callStackEntry, terminal);
                    this.fireEvent(terminal);
                } else if (col == 100) {
                    TelRevoCallStackModelHandler.this.applyToNumberKeypad(callStackEntry, terminal);
                } else if (!((Boolean)TelRevoCallStackModelHandler.this.editModeActivation.get()).booleanValue()) {
                    if (!TelUtils.isStringNotEmpty(callStackEntry.getClNumber())) {
                        this.log.log(1000000, "[CallStackListListener#itemSelected] No number available, cannot initiate call to call stack entry.");
                        this.getHMIService().showPartialPopup(0, 300799);
                    } else {
                        TelRevoCallStackModelHandler.this.dialCallStackEntry(callStackEntry, terminal);
                    }
                } else {
                    this.log.log(1000000, "[CallStackListListener#itemSelected] Edit mode active, cannot initiate call to call stack entry.");
                }
            }
        }

        public void itemFocused(EvoListRow row, int model, int index, int col, int terminal) {
            this.log.log(10000000, "[CallStackListListener#itemFocused] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
            if (row instanceof CombinedCallStackRow) {
                CombinedCallStackRow combinedCallStackRow = (CombinedCallStackRow)row;
                CallStackEntry callStackEntry = combinedCallStackRow.getCallStackEntry();
                TelRevoCallStackModelHandler.this.setCurrentlyFocusedCallStackEntry(callStackEntry);
                TelRevoCallStackModelHandler.this.callStackFocused(callStackEntry, terminal);
            }
        }

        public void itemPressed(EvoListRow row, int id, int index, int col, int terminal) {
            this.log.log(10000000, "[CallStackListListener#itemPressed] row=%1, col=%2, terminal=%3", (Object)row, (long)col, (long)terminal);
        }
    }

    private static final class CallstackEntryActionChoiceValue
    extends CustomValueEnum {
        public static final CallstackEntryActionChoiceValue CALL = new CallstackEntryActionChoiceValue(0, "CALL");
        public static final CallstackEntryActionChoiceValue SHOW_DETAILS = new CallstackEntryActionChoiceValue(1, "SHOW_DETAILS");
        public static final CallstackEntryActionChoiceValue APPLY_TO_NUMBER_KEYPAD = new CallstackEntryActionChoiceValue(2, "APPLY_TO_NUMBER_KEYPAD");
        private static final long serialVersionUID = 1L;

        private CallstackEntryActionChoiceValue(int value, String name) {
            super(value, name);
        }
    }

    final class ClusterCallStackActionProxyReceiver
    extends DefaultActionProxyReceiver {
        ClusterCallStackActionProxyReceiver() {
        }

        public void clusterCallStackEntered(int terminalID) {
            TelRevoCallStackModelHandler.this.log.log(10000000, "[TelRevoCallStackModelHandler#clusterCallStackEntered]");
            TelRevoCallStackModelHandler.this.clusterCallStackEntered = true;
        }

        public void clusterCallStackExited(int terminalID) {
            TelRevoCallStackModelHandler.this.log.log(10000000, "[TelRevoCallStackModelHandler#clusterCallStackExited]");
            TelRevoCallStackModelHandler.this.clusterCallStackEntered = false;
        }
    }
}
