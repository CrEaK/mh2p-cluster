/*
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK)
 *
 * Licensed under CC BY-NC-SA 4.0
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 * NOT FOR COMMERCIAL USE
 */
package de.audi.tghu.combinavi.hmi;

import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayMapSetting;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.HudTurnFeed;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ModSettings;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.ModTexts;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.TurnAnimation;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.TurnBoxSetting;
import de.audi.atip.base.IFrameworkAccess;
import de.audi.atip.hmi.model.ChoiceModel;
import de.audi.atip.hmi.model.HMIModel;
import de.audi.atip.hmi.model.listener.DefaultChoiceListener;
import de.audi.atip.hmi.model.sysconst.SysConstModel;
import de.audi.atip.hmi.view.HMIView;
import de.audi.atip.hmi.view.Screen;
import de.audi.atip.model.CombiNaviModelBank;
import de.audi.tghu.combinavi.hmi.highg35.CombiNaviScreenFactory;
import de.audi.tghu.combinavi.hmi.highg35.FontFactory;
import de.eso.widgets.guide.IAbstractWidgetGuide;
import de.eso.widgets.guide.ICheckboxGuide;
import de.eso.widgets.guide.ICheckboxMenuItemConfigGuide;
import de.eso.widgets.guide.IFocusCursorGuide;
import de.eso.widgets.guide.IIconGuide;
import de.eso.widgets.guide.ILabelGuide;
import de.eso.widgets.guide.ILabelMenuItemConfigGuide;
import de.eso.widgets.guide.IMenuCombiGuide;
import de.eso.widgets.guide.IMenuItemGuide;
import de.eso.widgets.guide.IRadioButtonGuide;
import de.eso.widgets.guide.IRadioButtonMenuItemConfigGuide;
import de.eso.widgets.guide.IScreenAreaContainerGuide;
import de.eso.widgets.guide.IScreenGuide;
import de.eso.widgets.guide.ISelectionCursorGuide;
import de.eso.widgets.guide.ISubmenuMenuItemConfigGuide;
import de.eso.widgets.guide.ITitleLineCombiGuide;
import de.eso.widgets.guide.IWidgetFactoryGuide;

/**
 * "Smartphone Map" row (called "Carplay Map" up to beta 2) with a checkbox
 * in the cockpit's navigation menu
 * (screen nAV_FPK_MENU, 4000003, drawn by the MMI on the cluster terminal),
 * directly below "Karte". The checkbox is CarPlayMapSetting: on, the cockpit
 * keeps the CarPlay map while the phone sends the cockpit video, whatever
 * the MMI shows; off, it shows the Audi map. The same goes for Android
 * Auto's cluster map (KombiMapGuard). The row is only visible while CarPlay
 * or Android Auto sends a cockpit video (CarPlayMapSetting.isMenuVisible).
 *
 * How, the way luka-dev adds the CarPlay UpMix row on MIB2Q:
 * - Model: ChoiceModel MODEL_ID = module 40 index 33 (the stock CombiNavi
 *   bank has 0..32), added to the stock bank by the subclass Bank, which the
 *   shadowed Activator hands the HMI; the HMI resolves it like the stock
 *   checkbox models (4000024, 405177: value 1 = checked, the listener
 *   toggles it).
 * - Screen: Factory builds the menu with buildMenu, a copy of the generated
 *   CombiNaviScreenBag1.nAV_FPK_MENU (P2711 HMI) plus the row. The label
 *   text is set directly (ILabelGuide.setText), so it reads "Carplay Map" in
 *   every language and no text table changes.
 * - Visibility: MODEL_ID is also a condition id of the screen, so the HMI
 *   calls executeCondition for it when the screen connects and whenever the
 *   model fires; CarPlayMapSwitch fires it (forceUpdate) when the cockpit
 *   video starts or stops.
 * Every step falls back to the stock bank, factory or screen on an error.
 *
 * A second row, "Turn Box on Map", directly below (2026-12-04): the same
 * kind of row on ChoiceModel BOX_MODEL_ID = module 40 index 34, its checkbox
 * is TurnBoxSetting (on: Audi's box stays over the phone's map and CarPlay
 * leaves its turn card and arrival line out; off: the phone draws them and
 * the box is taken away there). Shown where the first row is, on a car with
 * the turn box (TurnBoxSetting.isMenuVisible).
 *
 * A submenu of the mod's own (2026-12-07): one more row, "Smartphone Cockpit",
 * always shown, opens a screen of the mod. The way in is Audi's own: the
 * navigation menu has a row "warnings" for the Asian regions (hidden
 * elsewhere), which fires event 4000006; the cockpit's state machine
 * (de.audi.tghu.combinavi.sm.CombiContextSMM) goes to state 4000029 on it,
 * without a guard, and that state shows screen 4000022
 * (nAV_FPK_SETTINGS_ASIA_WARNING); "back" leaves it like Audi's other
 * submenus. Outside those regions nothing else leads there, so the new row
 * fires the same event and the factory builds the mod's screen for 4000022.
 * In the Asian regions (2 to 5) it is the other way round (2026-12-18, issue
 * 23): there the "warnings" row is Audi's, and the auto zoom submenu row
 * (event 400491, state 4000031, screen 4000013, nAV_FPK_SETTINGS_AUTOZOOM)
 * is hidden by the same condition, an auto zoom checkbox in its place. That
 * transition has no guard either, the state no triggers of its own and the
 * same superstate for "back", so there the new row fires 400491 and the
 * factory builds the mod's screen for 4000013 (read in the lsd.jar of
 * MH2p_AS_AUG35_P2873 and P2711; the classes of combinavi are byte-identical
 * there and in the European P2873). The state machine is not touched. When
 * the region cannot be read, and with the menu switched off
 * (ModSettings.menuOff) there is no row and both screens stay Audi's. On the A6 C8 (P2711,
 * 2026-12-07, trial menue1): the row, the screen, checkboxes with and without
 * an icon, a radio group on a model of its own (itemSelected hands over the
 * row's widget id; -1 for a checkbox row) and "back" all work, without a
 * phone as well.
 * The texts of both menus come from ModTexts, in the MMI's language where
 * the mod has it (English, German and Chinese), asked for when a screen is built.
 * The box is one choice of four there (three in menue4, the fourth since menue8): a heading and the radio
 * rows off / only in the other tabs / everywhere, on a model of their own
 * (index 35) that shows TurnBoxSetting.mode(); the checkbox "Turn Box on Map"
 * of the navigation menu stays and shows the same setting (syncBox).
 * The screen's other rows are checkboxes: "Smartphone Map" on its model
 * above, and one row per key of SETTING_KEYS on a model of its own (index 36
 * and up), kept by ModSettings. A row is built only for
 * what is installed on the car (ModSettings.rowShown), looked at when the
 * screen is built, once per start of the MMI. Below "Turn Animation" follows
 * the distance it starts from: a heading and four radio rows on one more
 * model (after those of SETTING_KEYS), kept by ModSettings.distance (after
 * fantao888's version, issue 23). With a distance from settings.txt that is
 * none of the four, no row is chosen.
 *
 * Java 1.4 source level.
 */
