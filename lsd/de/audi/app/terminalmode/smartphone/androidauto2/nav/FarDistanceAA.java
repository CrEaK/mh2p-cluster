/*
 * FarDistanceAA - Android Auto's distance to the next turn from 20 km on.
 * Copyright (c) 2026 CrEaK (https://github.com/CrEaK). GPL-3.0-or-later.
 *
 * The shipped AndroidAutoClusterIntegration (release JAR, not built here) sends
 * no distance to CombiBAPServiceNavi while the next turn is 20 km or more away
 * ("BAP_DISTANCE: >20km ... skipping display"). The box and the head-up display
 * then show the arrow without a number. AndroidAuto2Subsystem constructs this
 * subclass instead: every distance goes to the integration unchanged, and when
 * it sent nothing for it, HudTurnFeed.farDistance() shows it in whole
 * kilometres (BAP stays as it was). Java 1.4 source level.
 */
package de.audi.app.terminalmode.smartphone.androidauto2.nav;

import de.audi.app.car.adi.legacy.sportchrono.StorageMountHandler;

public class FarDistanceAA extends AndroidAutoClusterIntegration {

    public FarDistanceAA(StorageMountHandler storageMountHandler) {
        super(storageMountHandler);
    }

    public void updateNavigationNextTurnDistance(int distance, int timeToTurn, int validFlag) {
        int calls = HudTurnFeed.distanceCalls();
        super.updateNavigationNextTurnDistance(distance, timeToTurn, validFlag);
        try {
            HudTurnFeed.farDistance("AndroidAuto", distance, calls);
        } catch (Throwable t) {
        }
    }
}
