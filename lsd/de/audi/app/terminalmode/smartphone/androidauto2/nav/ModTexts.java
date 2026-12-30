/*
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK)
 *
 * Licensed under CC BY-NC-SA 4.0
 * https://creativecommons.org/licenses/by-nc-sa/4.0/
 * NOT FOR COMMERCIAL USE
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

/**
 * The texts the mod shows in the cockpit menu, in the languages it has them
 * in. Audi's own text tables are not touched: the menu sets these directly
 * (ILabelGuide.setText), picked by the MMI's language when a screen is built
 * (de.audi.tghu.combinavi.hmi.CarPlayMapMenu). The HMI drops its built
 * screens when the language changes (AbstractHMITerminalImpl.languageChanged
 * clears the screen cache), so the next time the menu opens it is built in
 * the new language.
 *
 * A language is told by the code Audi's HMI uses for its own tables
 * (Language.getHmiCode(), "de_DE", "en_GB", ...): the part before the
 * underscore picks the column. A language without a column, and a text
 * without an entry in its column, get English. Log lines always use English.
 *
 * To add a language: one more column in LANGUAGES and in every row of TABLE.
 * How much fits into a row: the menu is 876 px wide in the view with the
 * large map and 516 px in the one with the large gauges, at a 27 px font.
 * In the narrow view a row with a checkbox or radio button shows about 19
 * characters and cuts the rest with "..." (seen in the A6 on 2026-12-08:
 * "Nur in anderen Tabs" fits, 30 characters do not), a heading a little
 * more; in the wide view about 35 (the A6 on 2026-12-13 cut "Kein Audi-Hinweis,
 * auch nicht in anderen Reitern" after "auch nicht in ander"). A text up to
 * about 30 characters is all right where its first 17 or so already tell it
 * from the other rows: whole in the wide view, cut in the narrow one. The
 * four choices for the turn hints say who shows the turn (the phone, Audi),
 * because a driver knows those two and not "the box". Three of them differ
 * only in what the tab with the phone's map shows, which the heading says
 * ("Route Info on Map", then "Phone Only", "Phone and Audi", "Audi Only");
 * the fourth takes Audi's box out of every tab ("Audi Hint Off Everywhere").
 * These names are the owner's choice of 2026-12-13, after a tester (S6,
 * P2873) proposed "Nur Handy", "Nur Audi", "Audi und Handy" under
 * "Routeninfos im Reiter Karte"; before that "Map: Phone", "Map: Phone +
 * Audi", "Map: Audi" and "No Audi Hint" under "Turn Hints" (2026-12-09).
 * Letters outside ASCII
 * are written as unicode escapes, so the source's encoding does not matter.
 * The Chinese column is fantao888's (issue 23): simplified characters, also
 * for a code of Taiwan or Hong Kong.
 *
 * Java 1.4 source level. Never throws. No class of the HMI is used here.
 */
public final class ModTexts {

    /** The row that opens the submenu, and the submenu's title. */
    public static final String MENU = "menu";
    /** The "Smartphone Map" checkbox. */
    public static final String MAP = "smartphone_map";
    /** The "Turn Box on Map" checkbox (in the navigation menu, only where the submenu is off). */
    public static final String BOX_ON_MAP = "turn_box_on_map";
    /** The heading above the four choices for who shows the turn (the phone, Audi's box), and the choices. */
    public static final String BOX_HEADING = "turn_box_heading";
    public static final String BOX_OFF = "turn_box_off";
    public static final String BOX_TABS = "turn_box_tabs";
    public static final String BOX_ALL = "turn_box_all";
    public static final String BOX_BOTH = "turn_box_both";
    /** The heading above the distances the turn animation starts from (ModSettings.distances()). */
    public static final String DISTANCE_HEADING = "turn_animation_from";
    /* the other rows go by their key in ModSettings */