public final class CarPlayMapMenu {

    static final int SCREEN_MENU = 4000003;
    static final int MODEL_ID = 4000033;
    private static final int INDEX = MODEL_ID % 100000;
    /* the English texts, for the log lines; what the menu shows comes from text() */
    private static final String LABEL = ModTexts.english(ModTexts.MAP);
    static final int BOX_MODEL_ID = 4000034;
    private static final int BOX_INDEX = BOX_MODEL_ID % 100000;
    private static final String BOX_LABEL = ModTexts.english(ModTexts.BOX_ON_MAP);
    /* the submenu: Audi's Asian warnings screen outside the Asian regions, its auto zoom screen in them */
    static final int SCREEN_SUBMENU = 4000022;
    private static final int EVENT_SUBMENU = 4000006;
    static final int SCREEN_SUBMENU_ASIA = 4000013;
    private static final int EVENT_SUBMENU_ASIA = 400491;
    /* the way in, decided with the submenu (submenuWanted) */
    private static volatile int subScreen = SCREEN_SUBMENU;
    private static volatile int subEvent = EVENT_SUBMENU;
    private static final int REGION_MODEL = 442;
    /*
     * The submenu's own rows: keys of ModSettings, in the order of the screen. Row i sits on the ChoiceModel
     * module 40 index SETTING_FIRST_INDEX + i. The texts of both menus are in ModTexts, by these keys.
     *
     * No row for the head-up display any more (komo34, 2026-12-19): switching it off left Audi's current street and
     * the navigation layout on the display while the phone guided (tester-02, S6, P2873, dev20 to dev28). Audi's own
     * setting "navigation off" lives in the cluster (HUDSetup.rgi), which the menu cannot reach; that setting in
     * Audi's own menu clears it. hud_navigation in settings.txt still decides what is installed.
     */
    private static final String[] SETTING_KEYS = {
        ModSettings.FLAG, ModSettings.ANIMATION, ModSettings.AUTO_CAMERA
    };
    /*
     * The box: one choice of four, radio rows on the ChoiceModel module 40 index 35. A radio row shows as
     * chosen while the model's value is its widget id, and itemSelected hands that id over (A6, menue1).
     * The row of TurnBoxSetting's mode m (MODE_OFF, MODE_TABS, MODE_ALL, MODE_BOTH) has the widget id
     * BOX_MODE_WIDGET + m and the text BOX_MODE_TEXTS[m]. The screen lists them in BOX_MODE_ORDER: the default
     * first, the two "only" choices last (a tester's wish, 2026-12-09).
     */
    static final int BOX_MODE_ID = BOX_MODEL_ID + 1;
    private static final int BOX_MODE_INDEX = BOX_MODE_ID % 100000;
    private static final int BOX_MODE_WIDGET = 601;
    private static final String[] BOX_MODE_TEXTS = { ModTexts.BOX_OFF, ModTexts.BOX_TABS, ModTexts.BOX_ALL, ModTexts.BOX_BOTH };
    private static final int[] BOX_MODE_ORDER = {
        TurnBoxSetting.MODE_TABS, TurnBoxSetting.MODE_BOTH, TurnBoxSetting.MODE_ALL, TurnBoxSetting.MODE_OFF
    };
    private static volatile ChoiceModel boxModeModel;
    /** Audi's name for the MMI's language, as its own screen factories ask for it (AbstractScreenFactory). */
    private static final String LANGUAGE_COMPONENT = "LANG_COMPONENT_HMI";
    private static volatile IFrameworkAccess framework;
    private static String lastLanguage = "";
    private static final int SETTING_FIRST_INDEX = BOX_MODE_INDEX + 1;
    private static final int SETTING_FIRST_ID = BOX_MODE_ID + 1;
    /* the distance the turn animation starts from: radio rows, row i has the widget id DISTANCE_WIDGET + i */
    private static final int DISTANCE_INDEX = SETTING_FIRST_INDEX + SETTING_KEYS.length;
    private static final int DISTANCE_ID = SETTING_FIRST_ID + SETTING_KEYS.length;
    private static final int DISTANCE_WIDGET = 621;
    private static final ChoiceModel[] settingModels = new ChoiceModel[SETTING_KEYS.length];
    private static final int SUB_UNKNOWN = 0;
    private static final int SUB_YES = 1;
    private static final int SUB_NO = 2;
    private static int submenu = SUB_UNKNOWN;

    private static volatile ChoiceModel model;
    private static volatile ChoiceModel boxModel;

    private CarPlayMapMenu() {
    }

    static CombiNaviModelBank newBank() {
        try {
            return new Bank();
        } catch (Throwable t) {
            CarPlayMapSetting.log("Carplay Map: model bank failed, stock menu: " + t);
            return new CombiNaviModelBank();
        }
    }

    static CombiNaviScreenFactory newFactory(IFrameworkAccess fw, IWidgetFactoryGuide widgetFactory) {
        framework = fw;
        try {
            return new Factory(fw, widgetFactory);
        } catch (Throwable t) {
            CarPlayMapSetting.log("Carplay Map: screen factory failed, stock menu: " + t);
            return new CombiNaviScreenFactory(fw, widgetFactory);
        }
    }

    /*
     * The MMI's language as Audi's code for it ("de_DE", "en_GB", ...), asked for whenever a screen is built;
     * null when it cannot be read, which gives English. The HMI drops its built screens when the language
     * changes, so the menus follow at their next opening.
     */
    private static String language() {
        String code = null;
        try {
            code = framework.getLanguageMgr().getCurrentLanguage(LANGUAGE_COMPONENT).getHmiCode();
        } catch (Throwable t) {
            code = null;
        }
        try {
            String now = String.valueOf(code);
            if (!now.equals(lastLanguage)) {
                lastLanguage = now;
                CarPlayMapSetting.log("Smartphone Cockpit menu: the MMI's language is " + now + ", texts in "
                        + ModTexts.language(code));
            }
        } catch (Throwable t) {
        }
        return code;
    }

    /** What the menu shows for a key of ModTexts, in the MMI's language. */
    private static String text(String key) {
        return ModTexts.text(key, language());
    }

    /*
     * The submenu and its way in: outside the Asian regions screen 4000022 (Audi's warnings, hidden there), in
     * them screen 4000013 (Audi's auto zoom submenu, hidden there). Decided once, by the first screen that asks,
     * so that the row and its screen agree.
     */
    static synchronized boolean submenuWanted(int terminalID) {
        if (submenu == SUB_UNKNOWN) {
            submenu = SUB_NO;
            try {
                if (ModSettings.menuOff()) {
                    CarPlayMapSetting.log("Smartphone Cockpit menu: off (cockpit_menu=0 or the file menu_off)");
                } else {
                    int region = ((SysConstModel) CombiNaviScreenFactory.getModel(REGION_MODEL, terminalID)).getValue();
                    if (region == 2 || region == 3 || region == 4 || region == 5) {
                        subScreen = SCREEN_SUBMENU_ASIA;
                        subEvent = EVENT_SUBMENU_ASIA;
                        submenu = SUB_YES;
                        CarPlayMapSetting.log("Smartphone Cockpit menu: wanted (region " + region
                                + ", Asian: in place of Audi's auto zoom submenu, hidden here; its warnings stay)");
                    } else {
                        submenu = SUB_YES;
                        CarPlayMapSetting.log("Smartphone Cockpit menu: wanted (region " + region + ")");
                    }
                }
            } catch (Throwable t) {
                CarPlayMapSetting.log("Smartphone Cockpit menu: not built, the region could not be read: " + t);
            }
        }
        return submenu == SUB_YES;
    }

