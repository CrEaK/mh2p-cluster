/*
 * FarDistanceCarPlay - CarPlay's distance to the next turn from 20 km on.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The shipped CarPlayClusterIntegration (release JAR, not built here) returns
 * from updateDistance() without a call to CombiBAPServiceNavi while the next
 * turn is 20 km or more away ("> 20km: out of BAP range"). The box then showed
 * the arrow with a faint blinking "in" and no number while CarPlay said
 * 186 km (tester-02, S6, 2026-12-01). The integration calls updateDistance()
 * on itself (from its state reader), so this override sees every distance:
 * it goes to the integration unchanged, and when the integration sent nothing
 * for it, HudTurnFeed.farDistance() shows it in whole kilometres (BAP stays as
 * it was). In the integration's package because its constructor reads its own
 * package's version. Java 1.4 source level.
 *
 * hudaus2: below 1 km the integration rounds down to 10 m steps (distanceM / 10 * 10, read in the shipped
 * class), so box and head-up display said "0 m" while Apple Maps still said "10 m" (tester-02, S6, P2873,
 * 2026-12-15). Distances up to 994 m go in rounded to the nearest 10 m, so its rounding down keeps them;
 * from 995 m on they go unchanged (the next step would be the kilometre display).
 */
package de.audi.app.terminalmode.smartphone.carplay;

import de.audi.app.terminalmode.smartphone.androidauto2.nav.HudTurnFeed;

public class FarDistanceCarPlay extends CarPlayClusterIntegration {

    public void updateDistance(int distanceM) {
        int calls = HudTurnFeed.distanceCalls();
        super.updateDistance(distanceM >= 0 && distanceM < 995 ? (distanceM + 5) / 10 * 10 : distanceM);
        try {
            HudTurnFeed.farDistance("CarPlay", distanceM, calls);
        } catch (Throwable t) {
        }
    }
}
