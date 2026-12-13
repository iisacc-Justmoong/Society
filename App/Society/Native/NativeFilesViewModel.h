#pragma once
#include "ErrorNotificationQueue.h"
#include <LVUI>
#include <iiGUI>
#include <iiSDKCore>
#include <iiSDKCore/Core/Value/Value.h>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Per-view state; paths are locators and never substituted for resource IDs.
struct NativeFileGridRow final {
    std::string id, path, name, kind, size, icon;
    // A decoded preview supplied by the host for image files; empty otherwise.
    std::shared_ptr<const ii::gui::RasterImage> thumbnail;
    bool hasThumbnail = false;
    friend bool operator==(const NativeFileGridRow &, const NativeFileGridRow &) = default;
};
/// Read-only, provider-supplied detail for the currently selected local file.
struct NativeFileInformationRow final {
    std::string id, label, value;
    friend bool operator==(const NativeFileInformationRow &, const NativeFileInformationRow &) = default;
};
/// A navigation snapshot supplied by the existing storage provider. The view
/// owns no paths or providers; changing selection grants no additional access.
struct NativeStorageSection final {
    std::string id, name, directory, icon;
    bool selected = false;
    friend bool operator==(const NativeStorageSection &, const NativeStorageSection &) = default;
};
/// A presentation snapshot of a Storage ribbon command. The model checks the
/// current snapshot again before dispatch, so stale buttons cannot grant access.
struct NativeStorageRibbonAction final {
    std::string id, label, icon;
    bool enabled = false;
    friend bool operator==(const NativeStorageRibbonAction &, const NativeStorageRibbonAction &) = default;
};
/// One Figma ribbon group; its values and action identities are owned by the model.
struct NativeStorageRibbonGroup final {
    std::string id, label;
    std::vector<NativeStorageRibbonAction> actions;
    bool divider = false;
    friend bool operator==(const NativeStorageRibbonGroup &, const NativeStorageRibbonGroup &) = default;
};
/// Immutable metadata from the SDK model catalog. The catalog validates each
/// opaque locator before it authorizes a file or directory activation.
struct NativeStorageModelCard final {
    std::string id, title, description, footnote, status;
    std::vector<lvui::CardRow> rows;
    bool available = false;
    std::string path;
    friend bool operator==(const NativeStorageModelCard &, const NativeStorageModelCard &) = default;
};
/// SDK-provided category identities are validated before any model mutation.
struct NativeStorageCategory final {
    std::string id, name;
    friend bool operator==(const NativeStorageCategory &,const NativeStorageCategory &)=default;
};
/// Value snapshots of persisted import jobs and their optional detail rows.
struct NativeStorageModelJob final {
    std::string id, summary, detail;
    bool selected=false, canRetry=false;
    friend bool operator==(const NativeStorageModelJob &,const NativeStorageModelJob &)=default;
};
struct NativeStorageModelJobItem final {
    std::string id, label;
    friend bool operator==(const NativeStorageModelJobItem &,const NativeStorageModelJobItem &)=default;
};
/// A provider-supplied navigation item; its label is not an access grant.
struct NativeStorageTarget final {
    std::string id, name, icon, status, peer;
    bool selected = false;
    friend bool operator==(const NativeStorageTarget &, const NativeStorageTarget &) = default;
};
/// A single child of the authenticated device's current directory.
struct NativeStorageRemoteEntry final {
    std::string id, name, icon;
    bool directory=false;
    friend bool operator==(const NativeStorageRemoteEntry &,const NativeStorageRemoteEntry &)=default;
};
struct NativeFilesViewModel final {
    std::shared_ptr<lvui::TableMemory> source;
    ii::core::Observable<std::shared_ptr<lvui::TableController>> controller;
    ii::core::Observable<std::vector<NativeFileGridRow>> gridRows;
    ii::core::Observable<std::int64_t> revision{0};
    ii::core::Observable<std::string> path{"Files"}, status{"Connecting to Society"};
    ii::core::Observable<std::string> activity{""}, errors{""}, renameDraft{""}, folderDraft{""}, moveDraft{""}, removePrompt{""};
    ii::core::Observable<std::string> currentError{""}, errorCountLabel{""}, modelImportStatus{""};
    // Page values appear immediately; optional details require a validated
    // local path and are discarded when the selection or revision changes.
    ii::core::Observable<std::string> inspectorTitle{""}, inspectorKind{""}, inspectorSize{""}, inspectorModified{""}, inspectorPath{""};
    // The original Files inspector uses only the current daemon page; unknown
    // locality and creation time remain unknown rather than being inferred.
    ii::core::Observable<std::string> inspectorIcon{"fileTypestext"}, inspectorLocality{""}, inspectorAvailability{""};
    ii::core::Observable<std::string> inspectorLocation{""}, inspectorDisplaySize{""}, inspectorDisplayKind{""};
    ii::core::Observable<std::string> inspectorCreated{"—"}, inspectorContents{""}, filesSummary{""}, filesLocation{"Society / Files"};
    ii::core::Observable<std::vector<NativeFileInformationRow>> inspectorExtraRows;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> inspectorPreview;
    ii::core::Observable<bool> inspectorHasPreview{false};
    ii::core::Observable<std::string> inspectorFileManagerLabel{"File manager access"};
    ii::core::Observable<bool> inspectorVisible{false}, inspectorSingle{false};
    ii::core::Observable<bool> previewOpen{false};
    ii::core::Observable<double> quickPreviewWidth{520}, quickPreviewImageWidth{472}, quickPreviewImageHeight{365};
    ii::core::Observable<lvui::ListFooterSlot> inspectorOpenAction{lvui::ListFooterSlot{.text="Open", .enabled=false}};
    ii::core::Observable<lvui::ListFooterSlot> inspectorRevealAction{lvui::ListFooterSlot{.text="Reveal", .enabled=false}};
    ii::core::Observable<std::string> notificationMessage{""};
    // The notification uses the same width as the application-level LVUI view.
    const double notificationWidth=360;
    ii::core::Observable<std::string> searchDraft{""}, sortLabel{"Sort: Name (ascending)"};
    ii::core::Observable<bool> canUp{false}, canOpen{false}, canPrevious{false}, canNext{false};
    ii::core::Observable<bool> canRename{false}, canTrash{false}, canRestore{false};
    ii::core::Observable<bool> canDuplicate{false}, canMove{false}, canRemove{false}, canCreateFolder{false}, canImportModels{false}, canImportFiles{false};
    ii::core::Observable<bool> canCopyFiles{false}, canPasteFiles{false}, canRevealFile{false}, canShareFiles{false}, canSelectAll{false};
    ii::core::Observable<bool> canSendToDevice{false}, sendOpen{false};
    ii::core::Observable<bool> filesActive{true}, modelsActive{false}, deletedActive{false}, renameOpen{false};
    ii::core::Observable<bool> folderOpen{false}, moveOpen{false}, removeOpen{false};
    ii::core::Observable<bool> canReconnect{false}, hasErrors{false}, canPreviousError{false}, canNextError{false}, gridActive{false};
    ii::core::Observable<double> tableWidth{900}, tableHeight{500};
    ii::core::Observable<double> navigationWidth{232};
    ii::core::Observable<double> storageWidth{1100}, storageHeight{664};
    // Storage's browser has its own insets and responsive inspector; the
    // other sections continue to use the full integrated content width.
    ii::core::Observable<bool> fileControlsVisible{true}, showInspectorPanel{false};
    ii::core::Observable<double> fileInset{24}, browserOuterWidth{872}, browserWidth{824}, browserHeight{552};
    // The ribbon spans both the browser and its inspector. Non-Files sections
    // receive the full content height and do not mount interactive commands.
    ii::core::Observable<double> ribbonWidth{824}, ribbonHeight{159}, storageContentHeight{341};
    ii::core::Observable<int> ribbonTabIndex{0};
    ii::core::Observable<bool> ribbonSearchActive{false};
    ii::core::Observable<std::string> ribbonSearchScope{"Current view: Files"};
    ii::core::Observable<std::vector<NativeStorageRibbonGroup>> ribbonGroups;
    ii::core::Observable<double> fileSearchWidth{205}, inspectorOuterWidth{320}, inspectorWidth{296};
    ii::core::Observable<double> gridTileSize{148}, gridDisplaySize{148}, gridDisplaySpacing{12};
    ii::core::Observable<double> historyThumbnailSize{172}, historyGridHeight{0}, gallerySliderWidth{220}, storageFooterHeight{32};
    ii::core::Observable<bool> generationOverview{false}, historyInfoOpen{false}, hasGenerationDetails{false}, canCopyPrompt{false};
    ii::core::Observable<std::string> generationPrompt;
    ii::core::Observable<std::vector<NativeStorageSection>> storageSections;
    ii::core::Observable<std::vector<NativeStorageModelCard>> modelCards;
    ii::core::Observable<std::vector<NativeStorageCategory>> modelCategories;
    ii::core::Observable<std::vector<NativeStorageModelJob>> modelJobs;
    ii::core::Observable<std::vector<NativeStorageModelJobItem>> modelJobItems;
    ii::core::Observable<bool> modelMenuOpen{false}, modelHistoryOpen{false}, hasModelJobs{false}, canCancelModelImport{false}, hasMoreModelItems{false};
    ii::core::Observable<std::string> modelMenuTitle;
    ii::core::Observable<std::vector<NativeStorageTarget>> deviceTargets, guildTargets, organizationTargets;
    ii::core::Observable<std::vector<NativeStorageTarget>> nearbyTargets;
    ii::core::Observable<bool> photosOverview{false}, modelsOverview{false};
    ii::core::Observable<bool> photoAvailable{false};
    ii::core::Observable<std::string> activeContainer;
    ii::core::Observable<bool> hasDevices{false}, hasGuilds{false}, hasOrganizations{false};
    ii::core::Observable<bool> remoteActive{false}, remoteCanUp{false}, remoteCanMore{false}, remoteCanPrevious{false};
    ii::core::Observable<double> remoteListWidth{0}, remoteListHeight{0}, modelListHeight{0};
    ii::core::Observable<std::string> remoteTitle, remotePath, remoteStatus;
    ii::core::Observable<bool> devicesPanelOpen{false}, deviceSignedIn{false}, pairingCanConfirm{false}, pairingInvited{false}, pairingHasQr{false};
    ii::core::Observable<std::string> deviceStatus, pairingStatus, pairingVerification, pairingExpiry, pairingDraft, serverDraft;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> pairingImage;
    ii::core::Observable<std::vector<NativeStorageRemoteEntry>> remoteEntries;
    ii::core::Observable<std::string> catalogStatus;
    std::shared_ptr<ii::gui::NativeViewSource> photoSource;
    std::shared_ptr<const lvui::IconSource> storageIconSource;
    std::function<std::function<void()>(const std::string &)> storageSectionAction;
    std::function<std::function<void()>(const std::string &)> modelAction, deviceAction, guildAction, organizationAction;
    std::function<std::function<void()>(const std::string &)> modelMenuAction, modelCategoryAction, modelJobAction, modelRetryAction;
    std::function<std::function<void()>(const std::string &)> remoteAction;
    std::function<std::function<void()>(const std::string &)> ribbonAction;
    // The contextual target is an opaque key from the current validated page.
    std::function<std::function<void()>(const std::string &)> historyContextAction, fileContextAction;
    // Choose a device in the Send to device sheet.
    std::function<std::function<void()>(const std::string &)> sendAction;
    std::function<std::function<void()>(const std::string &)> nearbyAction;
    std::function<void(const std::string &)> onPairingQrChanged, onCopyPairingLink;
    std::function<void()> onAccountRequested;
    bool networkEnabled=false;
    std::function<bool(ii::core::Value)> onRequest;
    std::function<void()> onReconnect;
    std::function<void()> onChooseModels;
    std::function<void()> onChooseFiles;
    std::function<void()> onNotificationChanged;
    // Notify the coordinator when directory navigation clears the active query.
    std::function<void(const std::string &)> onSearchChanged;
    // The host owns the popup widget; the view model requests its presentation.
    std::function<void()> onSortMenu = [] {};
    std::function<void()> onHistoryMenu = [] {};
    // The host supplies the photo view's current content dimensions.
    std::function<void(double,double)> onPhotoViewportSize;
    // The host supplies locale/time-zone formatting for daemon timestamps.
    std::function<std::string(const std::string &)> formatFileDate = [](const auto &value) { return value.empty() ? "—" : value; };
    // The host restores only keys from the current page in the collection
    // navigator it owns. The callback is optional for non-visual consumers.
    std::function<void(const std::vector<std::string> &)> onRestoreGridSelection;
    std::function<void(const std::string &)> onContainerChanged;
    std::function<void(bool)> onPhotoVisibilityChanged;
    std::function<std::optional<std::string>(const std::string &)> onOpenFile;
    // Host adapters own clipboard and system file-manager effects; this model
    // submits only daemon-validated paths from the current selection.
    std::function<std::optional<std::string>(const std::vector<std::string> &)> onCopyFiles;
    // Copy path text only after the daemon has resolved every current entry.
    std::function<std::optional<std::string>(const std::vector<std::string> &)> onCopyPaths;
    std::function<std::optional<std::string>(const std::string &)> onCopyText;
    std::function<std::optional<std::string>(std::vector<std::string> &)> onReadFiles;
    std::function<std::optional<std::string>(const std::string &)> onRevealFile;
    std::function<std::optional<std::string>(const std::vector<std::string> &)> onShareFiles;
    // Decode previews off the UI thread. Each item is a grid row id and a
    // daemon-resolved absolute path; results return through setGridThumbnail.
    std::function<void(std::vector<std::pair<std::string, std::string>>)> onThumbnails;
    // Stop queued and currently decoding thumbnails when their view changes.
    std::function<void()> onCancelThumbnails;
    // Inspect a daemon-validated local selection off the UI thread. The opaque
    // request token must be returned with the result so stale replies are dropped.
    std::function<void(const std::string &, const std::string &)> onInspectFile;