    /* fires the model so that open menu screens run executeCondition again */
    static void refresh() {
        ChoiceModel m = model;
        if (m != null) {
            synchronized (m) {
                m.forceUpdate(true);
                try {
                    m.setValue(CarPlayMapSetting.isEnabled() ? 1 : 0);
                } finally {
                    m.forceUpdate(false);
                }
            }
        }
        syncBox();
    }

    /*
     * The box has two views of one setting: the checkbox "Turn Box on Map" of the navigation menu and the
     * choice of four in the submenu. After either was used both models get what TurnBoxSetting says now.
     */
    static void syncBox() {
        ChoiceModel b = boxModel;
        if (b != null) {
            synchronized (b) {
                b.forceUpdate(true);
                try {
                    b.setValue(TurnBoxSetting.isOnMap() ? 1 : 0);
                } finally {
                    b.forceUpdate(false);
                }
            }
        }
        ChoiceModel c = boxModeModel;
        if (c != null) {
            synchronized (c) {
                c.forceUpdate(true);
                try {
                    c.setValue(BOX_MODE_WIDGET + TurnBoxSetting.mode());
                } finally {
                    c.forceUpdate(false);
                }
            }
        }
    }

    static final class Bank extends CombiNaviModelBank {
        Bank() {
            super();
            HMIModel[] grown = new HMIModel[DISTANCE_INDEX + 1];
            System.arraycopy(this.models, 0, grown, 0, this.models.length);
            this.models = grown;
            int stock = this.modelIDs.length;
            int[] ids = new int[stock + 4 + SETTING_KEYS.length];
            System.arraycopy(this.modelIDs, 0, ids, 0, stock);
            ids[stock] = MODEL_ID;
            ids[stock + 1] = BOX_MODEL_ID;
            ids[stock + 2] = BOX_MODE_ID;
            for (int i = 0; i < SETTING_KEYS.length; ++i) {
                ids[stock + 3 + i] = SETTING_FIRST_ID + i;
            }
            ids[stock + 3 + SETTING_KEYS.length] = DISTANCE_ID;
            this.modelIDs = ids;
        }

        /*
         * The model of a row of the submenu: a checkbox on ModSettings. Switching stores the value and tells
         * the readers (HudTurnFeed.settingChanged), which look the switches up where they use them.
         */
        private void createSetting(int modelIdx) {
            if (this.models[modelIdx] != null) {
                return;
            }
            final int n = modelIdx - SETTING_FIRST_INDEX;
            final String key = SETTING_KEYS[n];
            final String label = ModTexts.english(key);
            final ChoiceModel m = new ChoiceModel(SETTING_FIRST_ID + n);
            m.setChoiceListener(new DefaultChoiceListener() {
                public void itemSelected(int id, int itemID, int col, int terminalID) {
                    try {
                        boolean on = m.getValue() != 1;
                        m.setValue(on ? 1 : 0);
                        String what = label + ": menu set " + (on ? "on" : "off") + ModSettings.set(key, on);
                        CarPlayMapSetting.log("Smartphone Cockpit menu: " + what);
                        HudTurnFeed.settingChanged(what);
                    } catch (Throwable t) {
                        CarPlayMapSetting.log("Smartphone Cockpit menu: " + label + ": toggle failed: " + t);
                    }
                }
            });
            m.setValue(ModSettings.value(key) ? 1 : 0);
            this.models[modelIdx] = m;
            settingModels[n] = m;
        }

        /* the second row's model: the same kind as the first one's */
        private void createBoxModel(int modelIdx) {
            if (this.models[modelIdx] != null) {
                return;
            }
            final ChoiceModel m = new ChoiceModel(BOX_MODEL_ID);
            m.setChoiceListener(new DefaultChoiceListener() {
                public void itemSelected(int id, int itemID, int col, int terminalID) {
                    try {
                        int value = m.getValue() == 1 ? 0 : 1;
                        m.setValue(value);
                        TurnBoxSetting.setOnMap(value == 1);
                        syncBox();
                    } catch (Throwable t) {
                        CarPlayMapSetting.log("Turn Box on Map: toggle failed: " + t);
                    }
                }
            });
            m.setValue(TurnBoxSetting.isOnMap() ? 1 : 0);
            this.models[modelIdx] = m;
            boxModel = m;
        }

        /* The model of the submenu's four radio rows for the box (TurnBoxSetting.mode). */
        private void createBoxMode(int modelIdx) {
            if (this.models[modelIdx] != null) {
                return;
            }
            final ChoiceModel m = new ChoiceModel(BOX_MODE_ID);
            m.setChoiceListener(new DefaultChoiceListener() {
                public void itemSelected(int id, int itemID, int col, int terminalID) {
                    try {
                        int mode = itemID - BOX_MODE_WIDGET;
                        if (mode < TurnBoxSetting.MODE_OFF || mode > TurnBoxSetting.MODE_BOTH) {
                            CarPlayMapSetting.log("Turn Box: a row the menu does not have was chosen (item " + itemID + ")");
                            return;
                        }
                        m.setValue(itemID);
                        TurnBoxSetting.setMode(mode);
                        syncBox();
                    } catch (Throwable t) {
                        CarPlayMapSetting.log("Turn Box: choosing failed: " + t);
                    }
                }
            });
            m.setValue(BOX_MODE_WIDGET + TurnBoxSetting.mode());
            this.models[modelIdx] = m;
            boxModeModel = m;
        }

        /* The model of the submenu's four radio rows for the animation's distance (ModSettings.distance). */
        private void createDistance(int modelIdx) {
            if (this.models[modelIdx] != null) {
                return;
            }
            final int[] metres = ModSettings.distances();
            final ChoiceModel m = new ChoiceModel(DISTANCE_ID);
            m.setChoiceListener(new DefaultChoiceListener() {
                public void itemSelected(int id, int itemID, int col, int terminalID) {
                    try {
                        int row = itemID - DISTANCE_WIDGET;
                        if (row < 0 || row >= metres.length) {
                            CarPlayMapSetting.log("Turn Animation From: a row the menu does not have was chosen (item " + itemID + ")");
                            return;
                        }
                        m.setValue(itemID);
                        String what = "Turn Animation From: menu set " + metres[row] + " m" + ModSettings.setDistance(metres[row]);
                        CarPlayMapSetting.log("Smartphone Cockpit menu: " + what);
                        HudTurnFeed.settingChanged(what);
                    } catch (Throwable t) {
                        CarPlayMapSetting.log("Turn Animation From: choosing failed: " + t);
                    }
                }
            });
            int now = TurnAnimation.menuDistance();
            int chosen = 0;     /* no row: a distance from settings.txt that is none of the four */
            for (int i = 0; i < metres.length; ++i) {
                if (metres[i] == now) {
                    chosen = DISTANCE_WIDGET + i;
                }
            }
            m.setValue(chosen);
            this.models[modelIdx] = m;
        }

