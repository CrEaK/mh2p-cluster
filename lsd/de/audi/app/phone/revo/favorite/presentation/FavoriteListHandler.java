/*
 * Audi's FavoriteListHandler (P2711, the same in P2873), rebuilt from the decompiled class.
 * Changed for CarPlay calls in the cockpit (CrEaK, GPL-3.0-or-later), stage 4b (fav1): while a CarPlay
 * list is set (nav/CarPlayFavorites) the favourites list (model 301303, the MMI's and the cockpit's
 * favourites screen) shows the iPhone's favourites instead of the car's address-book favourites;
 * Audi's list is kept and comes back when CarPlay ends. Selecting one dials it (Audi's
 * GeneralFavoriteSelectionHandler -> DialHandler.dialNumberFromDBEntry, which goes through CarPlay);
 * "details" of a CarPlay favourite dials as well, because the details look the entry up in the car's
 * address book. While the CarPlay list is shown there is no edit mode and nothing can be checked, so
 * deleting cannot reach the address book with the CarPlay favourites' ids.
 * The rest is unchanged.
 */
package de.audi.app.phone.revo.favorite.presentation;

import de.audi.app.phone.common.ITelComponent;
import de.audi.app.phone.common.osgi.ITelServiceReference;
import de.audi.app.phone.common.osgi.ITelServiceTrackerListener;
import de.audi.app.phone.presentation.api.favorite.Favorite;
import de.audi.app.phone.presentation.api.favorite.Favorites;
import de.audi.app.phone.presentation.api.favorite.NumberType;
import de.audi.app.phone.revo.ITelRevoApplication;
import de.audi.app.phone.revo.favorite.BasicFavorite;
import de.audi.app.phone.revo.list.EditModeList;
import de.audi.app.phone.revo.list.ItemCheckState;
import de.audi.app.phone.revo.model.AbstractTelRevoTerminalBaseListListener;
import de.audi.app.phone.revo.terminal.AbstractTelRevoTerminalComponent;
import de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayFavorites;
import de.audi.atip.hmi.model.list.BaseListModelApp;
import de.audi.atip.hmi.model.list.EvoListRow;
import de.audi.atip.hmi.modelaccess.ResourceLocatorModelApp;
import de.audi.atip.log.LogChannel;
import de.audi.atip.utils.generics.Consumer;
import de.audi.atip.utils.generics.GIterator;
import de.audi.atip.utils.generics.GList;
import de.audi.atip.utils.generics.GListWrapper;
import de.audi.atip.utils.reactive.observables.Observable;
import de.audi.atip.utils.reactive.observables.Subscription;
import de.audi.atip.utils.reactive.properties.Property;
import de.audi.phone.observable.SubscriptionContainer;
import de.audi.phone.resourcelocator.ResourceLocators;
import de.esolutions.fw.util.commons.Converter;
import java.util.ArrayList;

