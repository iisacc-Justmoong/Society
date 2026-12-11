#pragma once

#include <iiSDKCore/Runtime/EventLoop.h>
#include <iiUpdateManager/NativeUpdateManager.h>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>
#include <string>

/// A value-only account-thread observation. A prepared application tree is
/// retained for a separately supervised transaction; it is not yet installed.
struct ProductUpdateSnapshot final {
    enum class Phase { checking, available, current, downloading, verifying, prepared, failed, cancelled };
    Phase phase = Phase::checking;
    std::string product, currentVersion, latestVersion, message;
    iisacc::updates::native::PreparedApplication application;
};

/// Owns a single product's update feed and manager on one Qt event thread.
/// The caller supplies the account feed and receives copied observations. The
/// controller never launches an installer or changes an installed application.
class ProductUpdateController final : public QObject {
public:
    enum class Command { check, prepare, checkAndPrepare, cancel };
    using Publish = std::function<void(ProductUpdateSnapshot)>;
    ProductUpdateController(std::unique_ptr<iisacc::updates::native::UpdateFeed> feed,
                            std::string product, std::string currentVersion,
                            Publish publish, std::filesystem::path installedApplication,
                            QObject *parent = nullptr, bool productDirectory = false);
    /// Cancels the outstanding transfer before releasing the borrowed feed.
    ~ProductUpdateController() override;
    /// Admit one request on the owning thread; completions are asynchronous.
    [[nodiscard]] bool execute(Command command);
private:
    void send(ProductUpdateSnapshot::Phase phase, std::string message = {});
    ii::runtime::EventLoop loop_;
    std::unique_ptr<iisacc::updates::native::UpdateFeed> feed_;
    iisacc::updates::native::UpdateManager manager_;
    std::filesystem::path installedApplication_;
    QTimer pump_;
    Publish publish_;
    ProductUpdateSnapshot snapshot_;
    // A retry after a failed preparation must reauthorize the current release
    // before requesting another app-tree delta; a check never downloads.
    bool prepareAfterCheck_ = false;
    bool productDirectory_ = false;
};