        protected synchronized void createModel(int modelIdx) {
            if (modelIdx == DISTANCE_INDEX) {
                createDistance(modelIdx);
                return;
            }
            if (modelIdx == BOX_INDEX) {
                createBoxModel(modelIdx);
                return;
            }
            if (modelIdx == BOX_MODE_INDEX) {
                createBoxMode(modelIdx);
                return;
            }
            if (modelIdx >= SETTING_FIRST_INDEX && modelIdx < SETTING_FIRST_INDEX + SETTING_KEYS.length) {
                createSetting(modelIdx);
                return;
            }
            if (modelIdx != INDEX) {
                super.createModel(modelIdx);
                return;
            }
            if (this.models[modelIdx] != null) {
                return;
            }
            final ChoiceModel m = new ChoiceModel(MODEL_ID);
            m.setChoiceListener(new DefaultChoiceListener() {
                public void itemSelected(int id, int itemID, int col, int terminalID) {
                    try {
                        int value = m.getValue() == 1 ? 0 : 1;
                        m.setValue(value);
                        CarPlayMapSetting.setEnabled(value == 1);
                    } catch (Throwable t) {
                        CarPlayMapSetting.log("Carplay Map: toggle failed: " + t);
                    }
                }
            });
            m.setValue(CarPlayMapSetting.isEnabled() ? 1 : 0);
            this.models[modelIdx] = m;
            model = m;
            CarPlayMapSetting.setMenuListener(new Runnable() {
                public void run() {
                    refresh();
                }
            });
        }
    }

    /* the navigation menu last built has the submenu's row in place of the two checkboxes */
    private static volatile boolean rowOnly;

    static final class Factory extends CombiNaviScreenFactory {
        private boolean logged;
        private boolean subLogged;
        private boolean subOurs;        /* the submenu's screen (subScreen) is the mod's, not Audi's */

        Factory(IFrameworkAccess fw, IWidgetFactoryGuide widgetFactory) {
            super(fw, widgetFactory);
        }

        protected Screen createScreen(int screenID, int terminalID) {
            if (screenID == SCREEN_MENU) {
                try {
                    Screen s = buildMenu(this, terminalID);
                    if (!logged) {
                        logged = true;
                        CarPlayMapSetting.log("Carplay Map: menu row added (terminal " + terminalID + ")");
                        CarPlayMapSetting.log(rowOnly
                                ? "Smartphone Cockpit menu: its row is second in the navigation menu, the two checkboxes are in the submenu only"
                                : "Smartphone Cockpit menu: no submenu row, the two checkboxes are in the navigation menu");
                    }
                    return s;
                } catch (Throwable t) {
                    CarPlayMapSetting.log("Carplay Map: menu row not added, stock menu: " + t);
                }
            }
            if ((screenID == SCREEN_SUBMENU || screenID == SCREEN_SUBMENU_ASIA) && submenuWanted(terminalID)
                    && screenID == subScreen) {
                try {
                    Screen s = buildSubmenu(this, terminalID);
                    subOurs = true;
                    if (!subLogged) {
                        subLogged = true;
                        CarPlayMapSetting.log("Smartphone Cockpit menu: screen built (terminal " + terminalID + ")");
                    }
                    return s;
                } catch (Throwable t) {
                    subOurs = false;
                    CarPlayMapSetting.log("Smartphone Cockpit menu: screen not built, Audi's screen " + screenID
                            + " instead: " + t);
                }
            }
            return super.createScreen(screenID, terminalID);
        }

        public void executeCondition(int modelId, int screenId, HMIView[] conditionWidgets, int terminalID) {
            if (screenId == subScreen && subOurs) {
                return;         /* the mod's screen has no conditions; Audi's for that screen do not fit its widgets */
            }
            if (screenId == SCREEN_MENU && modelId == MODEL_ID) {
                try {
                    ((IMenuItemGuide) conditionWidgets[0]).setVisibleByGuide(CarPlayMapSetting.isMenuVisible());
                } catch (Throwable t) {
                    CarPlayMapSetting.log("Carplay Map: row visibility failed: " + t);
                }
                return;
            }
            if (screenId == SCREEN_MENU && modelId == BOX_MODEL_ID) {
                try {
                    ((IMenuItemGuide) conditionWidgets[0]).setVisibleByGuide(TurnBoxSetting.isMenuVisible());
                } catch (Throwable t) {
                    CarPlayMapSetting.log("Turn Box on Map: row visibility failed: " + t);
                }
                return;
            }
            super.executeCondition(modelId, screenId, conditionWidgets, terminalID);
        }
    }