    /* the first part of Audi's language code, per column of TABLE (column 0 is the key) */
    private static final String[] LANGUAGES = { "en", "de", "zh" };

    private static final String[][] TABLE = {
        { MENU, "Smartphone Cockpit", "Smartphone Cockpit", "\u667a\u80fd\u624b\u673a\u5ea7\u8231" },
        { MAP, "Smartphone Map", "Smartphone-Karte", "\u667a\u80fd\u624b\u673a\u5730\u56fe" },
        { ModSettings.TURN_BOX, "Turn Box", "Abbiegehinweis", "\u8f6c\u5411\u63d0\u793a\u6846" },
        { BOX_ON_MAP, "Turn Box on Map", "Hinweis auf Karte", "\u5730\u56fe\u663e\u793a\u63d0\u793a\u6846" },
        { BOX_HEADING, "Route Info on Map", "Routeninfos auf Karte", "\u5730\u56fe\u8def\u7ebf\u4fe1\u606f" },
        { BOX_OFF, "Audi Hint Off Everywhere", "Audi-Hinweis \u00fcberall aus", "\u5168\u90e8\u5173\u95ed\u5965\u8fea\u63d0\u793a" },
        { BOX_TABS, "Phone Only", "Nur Handy", "\u4ec5\u624b\u673a" },
        { BOX_ALL, "Audi Only", "Nur Audi", "\u4ec5\u5965\u8fea" },
        { BOX_BOTH, "Phone and Audi", "Handy und Audi", "\u624b\u673a\u548c\u5965\u8fea" },
        { ModSettings.FLAG, "Destination Flag", "Zielflagge", "\u76ee\u7684\u5730\u65d7\u5e1c" },
        { ModSettings.ANIMATION, "Turn Animation", "Abbiege-Animation", "\u8f6c\u5f2f\u52a8\u753b" },
        { DISTANCE_HEADING, "Turn Animation From", "Abbiege-Animation ab", "\u8f6c\u5f2f\u52a8\u753b\u8ddd\u79bb" },
        { ModSettings.AUTO_CAMERA, "Auto Park Camera", "Parkkamera auto", "\u81ea\u52a8\u6cca\u8f66\u6444\u50cf\u5934" },
    };

    private ModTexts() {
    }

    /** The English text of a key, for log lines; the key itself when there is none. */
    public static String english(String key) {
        return text(key, null);
    }

    /** The text of a key in the language of an HMI code such as "de_DE"; English when the mod has none. */
    public static String text(String key, String hmiCode) {
        try {
            int column = column(hmiCode);
            for (int i = 0; i < TABLE.length; ++i) {
                if (TABLE[i][0].equals(key)) {
                    String[] row = TABLE[i];
                    if (column < row.length && row[column] != null && row[column].length() > 0) {
                        return row[column];
                    }
                    return row[1];
                }
            }
        } catch (Throwable t) {
        }
        return key;
    }

    /** A distance row of the menu: "300 m". */
    public static String metres(int m, String hmiCode) {
        return m + ("zh".equals(language(hmiCode)) ? " \u7c73" : " m");
    }

    /** The name of the language the texts come in for this code: "en" unless the mod has the language. */
    public static String language(String hmiCode) {
        try {
            return LANGUAGES[column(hmiCode) - 1];
        } catch (Throwable t) {
            return LANGUAGES[0];
        }
    }

    /* the column of TABLE for a code: 1 (English) for null, an unknown language or a broken code */
    private static int column(String hmiCode) {
        if (hmiCode == null) {
            return 1;
        }
        String lang = hmiCode.trim().toLowerCase();
        int cut = lang.indexOf('_');
        if (cut < 0) {
            cut = lang.indexOf('-');
        }
        if (cut >= 0) {
            lang = lang.substring(0, cut);
        }
        for (int i = 0; i < LANGUAGES.length; ++i) {
            if (LANGUAGES[i].equals(lang)) {
                return i + 1;
            }
        }
        return 1;
    }
}