    NativeFilesViewModel();
    void receive(const ii::core::Value &message);
    void disconnected();
    void backendError(std::string message);
    void selected(const std::optional<lvui::TableSelection> &selection);
    void showList();
    void showGrid();
    void gridSelected(const std::vector<std::string> &keys);
    void gridActivated(const std::string &key);
    /// The host reports visible grid keys; previews remain bounded to the viewport.
    void gridVisibleChanged(const std::vector<std::string> &keys);
    /// A resolved item may have left the viewport before its reply arrived.
    [[nodiscard]] bool thumbnailVisible(const std::string &key) const;
    /// Resize only the generation gallery, retaining its value across sections.
    void setHistoryThumbnailSize(double value);
    /// Select exactly the current right-clicked row before its menu is shown.
    void selectHistoryContext(const std::string &key);
    /// Select a current file tile before opening its contextual menu.
    void selectFileContext(const std::string &key);
    /// Open the selected file's information or available generation metadata.
    void showHistoryInformation();
    void closeHistoryInformation();
    void copyGenerationPrompt();
    void selectAllHistory();
    /// Handle the Files browser's unmodified Space key without consuming text input.
    bool fileBrowserInput(const ii::gui::WidgetInput &input);
    void closePreview();
    void openPreviewFile();
    // Accept a decoded preview only for a row of the page currently shown.
    void setGridThumbnail(const std::string &id, std::shared_ptr<const ii::gui::RasterImage> image);
    /// Accept optional file details only while their original selection is current.
    void setInspectorDetails(const std::string &token, const std::string &created, const std::string &contents,
                             std::vector<NativeFileInformationRow> rows = {},
                             std::shared_ptr<const ii::gui::RasterImage> preview = {});
    void chooseModels();
    void modelsChosen(const std::vector<std::string> &paths);
    void modelChooserFailed(const std::string &message);
    void chooseFiles();
    void filesChosen(const std::vector<std::string> &paths);
    void fileChooserFailed(const std::string &message);
    void openSelected();
    /// Open only the still-current single selection after table row activation.
    void activateTableRow(const std::string &row);
    // Select every row of the current table page. The table keeps a
    // non-contiguous row set (Cmd/Ctrl-click toggles, Shift-click extends); the
    // grid selects all through iiGUI collection navigation (Cmd/Ctrl+A).
    void selectAll();
    /// Select a Figma ribbon tab. Invalid indices leave the current tab intact.
    void selectRibbonTab(int index);
    /// Clear the current folder query through the same boundary as the toolbar.
    void resetRibbonSearch();
    // Copy, paste and delete shortcuts from the focused table or grid. Text
    // inputs keep their own clipboard keys; iiGUI never routes them here.
    void editCommand(lvui::EditCommand command);
    // Send the selected files to another signed-in device's Files.
    void showSendToDevice();
    void closeSendToDevice();
    void sendToDevice(const std::string &id);
    void copySelected();
    void pasteFiles();
    void revealSelected();
    void shareSelected();
    void up();
    void previous();
    void next();
    void refresh();
    void reconnect();
    void searchEdited(const std::string &value);
    /// Apply the Files field to the current directory and synchronize the host search field.
    void fileSearchEdited(const std::string &value);
    void search();
    void sortName();
    void sortDate();
    void sortKind();
    void sortSize();
    void showFiles();
    void showModels();
    void showDeleted();
    /// Navigate the visible Storage model to a validated section-relative
    /// directory. The daemon remains authoritative for the directory contents.
    /// Returns false without mutation when the path or section is invalid.
    bool navigateRelative(const std::string &path);
    void showRename();
    void closeRename();
    void renameEdited(const std::string &value);
    void renameSelected();
    void trashSelected();
    void restoreSelected();
    void duplicateSelected();
    void showMove();
    void closeMove();
    void moveEdited(const std::string &value);
    void moveSelected();
    void showCreateFolder();
    void closeCreateFolder();
    void folderEdited(const std::string &value);
    void createFolder();
    void showRemove();
    void closeRemove();
    void removeSelected();
    void clearErrors();
    void previousError();
    void nextError();
    // Advance the transient notification without erasing the error history.
    void dismissNotification();
    void resize(double width, double height);
    /// Replace the provider snapshot. Unknown identifiers are never opened.
    void setStorageSections(std::vector<NativeStorageSection> sections);
    void activateStorageSection(const std::string &id);
    /// Size the integrated view independently of the migration preview window.
    void resizeStorage(double width, double height);
    /// Dispatch the resource row's explicit actions through the existing validated file boundary.
    void inspectorAction(const std::string &action, const lvui::ListFooterSlot &slot);
    /// Snapshots are immutable value copies delivered on the model's thread.
    void setModelCards(std::vector<NativeStorageModelCard> cards, std::string status);
    /// Replace SDK category identities and retain no app-defined classification.
    void setModelCategories(std::vector<NativeStorageCategory> categories);
    /// Menu actions accept only a current catalog model and current SDK category.
    void showModelMenu(const std::string &id);
    void closeModelMenu();
    void openMenuModel();
    void recategorizeModel(const std::string &category);
    /// Import history is daemon-owned; commands validate against its latest snapshot.
    void cancelModelImport();
    void toggleModelHistory();
    void closeModelHistory();
    void selectModelJob(const std::string &id);
    void retryModelJob(const std::string &id);
    void loadMoreModelItems();
    void setStorageTargets(std::vector<NativeStorageTarget> devices, std::vector<NativeStorageTarget> guilds,
                           std::vector<NativeStorageTarget> organizations);
    void navigateModelFolder(const std::string &relative);
    void setStorageVisible(bool visible);
    /// Device actions accept only identities in the latest authenticated snapshot.
    /// Requests are asynchronous, drive-scoped, and never access a peer directly.
    void activateDevice(const std::string &id);
    /// Open a listed directory or request a listed file's download to Files.
    void activateRemoteEntry(const std::string &id);
    /// Move through the provider's current remote listing and bounded pages.
    void remoteUp();
    void remoteMore();
    void remotePrevious();
    /// The sheet owns only transient drafts; closing it cancels manual pairing.
    void openDevicesPanel();
    void closeDevicesPanel();
    /// Delegate account UI and synchronization to the explicitly supplied host.
    void openDeviceAccount();
    void syncDevices();
    /// Store the user's server draft and send it to the authenticated provider.
    void serverEdited(const std::string &value);
    void connectServer();
    void useNearbyDevices();
    /// Each pairing method requires a user action; the provider verifies the
    /// invitation, current phase and explicit matching-code confirmation.
    void showPairingQr();
    void acceptPairing();
    void confirmPairing();
    void cancelPairing();
    void pairingEdited(const std::string &value);
    void joinPairing();
    void copyPairingLink();
    /// Reject stale nearby identities before asking the provider to invite one.
    void inviteNearby(const std::string &id);
    // Attach services only after the view has placed this model in its final scope.
    void retainServices(std::shared_ptr<void> services) { m_services = std::move(services); }
private:
    struct Entry { std::string path; bool directory; std::string name, kind, size, modified; bool previewable=false; std::optional<bool> resident; };
    void updateInspector();
    /// Recalculate responsive Files geometry without changing the active data.
    void updateStorageLayout();
    /// Rebuild value-only commands after the current page or selection changes.
    void rebuildRibbon();
    /// Dispatch only commands still enabled for the active page and selection.
    void invokeRibbon(const std::string &id);
    /// Keep the host-owned grid navigator and the model selection in agreement.
    void ribbonSelectAll();
    void ribbonClearSelection();
    void ribbonInvertSelection();
    /// Request one local metadata read against the current daemon revision.
    void requestInspectorDetails();
    void requestThumbnails();
    void cancelThumbnails();
    std::string request(std::string_view op, ii::core::Value::Object fields = {});
    void open(std::string value, bool retainSelection = true);
    void applyState(const ii::core::Value &state);
    void requestPage();
    void clearRows();
    void updateControls();
    void applyModelState(const ii::core::Value &state);
    void setSelection(std::vector<std::string> paths);
    void resolveSelection(const std::string &action);
    void requestResolveBatch();
    bool submitOperation(const std::string &action, const std::string &argument = {}, const std::string &source = {});
    void submitSelection(const std::string &action);
    void recordError(const std::string &path, const std::string &message);
    void updateErrors();
    void updateJob(const ii::core::Value &job, const std::string &jobId);
    void queryJobs();
    void selectSection(std::string root);
    void updateOverview(const std::string &path);
    void applyNetwork(const ii::core::Value &network);
    void networkAction(std::string_view operation, ii::core::Value::Object fields = {});
    void modelRequest(std::string_view operation, ii::core::Value::Object fields = {});
    void setSort(const std::string &field, const std::string &label);
    std::string m_container, m_root{"Files"}, m_wantedPath{"Files"}, m_generation, m_directoryRevision;
    bool m_storageSized=false;
    std::string m_openRequest, m_pageRequest, m_stateRequest, m_activateRequest, m_openingFile, m_selected;
    std::string m_importRequest, m_importRequestContainer, m_importJob, m_importContainer, m_chooseContainer;
    std::string m_chooseFilesContainer, m_chooseFilesPath, m_chooseFilesGeneration;
    std::string m_resolveRequest, m_resolveAction, m_resolveGeneration, m_resolveRevision;
    std::vector<std::string> m_resolveSelection;
    std::vector<std::string> m_resolvedPaths;
    std::size_t m_resolveCursor = 0;
    std::string m_thumbnailRequest, m_thumbnailGeneration, m_thumbnailRevision;
    std::vector<std::string> m_thumbnailRows, m_thumbnailPaths;
    std::vector<std::string> m_visibleGridKeys;
    std::unordered_set<std::string> m_thumbnailAttempted;
    std::string m_inspectRequest, m_inspectToken, m_inspectPath, m_inspectGeneration, m_inspectRevision;
    std::string m_loadedRevision;
    std::string m_search, m_sort{"name"};
    std::string m_remoteDevice, m_remotePeer, m_remoteCursor, m_sendPeer;
    // Old snapshots are hidden until the local daemon acknowledges this root request.
    std::string m_remoteRootRequest;
    std::string m_pairingQr;
    std::string m_modelMenuId, m_modelCurrentJob, m_modelSelectedJob;
    std::vector<std::string> m_selectedPaths, m_restoreSelection, m_moveTargets, m_removeTargets, m_errors;
    std::vector<Entry> m_entries;
    // A directory snapshot is assembled privately from bounded daemon pages.
    // It is published once only after every page in this window is validated.
    std::vector<Entry> m_pendingEntries;
    std::vector<lvui::TableRow> m_pendingRows;
    std::vector<NativeFileGridRow> m_pendingGrid;
    std::vector<NativeStorageModelCard> m_allModels;
    std::string m_requestPrefix;
    std::unordered_map<std::string,std::string> m_operationRequests, m_jobQueries, m_jobs;
    std::unordered_map<std::string,std::string> m_requestTargets, m_jobTargets;
    std::unordered_map<std::string,std::string> m_remoteRequests;
    std::unordered_map<std::string,std::pair<std::string,std::string>> m_modelRequests;
    std::size_t m_omittedErrors = 0;
    std::size_t m_errorCursor = 0;
    society::native::ErrorNotificationQueue m_notificationQueue;
    std::uint64_t m_sequence = 0;
    bool m_directoryReady = false;
    bool m_storageVisible = false;
    bool m_remoteNeedsBrowse = false;
    bool m_remoteBusy = false;
    bool m_choosingModels = false, m_choosingFiles = false, m_modelBusy = false;
    bool m_descending = false;
    std::size_t m_offset = 0, m_windowOffset = 0, m_count = 0;
    std::size_t m_remoteOffset = 0, m_remoteCount = 0;
    // Destroy services before the fields and callbacks they reference.
    std::shared_ptr<void> m_services;
};