    /* CombiNaviScreenBag1.nAV_FPK_MENU of the P2711 HMI with the added row */
    private static Screen buildMenu(CombiNaviScreenFactory screenFactory, int terminalID) {
        IWidgetFactoryGuide widgetFactory = screenFactory.getWidgetFactory(terminalID);
        IFocusCursorGuide audi2PlusFocusCursor = widgetFactory.createFocusCursor();
        ISelectionCursorGuide selection_Cursor = widgetFactory.createSelectionCursor();
        IIconGuide mapIcon = widgetFactory.createIcon();
        mapIcon.setBitmaps(new int[]{4000005});
        mapIcon.setBoundsByGuide(0, 0, 40, 40);
        mapIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        mapIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide map_Label = widgetFactory.createLabel();
        map_Label.setTextIds(new int[]{4000001});
        ILabelMenuItemConfigGuide mapConfig = widgetFactory.createLabelMenuItemConfig();
        mapConfig.add(mapIcon);
        mapConfig.add(map_Label);
        IMenuItemGuide map = widgetFactory.createMenuItem(mapConfig);
        map.setModelID(4000027);
        map.setEvent(4000011);
        map.setWidgetId(0);
        /* added: the Carplay Map row (icon of the Karte row, text without a
         * text table, checkbox on MODEL_ID); shown by executeCondition */
        IIconGuide carplayMapIcon = widgetFactory.createIcon();
        carplayMapIcon.setBitmaps(new int[]{4000005});
        carplayMapIcon.setBoundsByGuide(0, 0, 40, 40);
        carplayMapIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        carplayMapIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide carplayMap_Label = widgetFactory.createLabel();
        carplayMap_Label.setText(text(ModTexts.MAP));
        ICheckboxGuide carplayMapCheckbox = widgetFactory.createCheckbox();
        carplayMapCheckbox.setModelID(MODEL_ID);
        ICheckboxMenuItemConfigGuide carplayMapConfig = widgetFactory.createCheckboxMenuItemConfig();
        carplayMapConfig.add(carplayMapIcon);
        carplayMapConfig.add(carplayMap_Label);
        carplayMapConfig.add(carplayMapCheckbox);
        IMenuItemGuide carplayMap = widgetFactory.createMenuItem(carplayMapConfig);
        carplayMap.setModelID(MODEL_ID);
        carplayMap.setVisibleByGuide(CarPlayMapSetting.isMenuVisible());
        /* added: the Turn Box on Map row, built like the row above on BOX_MODEL_ID */
        IIconGuide turnBoxIcon = widgetFactory.createIcon();
        turnBoxIcon.setBitmaps(new int[]{4000005});
        turnBoxIcon.setBoundsByGuide(0, 0, 40, 40);
        turnBoxIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        turnBoxIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide turnBox_Label = widgetFactory.createLabel();
        turnBox_Label.setText(text(ModTexts.BOX_ON_MAP));
        ICheckboxGuide turnBoxCheckbox = widgetFactory.createCheckbox();
        turnBoxCheckbox.setModelID(BOX_MODEL_ID);
        ICheckboxMenuItemConfigGuide turnBoxConfig = widgetFactory.createCheckboxMenuItemConfig();
        turnBoxConfig.add(turnBoxIcon);
        turnBoxConfig.add(turnBox_Label);
        turnBoxConfig.add(turnBoxCheckbox);
        IMenuItemGuide turnBox = widgetFactory.createMenuItem(turnBoxConfig);
        turnBox.setModelID(BOX_MODEL_ID);
        turnBox.setVisibleByGuide(TurnBoxSetting.isMenuVisible());
        /* added: the row that opens the mod's submenu, built like Audi's submenu rows below */
        IMenuItemGuide cockpitMenu = null;
        if (submenuWanted(terminalID)) {
            try {
                IIconGuide cockpitMenuIcon = widgetFactory.createIcon();
                cockpitMenuIcon.setBitmaps(new int[]{4000012});
                cockpitMenuIcon.setBoundsByGuide(0, 0, 40, 40);
                cockpitMenuIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
                cockpitMenuIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
                ILabelGuide cockpitMenu_Label = widgetFactory.createLabel();
                cockpitMenu_Label.setText(text(ModTexts.MENU));
                ISubmenuMenuItemConfigGuide cockpitMenuConfig = widgetFactory.createSubmenuMenuItemConfig();
                cockpitMenuConfig.add(cockpitMenuIcon);
                cockpitMenuConfig.add(cockpitMenu_Label);
                cockpitMenu = widgetFactory.createMenuItem(cockpitMenuConfig);
                cockpitMenu.setEvent(subEvent);
            } catch (Throwable t) {
                cockpitMenu = null;
                CarPlayMapSetting.log("Smartphone Cockpit menu: row not built: " + t);
            }
        }
        IIconGuide lastDestIcon = widgetFactory.createIcon();
        lastDestIcon.setBitmaps(new int[]{4000006});
        lastDestIcon.setBoundsByGuide(0, 0, 40, 40);
        lastDestIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        lastDestIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide lastDestinations_Label = widgetFactory.createLabel();
        lastDestinations_Label.setTextIds(new int[]{4000002});
        ILabelMenuItemConfigGuide last_destinationsConfig = widgetFactory.createLabelMenuItemConfig();
        last_destinationsConfig.add(lastDestIcon);
        last_destinationsConfig.add(lastDestinations_Label);
        IMenuItemGuide last_destinations = widgetFactory.createMenuItem(last_destinationsConfig);
        last_destinations.setModelID(4000027);
        last_destinations.setEvent(4000011);
        last_destinations.setWidgetId(2);
        IIconGuide favIcon = widgetFactory.createIcon();
        favIcon.setBitmaps(new int[]{4000002});
        favIcon.setBoundsByGuide(0, 0, 40, 40);
        favIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        favIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide favorites_Label = widgetFactory.createLabel();
        favorites_Label.setTextIds(new int[]{4000128});
        ILabelMenuItemConfigGuide favoritesConfig = widgetFactory.createLabelMenuItemConfig();
        favoritesConfig.add(favIcon);
        favoritesConfig.add(favorites_Label);
        IMenuItemGuide favorites = widgetFactory.createMenuItem(favoritesConfig);
        favorites.setModelID(4000027);
        favorites.setEvent(4000011);
        favorites.setWidgetId(1);
        ILabelGuide empty_Label1 = widgetFactory.createLabel();
        ILabelMenuItemConfigGuide emptySpaceBeforeSeperatingLineConfig = widgetFactory.createLabelMenuItemConfig();
        emptySpaceBeforeSeperatingLineConfig.add(empty_Label1);
        IMenuItemGuide emptySpaceBeforeSeperatingLine = widgetFactory.createMenuItem(emptySpaceBeforeSeperatingLineConfig);
        emptySpaceBeforeSeperatingLine.setBoundsByGuide(0, 0, -1, 1);
        emptySpaceBeforeSeperatingLine.setEnabledByGuide(false);
        emptySpaceBeforeSeperatingLine.setInfoLineEnabled(false);
        emptySpaceBeforeSeperatingLine.setSeparatingLineType(1);
        emptySpaceBeforeSeperatingLine.setSkippedByCursor(true);
        ILabelGuide empty_Label2 = widgetFactory.createLabel();
        ILabelMenuItemConfigGuide emptySpaceAfterSeperatingLineConfig = widgetFactory.createLabelMenuItemConfig();
        emptySpaceAfterSeperatingLineConfig.add(empty_Label2);
        IMenuItemGuide emptySpaceAfterSeperatingLine = widgetFactory.createMenuItem(emptySpaceAfterSeperatingLineConfig);
        emptySpaceAfterSeperatingLine.setBoundsByGuide(0, 0, -1, 42);
        emptySpaceAfterSeperatingLine.setEnabledByGuide(false);
        emptySpaceAfterSeperatingLine.setInfoLineEnabled(false);
        emptySpaceAfterSeperatingLine.setSkippedByCursor(true);
        IIconGuide stopGuidanceIcon = widgetFactory.createIcon();
        stopGuidanceIcon.setBitmaps(new int[]{4000008});
        stopGuidanceIcon.setBoundsByGuide(0, 0, 40, 40);
        stopGuidanceIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        stopGuidanceIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide stopGuidance_Label = widgetFactory.createLabel();
        stopGuidance_Label.setTextIds(new int[]{4000051});
        ILabelMenuItemConfigGuide stop_guidanceConfig = widgetFactory.createLabelMenuItemConfig();
        stop_guidanceConfig.add(stopGuidanceIcon);
        stop_guidanceConfig.add(stopGuidance_Label);
        IMenuItemGuide stop_guidance = widgetFactory.createMenuItem(stop_guidanceConfig);
        stop_guidance.setModelID(4000007);
        IIconGuide mapOrientIcon = widgetFactory.createIcon();
        mapOrientIcon.setBitmaps(new int[]{4000009});
        mapOrientIcon.setBoundsByGuide(0, 0, 40, 40);
        mapOrientIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        mapOrientIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide mapDisplay_Label = widgetFactory.createLabel();
        mapDisplay_Label.setTextIds(new int[]{4000004});
        ISubmenuMenuItemConfigGuide map_orientationConfig = widgetFactory.createSubmenuMenuItemConfig();
        map_orientationConfig.add(mapOrientIcon);
        map_orientationConfig.add(mapDisplay_Label);
        IMenuItemGuide map_orientation = widgetFactory.createMenuItem(map_orientationConfig);
        map_orientation.setEvent(400488);
        IIconGuide autoZoomIcon = widgetFactory.createIcon();
        autoZoomIcon.setBitmaps(new int[]{4000010});
        autoZoomIcon.setBoundsByGuide(0, 0, 40, 40);
        autoZoomIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        autoZoomIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide autoZoom_Label = widgetFactory.createLabel();
        autoZoom_Label.setTextIds(new int[]{4000005});
        ISubmenuMenuItemConfigGuide auto_zoom_not_AsiaConfig = widgetFactory.createSubmenuMenuItemConfig();
        auto_zoom_not_AsiaConfig.add(autoZoomIcon);
        auto_zoom_not_AsiaConfig.add(autoZoom_Label);
        IMenuItemGuide auto_zoom_not_Asia = widgetFactory.createMenuItem(auto_zoom_not_AsiaConfig);
        auto_zoom_not_Asia.setEvent(400491);
        IIconGuide autoZoom_Asia_Icon = widgetFactory.createIcon();
        autoZoom_Asia_Icon.setBitmaps(new int[]{4000010});
        autoZoom_Asia_Icon.setBoundsByGuide(0, 0, 40, 40);
        autoZoom_Asia_Icon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        autoZoom_Asia_Icon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ICheckboxGuide autoZoom_Asia_Checkbox = widgetFactory.createCheckbox();
        autoZoom_Asia_Checkbox.setModelID(405177);
        ICheckboxMenuItemConfigGuide autoZoom_AsiaConfig = widgetFactory.createCheckboxMenuItemConfig();
        autoZoom_AsiaConfig.setTextIds(new int[]{4000142});
        autoZoom_AsiaConfig.add(autoZoom_Asia_Icon);
        autoZoom_AsiaConfig.add(autoZoom_Asia_Checkbox);
        IMenuItemGuide autoZoom_Asia = widgetFactory.createMenuItem(autoZoom_AsiaConfig);
        autoZoom_Asia.setModelID(405177);
        IIconGuide trafficStatusBarIcon = widgetFactory.createIcon();
        trafficStatusBarIcon.setBitmaps(new int[]{4000011});
        trafficStatusBarIcon.setBoundsByGuide(0, 0, 40, 40);
        trafficStatusBarIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        trafficStatusBarIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ICheckboxGuide trafficStatusBarCheckbox = widgetFactory.createCheckbox();
        trafficStatusBarCheckbox.setModelID(4000024);
        ICheckboxMenuItemConfigGuide trafficStatusBar_AsiaConfig = widgetFactory.createCheckboxMenuItemConfig();
        trafficStatusBar_AsiaConfig.setTextIds(new int[]{4000107});
        trafficStatusBar_AsiaConfig.add(trafficStatusBarIcon);
        trafficStatusBar_AsiaConfig.add(trafficStatusBarCheckbox);
        IMenuItemGuide trafficStatusBar_Asia = widgetFactory.createMenuItem(trafficStatusBar_AsiaConfig);
        trafficStatusBar_Asia.setModelID(4000024);
        IIconGuide mapContentIcon = widgetFactory.createIcon();
        mapContentIcon.setBitmaps(new int[]{4000012});
        mapContentIcon.setBoundsByGuide(0, 0, 40, 40);
        mapContentIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        mapContentIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide mapContent_Label = widgetFactory.createLabel();
        mapContent_Label.setTextIds(new int[]{4000006});
        ISubmenuMenuItemConfigGuide map_contentConfig = widgetFactory.createSubmenuMenuItemConfig();
        map_contentConfig.add(mapContentIcon);
        map_contentConfig.add(mapContent_Label);
        IMenuItemGuide map_content = widgetFactory.createMenuItem(map_contentConfig);
        map_content.setEvent(400432);
        IIconGuide warningIcon = widgetFactory.createIcon();
        warningIcon.setBitmaps(new int[]{4000013});
        warningIcon.setBoundsByGuide(0, 0, 40, 40);
        warningIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
        warningIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        ILabelGuide warning_Label = widgetFactory.createLabel();
        warning_Label.setTextIds(new int[]{4000087});
        ISubmenuMenuItemConfigGuide warnings_AsiaConfig = widgetFactory.createSubmenuMenuItemConfig();
        warnings_AsiaConfig.add(warningIcon);
        warnings_AsiaConfig.add(warning_Label);
        IMenuItemGuide warnings_Asia = widgetFactory.createMenuItem(warnings_AsiaConfig);
        warnings_Asia.setEvent(4000006);
        IMenuCombiGuide menu = widgetFactory.createMenuCombi();
        menu.setBoundsByGuide(523, 216, 876, 367);
        menu.setCoordinateSets(new int[]{3, 523, 216, 876, 367, 703, 216, 516, 367});
        menu.setItemsGap(7);
        menu.add(audi2PlusFocusCursor, 1);
        menu.add(selection_Cursor, 2);
        menu.add(map);
        if (cockpitMenu != null) {
            /* everything of the mod is in the submenu: its row takes the place of the two checkboxes */
            menu.add(cockpitMenu);
        } else {
            menu.add(carplayMap);
            menu.add(turnBox);
        }
        menu.add(last_destinations);
        menu.add(favorites);
        menu.add(emptySpaceBeforeSeperatingLine);
        menu.add(emptySpaceAfterSeperatingLine);
        menu.add(stop_guidance);
        menu.add(map_orientation);
        menu.add(auto_zoom_not_Asia);
        menu.add(autoZoom_Asia);
        menu.add(trafficStatusBar_Asia);
        menu.add(map_content);
        menu.add(warnings_Asia);
        IScreenAreaContainerGuide mainArea = widgetFactory.createClusterGlassPlate();
        mainArea.setBoundsByGuide(0, 0, 1920, 720);
        mainArea.add(menu);
        ILabelGuide screenName = widgetFactory.createLabel();
        screenName.setTextIds(new int[]{4000016});
        screenName.setAlignment(2, 6);
        screenName.setBoundsByGuide(114, 0, 792, 62);
        screenName.setCoordinateSets(new int[]{3, 114, 0, 792, 62, 96, 0, 432, 62});
        screenName.setHighlightedByGuide(true);
        IIconGuide screenNameBackgroundImage_GB = widgetFactory.createIcon();
        screenNameBackgroundImage_GB.setBitmaps(new int[]{653});
        screenNameBackgroundImage_GB.setBoundsByGuide(0, 79, 1020, -1);
        screenNameBackgroundImage_GB.setCoordinateSets(new int[]{1, 0, 79, 1020, -1, 0, 79, 432, -1});
        screenNameBackgroundImage_GB.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        screenNameBackgroundImage_GB.setScaleMode(1);
        screenNameBackgroundImage_GB.setVisibleByGuide(false);
        IIconGuide screenNameBackgroundImage_KB = widgetFactory.createIcon();
        screenNameBackgroundImage_KB.setBitmaps(new int[]{658});
        screenNameBackgroundImage_KB.setBoundsByGuide(0, 79, 626, -1);
        screenNameBackgroundImage_KB.setCoordinateSets(new int[]{2, 0, 79, 626, -1, 0, 79, 626, -1});
        screenNameBackgroundImage_KB.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        screenNameBackgroundImage_KB.setScaleMode(1);
        screenNameBackgroundImage_KB.setVisibleByGuide(false);
        IScreenAreaContainerGuide screenNameArea = widgetFactory.createScreenAreaContainer();
        screenNameArea.setBoundsByGuide(452, 136, 1020, 62);
        screenNameArea.setCoordinateSets(new int[]{3, 452, 136, 1020, 62, 649, 136, 432, 62});
        screenNameArea.add(screenName);
        screenNameArea.add(screenNameBackgroundImage_GB);
        screenNameArea.add(screenNameBackgroundImage_KB);
        IScreenGuide nAV_FPK_MENUScreen = widgetFactory.createScreen(4000003, screenFactory, terminalID);
        nAV_FPK_MENUScreen.setFonts(FontFactory.getFonts(0));
        nAV_FPK_MENUScreen.setColorIndices(new int[]{7, 0, 4, 2, 0});
        nAV_FPK_MENUScreen.setColorPalettes(new int[][]{{-1, 255, -1, -1, 0x666666FF, -286331137, -1751672833, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -1526331649, -1550414337, 0x666666FF, -277975297, -1644166913, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -88398337, -35146753, 0x666666FF, -1005057, -373003009, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, 278507007, 2093470463, 0x666666FF, -1863122945, 1421856255, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -2085221633, -1042643713, 0x666666FF, -721771009, -2137105665, 0, -88398337, 278507007, -2085221633, -1526331649}});
        nAV_FPK_MENUScreen.setPermanentElementsState(new int[]{0, 0});
        nAV_FPK_MENUScreen.add(mainArea, 14);
        nAV_FPK_MENUScreen.add(screenNameArea, 3);
        nAV_FPK_MENUScreen.setModelIDs(new int[]{4000027});
        nAV_FPK_MENUScreen.setEventIDs(new int[]{4000011});
        /* sorted: AbstractScreenBase looks the ids up with a binary search */
        if (cockpitMenu != null) {
            /* Audi's own three conditions: the two checkbox rows are not in this menu */
            nAV_FPK_MENUScreen.setConditionWidgets(new int[]{442, 403808, 403815}, new IAbstractWidgetGuide[][]{{auto_zoom_not_Asia, autoZoom_Asia, trafficStatusBar_Asia, warnings_Asia}, {auto_zoom_not_Asia, autoZoom_Asia}, {stop_guidance}});
        } else {
            nAV_FPK_MENUScreen.setConditionWidgets(new int[]{442, 403808, 403815, MODEL_ID, BOX_MODEL_ID}, new IAbstractWidgetGuide[][]{{auto_zoom_not_Asia, autoZoom_Asia, trafficStatusBar_Asia, warnings_Asia}, {auto_zoom_not_Asia, autoZoom_Asia}, {stop_guidance}, {carplayMap}, {turnBox}});
        }
        rowOnly = cockpitMenu != null;
        return (Screen) nAV_FPK_MENUScreen;
    }

