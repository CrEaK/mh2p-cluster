/*
 * Audi's FavoritesAvailableChoiceHandler (P2711, the same in P2873), rebuilt from the decompiled class.
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4b (fav1): while a CarPlay
 * favourites list is set (nav/CarPlayFavorites) FAVORITES_AVAILABLE (301306) is 1 ("address-book
 * favourites available"), so the cockpit menu's "Favoriten" entry is not greyed out and the
 * favourites screen is not the "not available" one. Otherwise Audi's value, from Audi's favourites
 * state, which is kept throughout.
 * The rest is unchanged.
 */
package de.audi.app.phone.revo.favorite.presentation;

import de.audi.app.phone.common.osgi.ITelServiceReference;
import de.audi.app.phone.common.osgi.ITelServiceTrackerListener;
import de.audi.app.phone.presentation.api.favorite.Favorites;
import de.audi.app.phone.presentation.api.favorite.FavoritesState;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.terminal.AbstractTelRevoTerminalComponent;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayFavorites;
import de.audi.atip.hmi.modelaccess.ChoiceModelApp;
import de.audi.atip.log.LogChannel;
import de.audi.atip.utils.generics.Consumer;
import de.audi.atip.utils.reactive.observables.Subscription;
import de.audi.phone.enumeration.CustomValueEnum;
import de.audi.phone.observable.SubscriptionContainer;

public class FavoritesAvailableChoiceHandler
extends AbstractTelRevoTerminalComponent {
    private final LogChannel log;
    private final ChoiceModelApp favoritesAvailableChoice;
    private final SubscriptionContainer subscriptions;
    private FavoritesState favoritesState = FavoritesState.UNDETERMINED;
    /** fav1: a CarPlay favourites list is shown (Audi's thread only). */
    private boolean carplay;
    /** fav1: the value last written, -1 before the first. */
    private int written = -1;

    public FavoritesAvailableChoiceHandler(ITelRevoApplication application, int terminalID) {
        super(application, terminalID);
        this.log = this.getLogChannel("App.Phone.Revo.Main");
        this.favoritesAvailableChoice = this.getChoiceModel(301306, terminalID);
        this.subscriptions = new SubscriptionContainer();
    }

    public void initInternal() {
    }

    public void deinitInternal() {
    }

    public void initExternal() {
        this.trackFavoritesService();
        this.listenToCarPlay();
    }

    public void deinitExternal() {
        this.subscriptions.cancelAndRemoveAll();
    }

    private void trackFavoritesService() {
        this.trackService("de.audi.app.phone.presentation.api.favorite.Favorites", new ITelServiceTrackerListener(){

            public void serviceRemoved(ITelServiceReference reference, Object service) {
                FavoritesAvailableChoiceHandler.this.clearFavoritesService();
            }

            public boolean serviceAdded(ITelServiceReference reference, Object service) {
                if (service instanceof Favorites) {
                    FavoritesAvailableChoiceHandler.this.setFavoritesService((Favorites)service);
                    return true;
                }
                return false;
            }
        });
    }

    private void setFavoritesService(final Favorites favoritesService) {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                FavoritesAvailableChoiceHandler.this.log.log(1000000, "[FavoritesAvailableChoiceHandler#setFavoritesService]");
                Subscription subscription = favoritesService.state().subscribe(new Consumer(){

                    public void accept(Object data) {
                        FavoritesAvailableChoiceHandler.this.setFavoritesState((FavoritesState)data);
                    }
                });
                FavoritesAvailableChoiceHandler.this.subscriptions.add(subscription);
            }
        });
    }

    private void clearFavoritesService() {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                FavoritesAvailableChoiceHandler.this.log.log(1000000, "[FavoritesAvailableChoiceHandler#clearFavoritesService]");
                FavoritesAvailableChoiceHandler.this.subscriptions.cancelAndRemoveAll();
            }
        });
    }

    /** fav1: every change of the CarPlay favourites is taken over in Audi's phone thread. */
    private void listenToCarPlay() {
        try {
            CarPlayFavorites.addListener(new Runnable(){

                public void run() {
                    FavoritesAvailableChoiceHandler.this.enqueueInternalJob(new Runnable(){

                        public void run() {
                            FavoritesAvailableChoiceHandler.this.carPlayChanged();
                        }
                    });
                }
            });
        } catch (Throwable t) {
            this.log.log(100000, "[FavoritesAvailableChoiceHandler#listenToCarPlay] %1", (Object)t.toString());
        }
    }

    private void carPlayChanged() {
        boolean now = CarPlayFavorites.shown() != null;
        if (now != this.carplay) {
            this.carplay = now;
            this.apply();
        }
    }

    private ChoiceModelApp getFavoritesAvailableChoice() {
        return this.favoritesAvailableChoice;
    }

    private void setFavoritesState(final FavoritesState favoritesState) {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                if (FavoritesAvailableChoiceHandler.this.favoritesState != favoritesState) {
                    FavoritesAvailableChoiceHandler.this.favoritesState = favoritesState;
                    FavoritesAvailableChoiceHandler.this.log.log(1000000, "[FavoritesAvailableChoiceHandler#setFavoritesState] favoritesState = %1", (Object)favoritesState);
                    FavoritesAvailableChoiceHandler.this.apply();
                }
            }
        });
    }

    /** fav1: Audi's value, or "available" while the CarPlay list is shown. */
    private void apply() {
        int audi = FavoritesAvailableChoiceHandler.toFavoritesAvailability(this.favoritesState).value();
        int value = this.carplay ? FavoritesAvailability.ADB_FAVORITES_AVAILABLE.value() : audi;
        if (value != this.written) {
            if (this.carplay || this.written >= 0) {
                this.note("favorites: available (301306) " + value + (this.carplay ? " for the carplay list, audi's is " + audi : ", audi's"));
            }
            this.written = value;
            this.getFavoritesAvailableChoice().setValue(value);
        }
    }

    private static FavoritesAvailability toFavoritesAvailability(FavoritesState favoritesState) {
        FavoritesAvailability favoriteAvailability = favoritesState == FavoritesState.ADB ? FavoritesAvailability.ADB_FAVORITES_AVAILABLE : (favoritesState == FavoritesState.PBAP ? FavoritesAvailability.PBAP_FAVORITES_AVAILABLE : FavoritesAvailability.UNDETERMINED);
        return favoriteAvailability;
    }

    private void note(String line) {
        try {
            de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }

    private static final class FavoritesAvailability
    extends CustomValueEnum {
        private static final long serialVersionUID = 1L;
        public static final FavoritesAvailability UNDETERMINED = new FavoritesAvailability(0, "UNDETERMINED");
        public static final FavoritesAvailability ADB_FAVORITES_AVAILABLE = new FavoritesAvailability(1, "ADB_FAVORITES_AVAILABLE");
        public static final FavoritesAvailability PBAP_FAVORITES_AVAILABLE = new FavoritesAvailability(2, "PBAP_FAVORITES_AVAILABLE");

        private FavoritesAvailability(int value, String name) {
            super(value, name);
        }
    }
}