public class FavoriteListHandler
extends AbstractTelRevoTerminalComponent
implements EditModeList {
    private final LogChannel log = this.getLogChannel("App.Phone.Revo.Main");
    private final BaseListModelApp favoriteList;
    private final ResourceLocatorModelApp focusedFavoriteResourceLocator;
    private final GList favoriteListData;
    private final Property editModeActivation;
    private final Property itemCheckState;
    private final GList checkedItems;
    private final FavoriteSelectionHandler favoriteSelectionHandler;
    private final SubscriptionContainer subscriptions;
    private final AbstractTelRevoTerminalComponent[] subComponents;
    /** fav1: Audi's own favourites, kept while the CarPlay list is shown. */
    private final GList audiFavorites;
    /** fav1: the CarPlay favourites shown, or null (Audi's thread only). */
    private CarPlayFavorites.Pick[] carplayShown;

    public FavoriteListHandler(ITelRevoApplication application, int terminalID, FavoriteSelectionHandler favoriteSelectionHandler) {
        super(application, terminalID);
        this.favoriteList = this.getBaseListModel(301303, terminalID);
        this.focusedFavoriteResourceLocator = this.getResourceLocatorModelApp(301378, terminalID);
        this.favoriteListData = new GListWrapper(new ArrayList());
        this.editModeActivation = application.getPropertyFactory().createProperty("FavoriteListHandler#editModeActivation", new Boolean(false));
        this.itemCheckState = application.getPropertyFactory().createProperty("FavoriteListHandler#itemCheckState", ItemCheckState.NONE_CHECKED);
        this.checkedItems = new GListWrapper(new ArrayList());
        this.favoriteSelectionHandler = favoriteSelectionHandler;
        this.subscriptions = new SubscriptionContainer();
        this.subComponents = new AbstractTelRevoTerminalComponent[]{new FavoriteListListener(application, this.favoriteList.getID(), terminalID)};
        this.audiFavorites = new GListWrapper(new ArrayList());
    }

    public ITelComponent[] getSubComponents() {
        return this.getSubTerminalComponents();
    }

    protected AbstractTelRevoTerminalComponent[] getSubTerminalComponents() {
        return this.subComponents;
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
                FavoriteListHandler.this.clearFavoritesService();
            }

            public boolean serviceAdded(ITelServiceReference reference, Object service) {
                if (service instanceof Favorites) {
                    FavoriteListHandler.this.setFavoritesService((Favorites)service);
                    return true;
                }
                return false;
            }
        });
    }

    private void setFavoritesService(final Favorites favoritesService) {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                FavoriteListHandler.this.log.log(1000000, "[FavoriteListHandler#setFavoritesService]");
                Subscription subscription = favoritesService.list().ensureThread(FavoriteListHandler.this.getInternalDispatcher()).subscribe(new Consumer(){

                    public void accept(Object favorites) {
                        FavoriteListHandler.this.updateFavorites((GList)favorites);
                    }
                });
                FavoriteListHandler.this.subscriptions.add(subscription);
            }
        });
    }

    private void clearFavoritesService() {
        this.enqueueInternalJob(new Runnable(){

            public void run() {
                FavoriteListHandler.this.log.log(1000000, "[FavoriteListHandler#clearFavoritesService]");
                FavoriteListHandler.this.subscriptions.cancelAndRemoveAll();
            }
        });
    }

    /** fav1: every change of the CarPlay favourites is taken over in Audi's phone thread. */
    private void listenToCarPlay() {
        try {
            CarPlayFavorites.addListener(new Runnable(){

                public void run() {
                    FavoriteListHandler.this.enqueueInternalJob(new Runnable(){

                        public void run() {
                            FavoriteListHandler.this.carPlayChanged();
                        }
                    });
                }
            });
            this.carPlayChanged();
        } catch (Throwable t) {
            this.log.log(100000, "[FavoriteListHandler#listenToCarPlay] %1", (Object)t.toString());
        }
    }

    private BaseListModelApp getFavoriteList() {
        return this.favoriteList;
    }

    private GList getFavoriteListData() {
        return this.favoriteListData;
    }

    private void updateFavorites(GList favorites) {
        this.log.log(1000000, "[FavoriteListHandler#updateFavorites] favorites = %1", (Object)Converter.array2String(favorites.toArray()));
        this.audiFavorites.clear();
        this.audiFavorites.addAll(favorites);
        if (this.carplayShown == null) {
            this.show(this.audiFavorites);
        }
    }

    /** fav1: the CarPlay list, or Audi's again. */
    private void carPlayChanged() {
        CarPlayFavorites.Pick[] picks = CarPlayFavorites.shown();
        if (picks == this.carplayShown) {
            return;
        }
        this.carplayShown = picks;
        if (picks == null) {
            this.note("favorites: list " + this.terminalName() + " shows audi's " + this.audiFavorites.size() + " again");
            this.show(this.audiFavorites);
            return;
        }
        GList carplay = new GListWrapper(new ArrayList());
        for (int i = 0; i < picks.length; i++) {
            carplay.add(new BasicFavorite(picks[i].id, picks[i].name, picks[i].number, FavoriteListHandler.numberType(picks[i].numberType),
                    0, 1, ResourceLocators.HMI_RESOURCE_LOCATOR_NONE));
        }
        this.setEditModeActivation(false);
        this.note("favorites: list " + this.terminalName() + " shows " + picks.length + " from carplay (audi's " + this.audiFavorites.size() + " kept)");
        this.show(carplay);
    }

    /** Audi's updateFavorites, for whichever list is shown. */
    private void show(GList favorites) {
        this.favoriteListData.clear();
        this.favoriteListData.addAll(favorites);
        this.checkedItems.retainAll(favorites);
        this.refresh();
        if (this.favoriteListData.isEmpty()) {
            this.setEditModeActivation(false);
        }
    }

    private static NumberType numberType(int t) {
        switch (t) {
            case CarPlayFavorites.TYPE_BUSINESS:
                return NumberType.BUSINESS;
            case CarPlayFavorites.TYPE_FAX:
                return NumberType.FAX;
            case CarPlayFavorites.TYPE_LANDLINE:
                return NumberType.LANDLINE;
            case CarPlayFavorites.TYPE_MOBILE:
                return NumberType.MOBILE;
            case CarPlayFavorites.TYPE_PRIVATE:
                return NumberType.PRIVATE;
            default:
                return NumberType.UNKNOWN;
        }
    }

    private void refresh() {
        this.log.log(100000000, "[FavoriteListHandler#refresh]");
        this.refreshListModel();
        this.recomputeItemCheckedState();
    }

    private void refreshListModel() {
        this.log.log(100000000, "[FavoriteListHandler#refreshListModel]");
        boolean isEditModeEnabled = ((Boolean)this.editModeActivation.get()).booleanValue();
        BaseListModelApp listModel = this.getFavoriteList();
        BaseListModelApp listModelCopy = listModel.getCopy();
        listModelCopy.removeAll();
        GIterator i = this.favoriteListData.iterator();
        while (i.hasNext()) {
            Favorite favorite = (Favorite)i.next();
            boolean checkListRow = this.checkedItems.contains(favorite);
            FavoriteListRow favoriteListRow = new FavoriteListRow(favorite, isEditModeEnabled, checkListRow);
            listModelCopy.append(favoriteListRow);
        }
        this.setEditModeActivation(isEditModeEnabled && !this.getFavoriteListData().isEmpty());
        listModel.update(listModelCopy);
    }

    public Observable editModeActivation() {
        return this.editModeActivation.distinctUntilChanged();
    }

    public void setEditModeActivation(boolean enableEditMode) {
        if (enableEditMode && this.carplayShown != null) {
            // fav1: the CarPlay favourites are not the car's; editing would delete address-book entries
            this.note("favorites: edit mode refused while the carplay list is shown");
            return;
        }
        if (((Boolean)this.editModeActivation.get()).booleanValue() != enableEditMode) {
            this.log.log(1000000, "[FavoriteListHandler#setEditModeActivation] enableEditMode = %1", enableEditMode);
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
        GListWrapper checkedItemsCopy = new GListWrapper(new ArrayList(this.checkedItems.size()));
        if (this.carplayShown == null) {
            checkedItemsCopy.addAll(this.checkedItems);
        }
        return checkedItemsCopy;
    }

    public void checkAllItems() {
        this.log.log(1000000, "[FavoriteListHandler#checkAllItems]");
        if (this.carplayShown != null) {
            return;
        }
        this.checkedItems.clear();
        this.checkedItems.addAll(this.favoriteListData);
        this.refresh();
    }

    public void uncheckAllItems() {
        this.log.log(1000000, "[FavoriteListHandler#uncheckAllItems]");
        this.checkedItems.clear();
        this.refresh();
    }

    private void recomputeItemCheckedState() {
        this.log.log(100000000, "[FavoriteListHandler#recomputeItemCheckedState]");
        ItemCheckState itemCheckStateValue = this.checkedItems.isEmpty() ? ItemCheckState.NONE_CHECKED : (this.checkedItems.size() >= this.getFavoriteListData().size() ? ItemCheckState.ALL_CHECKED : ItemCheckState.SOME_CHECKED);
        this.setItemCheckedState(itemCheckStateValue);
    }

    private void setItemCheckedState(ItemCheckState itemCheckState) {
        if (this.itemCheckState.get() != itemCheckState) {
            this.log.log(1000000, "[FavoriteListHandler#setItemCheckedState] itemCheckState = %1", (Object)itemCheckState);
            this.itemCheckState.set("", itemCheckState);
        }
    }

    private void favoriteListRowSelected(EvoListRow listRow, int col, int terminalId) {
        this.log.log(1000000, "[FavoriteListHandler#favoriteListRowSelected] listRow = %1, col = %2, terminalId = %3", (Object)listRow, (long)col, (long)terminalId);
        FavoriteListRow favoriteListRow = (FavoriteListRow)listRow;
        Favorite favorite = favoriteListRow.getFavorite();
        if (this.carplayShown != null) {
            // fav1: always a call; details and check boxes belong to the car's address book
            this.note("favorites: carplay favourite selected in " + (terminalId == 1 ? "the cockpit" : "terminal " + terminalId)
                    + " (column " + col + "), dialling");
            this.executeFavoriteAction(favorite, FavoriteSelectionHandler.FavoriteAction.CALL, terminalId);
            return;
        }
        if (this.wasCheckBoxWidgetSelected(col)) {
            this.toggleCheckBox(favorite);
        } else {
            FavoriteSelectionHandler.FavoriteAction favoriteAction = this.wasShowDetailsWidgetSelected(col) ? FavoriteSelectionHandler.FavoriteAction.SHOW_DETAILS : FavoriteSelectionHandler.FavoriteAction.CALL;
            this.executeFavoriteAction(favorite, favoriteAction, terminalId);
        }
    }

    private void favoriteListRowFocused(EvoListRow listRow, int col, int terminalId) {
        this.log.log(1000000, "[FavoriteListHandler#favoriteListRowFocused] listRow = %1, col = %2, terminalId = %3", (Object)listRow, (long)col, (long)terminalId);
        FavoriteListRow favoriteListRow = (FavoriteListRow)listRow;
        Favorite favorite = favoriteListRow.getFavorite();
        this.focusedFavoriteResourceLocator.setResourceLocator(favorite.getContactPicture());
    }

    private void toggleCheckBox(Favorite favorite) {
        this.log.log(1000000, "[FavoriteListHandler#toggleCheckBox] favorite = %1");
        if (this.checkedItems.contains(favorite)) {
            this.checkedItems.remove(favorite);
        } else {
            this.checkedItems.add(favorite);
        }
        this.refresh();
    }

    private void executeFavoriteAction(Favorite favorite, FavoriteSelectionHandler.FavoriteAction favoriteAction, int terminalId) {
        this.log.log(100000000, "[FavoriteListHandler#executeFavoriteAction] favorite = %1, favoriteAction = %2", (Object)favorite, (Object)favoriteAction);
        FavoriteSelectionHandler.FireEventData fireEventData = new FavoriteSelectionHandler.FireEventData(this.getFavoriteList(), terminalId);
        this.favoriteSelectionHandler.favoriteSelected(favorite, favoriteAction, fireEventData);
    }

    private boolean wasCheckBoxWidgetSelected(int widgetId) {
        return widgetId == FavoriteListWidgetId.CHECK_BOX.value();
    }

    private boolean wasShowDetailsWidgetSelected(int widgetId) {
        return widgetId == FavoriteListWidgetId.SHOW_DETAILS.value();
    }

    private String terminalName() {
        return "of terminal " + this.getTerminalID();
    }

    private void note(String line) {
        try {
            de.audi.app.terminalmode.smartphone.androidauto2.nav.CarPlayPhoneProbe.note(line);
        } catch (Throwable t) {
        }
    }

    private class FavoriteListListener
    extends AbstractTelRevoTerminalBaseListListener {
        public FavoriteListListener(ITelRevoApplication application, int modelID, int terminalID) {
            super(application, modelID, terminalID);
        }

        public void itemSelected(EvoListRow row, int model, int index, int col, int terminal) {
            FavoriteListHandler.this.log.log(10000000, "[FavoriteListHandler#itemSelected] row = %1, col = %2, terminal = %3", (Object)row, (long)col, (long)terminal);
            FavoriteListHandler.this.favoriteListRowSelected(row, col, terminal);
        }

        public void itemFocused(EvoListRow row, int model, int index, int col, int terminal) {
            FavoriteListHandler.this.log.log(10000000, "[FavoriteListHandler#itemFocused] row = %1, col = %2, terminal = %3", (Object)row, (long)col, (long)terminal);
            FavoriteListHandler.this.favoriteListRowFocused(row, col, terminal);
        }
    }
}