    /*
     * The mod's submenu, in place of nAV_FPK_SETTINGS_ASIA_WARNING (4000022), in the Asian regions of
     * nAV_FPK_SETTINGS_AUTOZOOM (4000013). Title line, back symbol, menu
     * and screen as in Audi's submenus (CombiNaviScreenBag1.nAV_FPK_SETTINGS_AUTOZOOM of the P2711 HMI);
     * texts set directly. Rows without an event, so switching stays on the screen. The rows are built one by
     * one: one that cannot be built is left out and named in the log.
     */
    private static Screen buildSubmenu(CombiNaviScreenFactory screenFactory, int terminalID) {
        IWidgetFactoryGuide widgetFactory = screenFactory.getWidgetFactory(terminalID);
        ILabelGuide moduleLabel = widgetFactory.createLabel();
        moduleLabel.setTextIds(new int[]{4000016});
        moduleLabel.setAlignment(2, 6);
        moduleLabel.setCoordinateSets(new int[]{1, 0, 0, -1, -1, 0, 0, -1, -1});
        moduleLabel.setHighlightedByGuide(true);
        ILabelGuide screenName = widgetFactory.createLabel();
        screenName.setText(text(ModTexts.MENU));
        screenName.setAlignment(2, 6);
        screenName.setCoordinateSets(new int[]{3, 0, 0, -1, -1, 0, 0, 326, -1});
        IIconGuide backButtonIcon = widgetFactory.createIcon();
        backButtonIcon.setBitmaps(new int[]{4000014});
        backButtonIcon.setBoundsByGuide(0, 0, 40, 40);
        backButtonIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
        backButtonIcon.setScaleMode(1);
        ITitleLineCombiGuide mainGoupNameMid = widgetFactory.createTitleLineCombi();
        mainGoupNameMid.setFonts(FontFactory.getFonts(1));
        mainGoupNameMid.setBoundsByGuide(512, 149, 896, 67);
        mainGoupNameMid.setChainedAction(0);
        mainGoupNameMid.setCoordinateSets(new int[]{3, 512, 149, 896, 67, 693, 149, 534, 67});
        mainGoupNameMid.add(moduleLabel);
        mainGoupNameMid.add(screenName);
        mainGoupNameMid.add(backButtonIcon);
        IScreenAreaContainerGuide screenNameArea = widgetFactory.createScreenAreaContainer();
        screenNameArea.setBoundsByGuide(0, 0, 1020, 62);
        screenNameArea.setCoordinateSets(new int[]{3, 0, 0, 1020, 62, 0, 0, 432, 62});
        screenNameArea.add(mainGoupNameMid);
        IFocusCursorGuide focusCursor = widgetFactory.createFocusCursor();
        IMenuCombiGuide menu = widgetFactory.createMenuCombi();
        menu.setBoundsByGuide(523, 216, 876, 367);
        menu.setCoordinateSets(new int[]{3, 523, 216, 876, 367, 703, 216, 516, 367});
        menu.setItemsGap(7);
        menu.add(focusCursor, 1);
        int rows = 0;
        String left = "";
        String not = "";
        /* the phone's map in the cockpit: the model of the row in the menu above */
        try {
            menu.add(checkboxRow(widgetFactory, MODEL_ID, text(ModTexts.MAP), false));
            ++rows;
        } catch (Throwable t) {
            left = left + " [" + LABEL + ": " + t + "]";
        }
        /* the box: a line, a heading that the cursor skips, four radio rows, a line */
        if (ModSettings.rowShown(ModSettings.TURN_BOX)) {
            try {
                menu.add(lineRow(widgetFactory));
                menu.add(headingRow(widgetFactory, text(ModTexts.BOX_HEADING)));
            } catch (Throwable t) {
                left = left + " [heading " + ModTexts.english(ModSettings.TURN_BOX) + ": " + t + "]";
            }
            for (int i = 0; i < BOX_MODE_ORDER.length; ++i) {
                int mode = BOX_MODE_ORDER[i];
                try {
                    menu.add(radioRow(widgetFactory, BOX_MODE_ID, BOX_MODE_WIDGET + mode, text(BOX_MODE_TEXTS[mode])));
                    ++rows;
                } catch (Throwable t) {
                    left = left + " [" + ModTexts.english(BOX_MODE_TEXTS[mode]) + ": " + t + "]";
                }
            }
            try {
                menu.add(lineRow(widgetFactory));
            } catch (Throwable t) {
                left = left + " [line: " + t + "]";
            }
        } else {
            not = not + " " + ModSettings.TURN_BOX;
        }
        for (int i = 0; i < SETTING_KEYS.length; ++i) {
            if (!ModSettings.rowShown(SETTING_KEYS[i])) {
                not = not + " " + SETTING_KEYS[i];
                continue;
            }
            try {
                menu.add(checkboxRow(widgetFactory, SETTING_FIRST_ID + i, text(SETTING_KEYS[i]), false));
                ++rows;
            } catch (Throwable t) {
                left = left + " [" + ModTexts.english(SETTING_KEYS[i]) + ": " + t + "]";
            }
            if (ModSettings.ANIMATION.equals(SETTING_KEYS[i])) {
                /* from how far before the turn: a line, a heading that the cursor skips, four radio rows, a line */
                try {
                    menu.add(lineRow(widgetFactory));
                    menu.add(headingRow(widgetFactory, text(ModTexts.DISTANCE_HEADING)));
                } catch (Throwable t) {
                    left = left + " [heading " + ModTexts.english(ModTexts.DISTANCE_HEADING) + ": " + t + "]";
                }
                int[] metres = ModSettings.distances();
                for (int j = 0; j < metres.length; ++j) {
                    try {
                        menu.add(radioRow(widgetFactory, DISTANCE_ID, DISTANCE_WIDGET + j, ModTexts.metres(metres[j], language())));
                        ++rows;
                    } catch (Throwable t) {
                        left = left + " [" + metres[j] + " m: " + t + "]";
                    }
                }
                try {
                    menu.add(lineRow(widgetFactory));
                } catch (Throwable t) {
                    left = left + " [line: " + t + "]";
                }
            }
        }
        if (not.length() > 0) {
            CarPlayMapSetting.log("Smartphone Cockpit menu: not installed on this car, no row:" + not);
        }
        CarPlayMapSetting.log("Smartphone Cockpit menu: " + rows + " rows" + (left.length() > 0 ? ", left out:" + left : ""));
        IScreenAreaContainerGuide mainArea = widgetFactory.createScreenMainAreaContainer();
        mainArea.setBoundsByGuide(0, 0, 1920, 720);
        mainArea.add(menu);
        IScreenGuide screen = widgetFactory.createScreen(subScreen, screenFactory, terminalID);
        screen.setFonts(FontFactory.getFonts(0));
        screen.setColorIndices(new int[]{7, 0, 4, 2, 0});
        screen.setColorPalettes(PALETTES);
        screen.add(screenNameArea, 3);
        screen.add(mainArea, 1);
        return (Screen) screen;
    }

