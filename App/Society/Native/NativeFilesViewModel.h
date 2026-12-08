#pragma once
#include "ErrorNotificationQueue.h"
#include <LVUI>
#include <iiGUI>
#include <iiJson>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// Per-view state; paths are locators and never substituted for resource IDs.
struct NativeFileGridRow final {
    std::string id, path, name, kind, size;
    friend bool operator==(const NativeFileGridRow &, const NativeFileGridRow &) = default;
};
/// A navigation snapshot supplied by the existing storage provider. The view
/// owns no paths or providers; changing selection grants no additional access.
struct NativeStorageSection final {
    std::string id, name, directory, icon;
    bool selected = false;
    friend bool operator==(const NativeStorageSection &, const NativeStorageSection &) = default;
};
/// Immutable metadata from the SDK model catalog. The catalog validates each
/// opaque locator before it authorizes a file or directory activation.
struct NativeStorageModelCard final {
    std::string id, title, description, footnote, status;
    std::vector<lvui::CardRow> rows;
    bool available = false;
    friend bool operator==(const NativeStorageModelCard &, const NativeStorageModelCard &) = default;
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
    ii::core::Observable<std::string> notificationMessage{""};
    // The notification uses the same width as the application-level LVUI view.
    const double notificationWidth=360;
    ii::core::Observable<std::string> searchDraft{""}, sortLabel{"Sort: Name (ascending)"};
    ii::core::Observable<bool> canUp{false}, canOpen{false}, canPrevious{false}, canNext{false};
    ii::core::Observable<bool> canRename{false}, canTrash{false}, canRestore{false};
    ii::core::Observable<bool> canDuplicate{false}, canMove{false}, canRemove{false}, canCreateFolder{false}, canImportModels{false}, canImportFiles{false};
    ii::core::Observable<bool> filesActive{true}, modelsActive{false}, deletedActive{false}, renameOpen{false};
    ii::core::Observable<bool> folderOpen{false}, moveOpen{false}, removeOpen{false};
    ii::core::Observable<bool> canReconnect{false}, hasErrors{false}, canPreviousError{false}, canNextError{false}, gridActive{false};
    ii::core::Observable<double> tableWidth{900}, tableHeight{500};
    ii::core::Observable<double> navigationWidth{232};
    ii::core::Observable<double> storageWidth{1100}, storageHeight{664};
    ii::core::Observable<std::vector<NativeStorageSection>> storageSections;
    ii::core::Observable<std::vector<NativeStorageModelCard>> modelCards;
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
    std::function<std::function<void()>(const std::string &)> remoteAction;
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
    std::function<void(const std::string &)> onContainerChanged;
    std::function<void(bool)> onPhotoVisibilityChanged;
    std::function<std::optional<std::string>(const std::string &)> onOpenFile;

    NativeFilesViewModel();
    void receive(const ii::core::Value &message);
    void disconnected();
    void backendError(std::string message);
    void selected(const std::optional<lvui::TableSelection> &selection);
    void showList();
    void showGrid();
    void gridSelected(const std::vector<std::string> &keys);
    void gridActivated(const std::string &key);
    void chooseModels();
    void modelsChosen(const std::vector<std::string> &paths);
    void modelChooserFailed(const std::string &message);
    void chooseFiles();
    void filesChosen(const std::vector<std::string> &paths);
    void fileChooserFailed(const std::string &message);
    void openSelected();
    void up();
    void previous();
    void next();
    void refresh();
    void reconnect();
    void searchEdited(const std::string &value);
    void search();
    void sortName();
    void sortDate();
    void sortKind();
    void sortSize();
    void showFiles();
    void showModels();
    void showDeleted();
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
    /// Snapshots are immutable value copies delivered on the model's thread.
    void setModelCards(std::vector<NativeStorageModelCard> cards, std::string status);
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
    struct Entry { std::string path; bool directory; };
    std::string request(std::string_view op, ii::core::Value::Object fields = {});
    void open(std::string value);
    void applyState(const ii::core::Value &state);
    void requestPage();
    void clearRows();
    void updateControls();
    void applyModelState(const ii::core::Value &state);
    void setSelection(std::vector<std::string> paths);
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
    void setSort(const std::string &field, const std::string &label);
    std::string m_container, m_root{"Files"}, m_wantedPath{"Files"}, m_generation, m_directoryRevision;
    std::string m_openRequest, m_pageRequest, m_stateRequest, m_activateRequest, m_openingFile, m_selected;
    std::string m_importRequest, m_importRequestContainer, m_importJob, m_importContainer, m_chooseContainer;
    std::string m_chooseFilesContainer, m_chooseFilesPath, m_chooseFilesGeneration;
    std::string m_loadedRevision;
    std::string m_search, m_sort{"name"};
    std::string m_remoteDevice, m_remotePeer, m_remoteCursor;
    std::string m_pairingQr;
    std::vector<std::string> m_selectedPaths, m_moveTargets, m_removeTargets, m_errors;
    std::vector<Entry> m_entries;
    std::vector<NativeStorageModelCard> m_allModels;
    std::string m_requestPrefix;
    std::unordered_map<std::string,std::string> m_operationRequests, m_jobQueries, m_jobs;
    std::unordered_map<std::string,std::string> m_requestTargets, m_jobTargets;
    std::unordered_map<std::string,std::string> m_remoteRequests;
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
    std::size_t m_offset = 0, m_count = 0;
    std::size_t m_remoteOffset = 0, m_remoteCount = 0;
    // Destroy services before the fields and callbacks they reference.
    std::shared_ptr<void> m_services;
};
