#pragma once

#include "NativeFilesViewModel.h"
#include "NativePhotoLibrary.h"
#include "PhotoPreviewLoader.h"
#include <iiPhotoLibrary/PhotoController.h>
#include <iiPhotoLibrary/PhotoViewModel.h>
#include <StorageModelCatalog.h>
#include <QObject>
#include <functional>

class AccountController;
/// The Qt worker owns this provider and its SDK objects. Snapshots passed to
/// the native UI are value copies; no UI model is accessed on this thread.
class NativeStorageServices final : public QObject {
public:
    struct Snapshot final {
        std::string container, status;
        std::vector<NativeStorageModelCard> models;
        std::vector<NativeStorageCategory> categories;
        iiPhotoLibrary::presentation::PhotoState photos;
    };
    using Publish=std::function<void(Snapshot)>;
    using ModelReady=std::function<void(std::string,std::string,bool)>;
    using PhotoReady=std::function<void(std::string,iiPhotoLibrary::presentation::PhotoUse,std::vector<std::string>)>;
    /// Borrows the account for the lifetime of this worker-owned service;
    /// callbacks receive owned values and must not access GUI objects directly.
    NativeStorageServices(AccountController *account, Publish publish, ModelReady ready,
                          PhotoReady photoReady, society::native::NativePhotoLibrary::Dispatch hostDispatch,
                          QObject *parent=nullptr);
    /// Select a validated local drive; an invalid or replaced drive clears the
    /// catalog and gallery instead of opening an arbitrary filesystem path.
    void setContainer(const std::string &container);
    /// Activate the local photo controller only while its view is visible.
    void setPhotoVisible(bool visible);
    /// Request the platform photo-library authorization through the SDK.
    void photoConnect();
    /// Ask the SDK to refresh the current, process-locked photo store.
    void photoRefresh();
    /// Import only absolute local paths or local URLs explicitly chosen by the user.
    void photoAdd(const std::vector<std::string> &paths);
    /// Forward an explicit photo action and opaque SDK identity to the controller.
    void photoUse(iiPhotoLibrary::presentation::PhotoUse action,const std::string &id);
    /// Supply visible gallery keys to the bounded SDK preview scheduler.
    void photoPrioritize(const std::vector<std::string> &keys);
    /// Decode a bounded local preview asynchronously; completion runs on this worker.
    void loadPreview(std::string source,std::uint32_t width,std::uint32_t height,
                     society::native::PhotoPreviewResolver::Completion completion);
    /// Activate only an identity still present in the current SDK catalog.
    void activateModel(const std::string &id);
private:
    /// Coalesce worker signals without sharing mutable model state across threads.
    void schedule();
    /// Publish a self-contained snapshot, retaining no pointers into Qt models.
    void publish();
    /// Reconcile photo access with the authenticated account and visible view.
    void configurePhotos();
    AccountController *account_;
    iiSocietyContainer::StorageModelCatalog *models_;
    iiPhotoLibrary::PhotoController *photos_;
    society::native::PhotoPreviewLoader *loader_;
    Publish publish_;
    ModelReady ready_;
    PhotoReady photoReady_;
    QString container_;
    QString photoMessage_;
    std::uint64_t photoGeneration_=0;
    bool photoVisible_=false, scheduled_=false, preparingPhoto_=false;
};