    /* A thin line between two groups, as the navigation menu has it above "stop guidance" (its first of two rows). */
    private static IMenuItemGuide lineRow(IWidgetFactoryGuide widgetFactory) {
        ILabelGuide empty = widgetFactory.createLabel();
        ILabelMenuItemConfigGuide config = widgetFactory.createLabelMenuItemConfig();
        config.add(empty);
        IMenuItemGuide line = widgetFactory.createMenuItem(config);
        line.setBoundsByGuide(0, 0, -1, 1);
        line.setEnabledByGuide(false);
        line.setInfoLineEnabled(false);
        line.setSeparatingLineType(1);
        line.setSkippedByCursor(true);
        return line;
    }

    /* A row of text the cursor skips, as Audi's "no favourites stored" row (nAV_FPK_FAVORITES). */
    private static IMenuItemGuide headingRow(IWidgetFactoryGuide widgetFactory, String text) {
        ILabelGuide label = widgetFactory.createLabel();
        label.setText(text);
        label.setMaxLines(1);
        ILabelMenuItemConfigGuide config = widgetFactory.createLabelMenuItemConfig();
        config.add(label);
        IMenuItemGuide heading = widgetFactory.createMenuItem(config);
        heading.setSkippedByCursor(true);
        return heading;
    }

    /* A row with a radio button: chosen while the model's value is its widget id. */
    private static IMenuItemGuide radioRow(IWidgetFactoryGuide widgetFactory, int modelID, int widgetID, String text) {
        ILabelGuide label = widgetFactory.createLabel();
        label.setText(text);
        IRadioButtonGuide radio = widgetFactory.createRadioButton();
        radio.setModelID(modelID);
        radio.setWidgetId(widgetID);
        IRadioButtonMenuItemConfigGuide config = widgetFactory.createRadioButtonMenuItemConfig();
        config.add(label);
        config.add(radio);
        IMenuItemGuide item = widgetFactory.createMenuItem(config);
        item.setModelID(modelID);
        item.setWidgetId(widgetID);
        return item;
    }

    /* A row with a checkbox on a ChoiceModel (1 = checked); with the icon it is built like the rows of the menu above. */
    private static IMenuItemGuide checkboxRow(IWidgetFactoryGuide widgetFactory, int modelID, String text, boolean icon) {
        ICheckboxMenuItemConfigGuide config = widgetFactory.createCheckboxMenuItemConfig();
        if (icon) {
            IIconGuide rowIcon = widgetFactory.createIcon();
            rowIcon.setBitmaps(new int[]{4000005});
            rowIcon.setBoundsByGuide(0, 0, 40, 40);
            rowIcon.setCoordinateSets(new int[]{1, 0, 0, 40, 40, 0, 0, 40, 40});
            rowIcon.setIntegerContentInterpretation(IIconGuide.INTEGER_AS_BITMAP_INDEX);
            config.add(rowIcon);
        }
        ILabelGuide label = widgetFactory.createLabel();
        label.setText(text);
        ICheckboxGuide checkbox = widgetFactory.createCheckbox();
        checkbox.setModelID(modelID);
        config.add(label);
        config.add(checkbox);
        IMenuItemGuide item = widgetFactory.createMenuItem(config);
        item.setModelID(modelID);
        return item;
    }

    /* the colour palettes of Audi's cockpit navigation screens */
    private static final int[][] PALETTES = new int[][]{{-1, 255, -1, -1, 0x666666FF, -286331137, -1751672833, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -1526331649, -1550414337, 0x666666FF, -277975297, -1644166913, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -88398337, -35146753, 0x666666FF, -1005057, -373003009, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, 278507007, 2093470463, 0x666666FF, -1863122945, 1421856255, 0, -88398337, 278507007, -2085221633, -1526331649}, {-1, 255, -2085221633, -1042643713, 0x666666FF, -721771009, -2137105665, 0, -88398337, 278507007, -2085221633, -1526331649}};

}
