#include "AppsMainApplication.h"
#include "AppsCatalogueProjection.h"
#include "AppsMainAgentCatalog.h"
#include "AppsAccountAdapter.h"
#include "AppsAccountView.h"
#include "AppsMain.generated.h"
#include "StorageMain.generated.h"
#include "NativeFilesClient.h"
#include "NativeFileOpen.h"
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
#include "NativePhotoView.h"
#include "NativeStorageServices.h"
#endif
#include "Society/Drive/StorageNavigation.h"
#include "Society/Network/PairingQr.h"
#include "Society/Account/AccountController.h"
#include "Society/Environment/AppInstallController.h"
#include "Society/Environment/EnvironmentAppsModel.h"
#include "Society/Services/SocietyRuntime.h"
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
#include "Society/Mcp/SocietyMcp.h"
#include "UserQuestionsSheet.generated.h"
#include <iiMultimodalAgent>
#endif
#ifdef SOCIETY_NATIVE_UPDATES
#include "NativeInstalledProduct.h"
#include "Society/Updates/ProductUpdateController.h"
#include "Society/Updates/ProductUpdateTargets.h"
#include "Society/Updates/SocietyAccountUpdateFeed.h"
#include "Society/Updates/ManagedApplicationUpdate.h"
#include "Society/Updates/ManagedApplicationWorker.h"
#include <QTimer>
#endif

#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>
#include <iiAccountManager/CoreCooldown.h>
#include <ApplicationStorage.h>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMetaObject>
#include <QProcess>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <QThreadPool>
#include <iiSocietyContainer/PreviewCache.h>
#include <iiSocietyContainer>
#include <QVersionNumber>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef SOCIETY_LIFECYCLE_GATE
#include "Shared/SocietyInventoryRuntime.h"
#include "Shared/SocietyShutdownChannel.h"
#include "Shared/UninstallLifecycleGate.h"
#endif
#ifdef SOCIETY_UNINSTALL_INVENTORY
#include <iiSocietyContainer>
#include <QDebug>
#include <QThreadPool>
#include <QTimer>
#endif
#ifdef Q_OS_MACOS
#include "Daemon/platform/macos/ServiceRegistration.h"
#include <sys/stat.h>
#include <unistd.h>
#endif

// The resource is linked from the existing catalogue adapter library. Referencing
// it explicitly prevents static linkers from discarding the bundled artwork.
static void initializeAppsResources() { Q_INIT_RESOURCE(NativeAppsAssets); }

namespace {
using View = lvui_generated::AppsMain;
using StorageView = lvui_generated::StorageMain;
using Command = AppsMainCommand;
using Effect = AppsMainEffect;

/// Own the existing authenticated daemon connection for one mounted Storage
/// view. Both the connection and the view model live on the host event loop.
struct StorageSession final {
    society::native::NativeBackendConnection connection;
    society::native::NativeFilesClient binding;
    StorageSession(ii::runtime::EventLoop &loop, NativeFilesViewModel &model)
        : connection(loop), binding(connection, model) {}
};

/// Resolve the same local broker address as the existing native Files view.
std::string storageSocketPath() {
    if (const auto *root = std::getenv("SOCIETY_LOCAL_BROKER_DIR"); root && *root)
        return (std::filesystem::path(root) / "backend.sock").string();
    if (const auto *home = std::getenv("HOME"); home && *home)
        return (std::filesystem::path(home) / ".iisacc-society-ipc-v1" / "backend.sock").string();
    return {};
}

/// Read one bundled, release-controlled resource. Failure grants no action.
QByteArray resource(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

/// Discover product identities from supplied catalogue bytes, never from a
/// product name or arbitrary path. Invalid documents contribute no identities.
QSet<QString> productIds(const QByteArray &bytes) {
    QSet<QString> result;
    const auto root = QJsonDocument::fromJson(bytes).object();
    if (root.value("schema").toInt() != 1 || !root.value("products").isArray()) return result;
    for (const auto &entry : root.value("products").toArray()) {
        const auto id = entry.toObject().value("id").toString();
        if (!id.isEmpty()) result.insert(id);
    }
    return result;
}

/// The existing catalogue recognizes only the published channel for this
/// device. Other platforms remain visible as unavailable.
EnvironmentAppsModel::DistributionPlatform platform() {
#if defined(Q_OS_WIN)
    return EnvironmentAppsModel::DistributionPlatform::WindowsStore;
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    return EnvironmentAppsModel::DistributionPlatform::MacOSArm64;
#else
    return EnvironmentAppsModel::DistributionPlatform::Other;
#endif
}

/// Inspect only the user-accessible application locations accepted by the
/// existing catalogue. No directory or application is created or launched.
QString installedPath(const QString &name) {
#if defined(Q_OS_MACOS)
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/Applications"),
                             QDir::homePath() + QStringLiteral("/Applications/iisacc")}) {
        const auto candidate = base + '/' + name + QStringLiteral(".app");
        std::error_code error;
        if (std::filesystem::is_regular_file((candidate + "/Contents/MacOS/" + name).toStdString(), error))
            return candidate;
    }
#else
    Q_UNUSED(name);
#endif
    return {};
}

/// Execute only an already authorized product or the validated store URL.
/// The process call is never used during catalogue observation.
bool openTarget(const QUrl &url) {
    if (url.isLocalFile()) {
#if defined(Q_OS_MACOS)
        const auto path = url.toLocalFile();
        if (!path.endsWith(QLatin1String(".app")) || !QFileInfo(path).isDir()) return false;
        return QProcess::startDetached(QStringLiteral("/usr/bin/open"), {path});
#else
        return false;
#endif
    }
    return bool(ii::gui::open_external_url(url.toString(QUrl::FullyEncoded).toStdString()));
}

/// Capture the same current product and compatibility values for the native
/// view and the read-only command. Call only on the catalogue's owning thread.
void observeCatalogue(EnvironmentAppsModel &catalogue, AppsCatalogueInput &input) {
    input.entries = catalogue.apps();
    input.minimumVersions.clear();
    for (auto &entry : input.entries) {
        auto row = entry.toMap();
        const auto id = row.value("id").toString();
        const auto release = catalogue.installRelease(id);
        if (!release.isEmpty()) input.minimumVersions.insert(id, release.value("minimumSystemVersion").toString());
        else if (!row.value("installed").toBool() && row.value("actionEnabled").toBool()) {
            // The main Apps window only advertises channels it can install
            // itself; published Store links remain unavailable here until a
            // native Store installation provider exists.
            row.insert("actionEnabled", false);
            entry = row;
        }
    }
}

/// Copy RGBA8888 pixels into iiGUI-owned storage; the result does not borrow QImage memory.
std::shared_ptr<const ii::gui::RasterImage> rasterFromImage(const QImage &image) {
    if (image.isNull() || image.format() != QImage::Format_RGBA8888) return {};
    const auto width = std::uint32_t(image.width()), height = std::uint32_t(image.height());
    std::vector<std::uint8_t> bytes(std::size_t(width) * height * 4);
    for (std::uint32_t y = 0; y < height; ++y)
        std::copy_n(image.constScanLine(int(y)), std::size_t(width) * 4, bytes.data() + std::size_t(y) * width * 4);
    auto raster = ii::gui::rgba_image(width, height, std::move(bytes));
    return raster ? std::move(*raster) : std::shared_ptr<const ii::gui::RasterImage>{};
}

/// Copy a bundled image into iiGUI-owned storage. The returned raster does not
/// borrow QImage memory and can outlive this call.
std::shared_ptr<const ii::gui::RasterImage> readIcon(const QString &name) {
    auto image = QImage(QStringLiteral(":/society/apps/") + name + QStringLiteral(".png"))
        .convertToFormat(QImage::Format_RGBA8888);
    return rasterFromImage(image);
}

/// Decode a bounded preview of a daemon-resolved image file through the
/// container's preview cache, as the Workspace photo previews do. This reads
/// the file, so call it only off the UI thread.
std::shared_ptr<const ii::gui::RasterImage> thumbnailRaster(const iiSocietyContainer::PreviewCache &cache, const std::string &path) {
    const QFileInfo info(QString::fromStdString(path));
    if (!info.isFile() || info.isSymLink() || info.size() > 64ll * 1024 * 1024) return {};
    const auto size = QImageReader(info.filePath()).size();
    if (!size.isValid() || size.width() > 16384 || size.height() > 16384) return {};
    auto image = cache.load(info.filePath(), iiSocietyContainer::PreviewCache::HashPolicy::PreviewOnly).image;
    if (image.isNull()) return {};
    return rasterFromImage(image.scaled(248, 112, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_RGBA8888));
}

/// Copy a transient pairing image into the renderer without retaining a Qt
/// image buffer or exposing the one-time invitation as an on-disk resource.
std::shared_ptr<const ii::gui::RasterImage> pairingRaster(const std::string &link) {
    if (link.empty()) return {};
    const auto source=QString::fromUtf8(link.data(),qsizetype(link.size()));
    const auto image=PairingQr::encode(source).convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull()) return {};
    const auto width=std::uint32_t(image.width()),height=std::uint32_t(image.height());
    std::vector<std::uint8_t> bytes(std::size_t(width)*height*4);
    for (std::uint32_t y=0;y<height;++y)
        std::copy_n(image.constScanLine(int(y)),std::size_t(width)*4,bytes.data()+std::size_t(y)*width*4);
    auto raster=ii::gui::rgba_image(width,height,std::move(bytes));
    return raster?std::move(*raster):std::shared_ptr<const ii::gui::RasterImage>{};
}

/// This state is accessed only by the dedicated Qt event thread. The iiGUI UI
/// thread communicates with it through queued value copies.
struct InstallerThreadState final {
    AppInstallController *controller = nullptr;
    QString productId;
};

/// Only the account event thread accesses this pointer. The adapter and its
/// account controller are children of that thread's worker object.
struct AccountThreadState final {
    AppsAccountAdapter *adapter = nullptr;
#ifdef SOCIETY_NATIVE_UPDATES
    // One controller per selected update target, keyed by catalogue id.
    std::unordered_map<std::string, ProductUpdateController *> updates;
    std::unordered_map<std::string, unsigned long long> updateRetryGeneration;
    bool updateChecked = false;
    bool updateAuthenticated = false;
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
    NativeStorageServices *storage = nullptr;
#endif
};

#ifdef SOCIETY_UNINSTALL_INVENTORY
/// Preserve the existing uninstaller's ownership and shared-drive protection
/// observations. The worker owns the timer and pool; each queued task owns its
/// immutable inputs and serializes inventory updates using the shared mutex.
void startInventoryRecording(QObject *owner) {
    using namespace society::uninstall;
    struct RecordingContext final { RuntimeInventoryInputs inputs; std::mutex mutex; };
    auto state = std::make_shared<RecordingContext>();
#if defined(Q_OS_MACOS)
    constexpr auto platform = DesktopPlatform::MacOS;
#elif defined(Q_OS_WIN)
    constexpr auto platform = DesktopPlatform::Windows;
#else
    constexpr auto platform = DesktopPlatform::Linux;
#endif
    state->inputs = {{platform, nativeInventoryPath(QDir::homePath()),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))},
        nativeInventoryPath(iiSocietyContainer::SharedStorage::settingsPath()),
        nativeInventoryPath(qEnvironmentVariable("SOCIETY_CONTAINER_PATH"))};
    state->inputs.additionalProtectedPaths = sharedGroupProtection(platform, state->inputs.locations.home,
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)),
        nativeInventoryPath(qEnvironmentVariable("IISACC_SHARED_STORAGE_ROOT")));
    auto *pool = new QThreadPool(owner);
    pool->setMaxThreadCount(1);
    const auto record = [state, pool] {
        pool->start([state] {
            const auto result = recordRuntimeSocietyInventory(state->inputs, {}, state->mutex);
            if (!result.ok) qWarning().noquote() << "Society uninstall inventory:" << QString::fromStdString(result.error);
        });
    };
    record();
    auto *timer = new QTimer(owner);
    timer->setInterval(30000);
    QObject::connect(timer, &QTimer::timeout, owner, record);
    timer->start();
}
#endif

#ifdef SOCIETY_LIFECYCLE_GATE
/// Acquire the existing shared removal lease. The caller retains the returned
/// lease for the whole process lifetime and handles a failure before opening UI.
std::optional<society::uninstall::GateLease> lifecycleLease(QString &root) {
    using namespace society::uninstall;
    root = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation))
        .filePath(QStringLiteral("iisacc/society-lifecycle"));
    const auto path = nativeInventoryPath(root);
    const auto directory = PrivateDirectory{}.execute(path);
    if (!directory.ok) return {};
    auto gate = LifecycleGate(path / "active.lock").execute(GateMode::Shared);
    if (!gate.ok) return {};
    return std::move(gate.lease);
}
#endif
}

int runSocietyAppsMain(int argc, char **argv) {
    QCoreApplication::setOrganizationName(QStringLiteral("iisacc"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("iisacc.com"));
    QCoreApplication::setApplicationName(QStringLiteral("Society"));
    QCoreApplication application(argc, argv);
    const auto arguments = application.arguments();

#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    // Private, user-owned Society installations participate in the same gate
    // as the independent worker. An unmanaged shared system location remains
    // launchable but is never accepted by the managed update transaction.
    std::optional<iisacc::updates::native::ApplicationLease> updateLease;
    const auto selfBundle = currentSocietyBundle();
    if (!selfBundle.empty()) {
        struct stat parent{};
        if (::lstat(selfBundle.parent_path().c_str(), &parent) == 0 && S_ISDIR(parent.st_mode) &&
            parent.st_uid == ::geteuid() && (parent.st_mode & 0077) == 0) {
            const auto gate = iisacc::updates::native::prepare_application_gate(selfBundle, "society");
            if (!gate) { QTextStream(stderr) << "Society update gate is unavailable." << Qt::endl; return 1; }
            auto acquired = iisacc::updates::native::acquire_application_lease(
                {*gate, iisacc::updates::native::ApplicationLeaseMode::running});
            if (!acquired) {
                const bool readOnly = arguments.contains(QStringLiteral("--help")) || arguments.contains(QStringLiteral("--list-apps"));
                if (!readOnly && acquired.error() == iisacc::updates::native::ApplicationLeaseError::recovery_pending)
                    (void)launchManagedApplicationWorker(*gate, true);
                QTextStream(stderr) << "Society is being updated or requires update recovery." << Qt::endl;
                return 1;
            }
            updateLease.emplace(std::move(*acquired));
        }
    }
#endif

#ifdef Q_OS_MACOS
    // The uninstaller invokes these existing service-management commands even
    // though the 0.1.0 window itself exposes only the Apps view.
    if (arguments.size() >= 2 && (arguments.at(1) == "--daemon-service" || arguments.at(1) == "--container-monitor-service")) {
        const auto command = arguments.size() > 2 ? arguments.at(2) : QStringLiteral("status");
#ifdef SOCIETY_LIFECYCLE_GATE
        QString root;
        std::optional<society::uninstall::GateLease> lease;
        if (command == QLatin1String("register") && !qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
            lease = lifecycleLease(root);
            if (!lease) {
                QTextStream(stdout) << R"({"ok":false,"error":"Society is being removed or its lifecycle gate is unavailable."})" << Qt::endl;
                return 1;
            }
        }
#endif
        const auto result = arguments.at(1) == "--daemon-service"
            ? societyDaemonRegistration(command) : societyContainerMonitorRegistration(command);
        QTextStream(stdout) << QJsonDocument(QJsonObject::fromVariantMap(result)).toJson(QJsonDocument::Compact) << Qt::endl;
        return result.value("ok").toBool() ? 0 : 1;
    }
#endif
    if (arguments.contains(QStringLiteral("--help"))) {
        QTextStream(stdout) << "Society " << SOCIETY_APP_VERSION << " opens the Apps window.\n"
            "  --list-apps  Print this device's app catalogue as JSON.\n"
            "Use society-cli for the existing background service commands." << Qt::endl;
        return 0;
    }
    if (arguments.size() == 2 && arguments.at(1) == QLatin1String("--list-apps")) {
        const auto windowsData = resource(QStringLiteral(":/iisacc/distribution/windows-store.json"));
        const auto macData = resource(QStringLiteral(":/iisacc/distribution/macos-arm64.json"));
        auto known = productIds(windowsData);
        known.unite(productIds(macData));
        if (known.isEmpty()) {
            QTextStream(stdout) << R"({"ok":false,"error":"The app catalogue is unavailable."})" << Qt::endl;
            return 1;
        }
        EnvironmentAppsModel catalogue(windowsData, macData, platform(), openTarget, installedPath);
        AppsCatalogueInput input;
        input.knownIds = std::move(known);
        input.systemVersion = QSysInfo::productVersion();
        observeCatalogue(catalogue, input);
        const auto products = AppsCatalogueProjection{}.execute(input);
        const QJsonObject result{{"ok", true}, {"version", QStringLiteral(SOCIETY_APP_VERSION)},
                                 {"apps", AppsMainAgentCatalog{}.execute(products)}};
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
        return 0;
    }

    // An explicitly supplied container is a user selection, not an implicit
    // fallback. Validate it before changing the shared selection used by the
    // daemon and the native Storage view.
    const auto containerArgument = arguments.indexOf(QStringLiteral("--container"));
    if (containerArgument >= 0) {
        if (containerArgument + 1 >= arguments.size() ||
            arguments.lastIndexOf(QStringLiteral("--container")) != containerArgument ||
            !QDir::isAbsolutePath(arguments.at(containerArgument + 1))) {
            QTextStream(stderr) << "The --container option requires one absolute Society container path." << Qt::endl;
            return 2;
        }
        QString error;
        const auto storage = iiSocietyContainer::SharedStorage::open(arguments.at(containerArgument + 1), &error, true);
        if (!storage || !iiSocietyContainer::SharedStorage::setDefaultContainer(storage->drive().rootPath(), &error)) {
            QTextStream(stderr) << "Cannot select the Society container: " << error << Qt::endl;
            return 2;
        }
    }

#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    // Recover previously persisted product jobs after a Society restart. The
    // independent worker revalidates every path, signature and journal field.
    const auto userApps = std::filesystem::path(QDir::home().filePath("Applications").toUtf8().constData());
    for (const auto &parent : {userApps, userApps / "iisacc"})
        for (const auto *product : {"dreamscapes", "congregation"}) {
            const auto gate = parent / ".iisacc-update" / product;
            std::error_code error;
            const auto record = std::filesystem::symlink_status(gate / "transaction", error);
            if (!error && (std::filesystem::exists(record) || std::filesystem::is_symlink(record)))
                (void)launchManagedApplicationWorker(gate);
        }
#endif

    QString lifecycleRoot;
#ifdef SOCIETY_LIFECYCLE_GATE
    std::optional<society::uninstall::GateLease> lease;
    if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
        lease = lifecycleLease(lifecycleRoot);
        if (!lease) {
            QTextStream(stderr) << "Society lifecycle gate is unavailable." << Qt::endl;
            return 1;
        }
    }
#endif

#ifdef Q_OS_MACOS
    // SOC-4: the license daemon is a login item (LaunchAgent, RunAtLoad + KeepAlive),
    // so opening Society registers and thereby starts it. A user-disabled item
    // ("requires-approval") is respected; only a missing registration is added.
    if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR") && !qEnvironmentVariableIsSet("SOCIETY_SKIP_DAEMON_AUTOSTART")
        && societyDaemonRegistration(QStringLiteral("status")).value("status").toString() == QLatin1String("not-registered"))
        (void)societyDaemonRegistration(QStringLiteral("register"));
#endif

    initializeAppsResources();
    const auto windowsData = resource(QStringLiteral(":/iisacc/distribution/windows-store.json"));
    const auto macData = resource(QStringLiteral(":/iisacc/distribution/macos-arm64.json"));
    auto known = productIds(windowsData);
    known.unite(productIds(macData));
    EnvironmentAppsModel catalogue(windowsData, macData, platform(), openTarget, installedPath);
    AppsCatalogueInput input;
    input.knownIds = known;
    input.systemVersion = QSysInfo::productVersion();
    const QDir iconDirectory(QStringLiteral(":/society/apps"));
    for (const auto &filename : iconDirectory.entryList({QStringLiteral("*.png")}, QDir::Files)) {
        const auto id = filename.left(filename.size() - 4);
        if (auto image = readIcon(id)) input.icons.insert(id, std::move(image));
    }
    std::vector<lvui::IconDefinition> icons;
    for (const auto &name : {QStringLiteral("search"), QStringLiteral("application-alt"), QStringLiteral("notifications"),
            QStringLiteral("database"), QStringLiteral("fileTypesimage"), QStringLiteral("nodesfolder"),
            QStringLiteral("profileCPU"), QStringLiteral("warehouse"), QStringLiteral("fileTypestext"),
            QStringLiteral("RemoteChanges"), QStringLiteral("application"), QStringLiteral("generaldelete"),
            QStringLiteral("screens"), QStringLiteral("iPhoneDevice"), QStringLiteral("nodesdataColumn"),
            QStringLiteral("generalclose")}) {
        const auto bytes = resource(QStringLiteral(":/society/apps/") + name + QStringLiteral(".svg"));
        if (bytes.isEmpty()) {
            QTextStream(stderr) << "Society UI icon resource is unavailable." << Qt::endl;
            return 1;
        }
        icons.push_back({name.toStdString(), bytes.toStdString()});
    }
    const auto iconSource = lvui::IconCatalog::create(std::move(icons));
    if (!iconSource) {
        QTextStream(stderr) << QString::fromStdString(iconSource.error().message) << Qt::endl;
        return 1;
    }
    const auto accountStrings = appsAccountStrings(QLocale().bcp47Name().toStdString());
    if (!accountStrings) {
        QTextStream(stderr) << "Society account strings are unavailable." << Qt::endl;
        return 1;
    }

    auto windowOptions = View::options();
#if !defined(__APPLE__)
    // On non-Apple desktop hosts custom chrome removes the window manager's
    // controls. Keep the native frame until those platforms supply their own
    // title-bar controls; the LVUI toolbar remains inside the content area.
    windowOptions.chrome = ii::gui::WindowChrome::system;
#endif
    ii::gui::Host host(windowOptions);
    // Helper requires the application's main Qt thread. The iiGUI host owns
    // that thread's event loop, so its scheduler pumps Qt without blocking the
    // native window; the independent daemon keeps its own lifetime.
    SocietyRuntime societyRuntime(false);
    std::optional<ii::runtime::TaskToken> qtPump;
    bool qtPumping = false;
    if (qEnvironmentVariableIsSet("SOCIETY_STARTUP_TRACE")) {
        QObject::connect(societyRuntime.helper(), &iiSocietyHelper::Helper::peerAppeared, &societyRuntime,
            [](const iiSocietyHelper::Peer &peer) {
                qInfo().noquote() << "com.iisacc.society observed" << peer.application.id;
            });
    }
    const auto ui = host.executor();
    std::shared_ptr<View::Scope> scope;
    std::shared_ptr<StorageView::Scope> storageScope;
    // The MCP window needs the same live Storage model even while Apps is the
    // visible page. It does not create an independent navigation controller.
    bool storageRequested = false;
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
    storageRequested = qEnvironmentVariable("IILOCALLLM_DISABLE_APP_MCP") != "1";
#endif
    const bool openGenerationHistory = arguments.contains(QStringLiteral("society://generation-history"));
    StorageNavigation storageNavigation;
    std::vector<NativeStorageSection> storageSections;
    for (const auto &entry : storageNavigation.sections()) {
        const auto row = entry.toMap();
        storageSections.push_back({row.value("id").toString().toStdString(), row.value("name").toString().toStdString(),
                                   row.value("directory").toString().toStdString(), row.value("icon").toString().toStdString()});
    }
    std::optional<ii::gui::WidgetMount> mounted;
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
    namespace agent = iiMultimodalAgent::agent;
    namespace question = iiMultimodalAgent::agent::presentation;
    std::unique_ptr<QObject> mcpLifetime;
    agent::QuestionInbox *questionInbox = nullptr;
    std::shared_ptr<question::NativeQuestionViewModel> questionModel;
    if (qEnvironmentVariable("IILOCALLLM_DISABLE_APP_MCP") != "1") {
        mcpLifetime = std::make_unique<QObject>();
        questionInbox = new agent::QuestionInbox(agent::PermissionRequestsOptions{}, mcpLifetime.get());
        questionModel = std::make_shared<question::NativeQuestionViewModel>();
        new question::NativeQuestionBridge(questionInbox, questionModel, mcpLifetime.get());
    }
#endif
    QThread installerThread;
    QObject *worker = nullptr;
    auto installer = std::make_shared<InstallerThreadState>();
    QThread accountThread;
    QObject *accountWorker = nullptr;
    auto account = std::make_shared<AccountThreadState>();
#ifdef SOCIETY_NATIVE_UPDATES
    // Every installed catalogue product with a registered bundle identity at its
    // exact system or user Applications location is an update target. An
    // unrelated bundle or malformed version must never become one. Targets are fixed for
    // this process; a product installed later is offered after a restart.
    const auto updateTargets = [&] {
        std::vector<ProductUpdateCandidate> candidates;
        for (const auto &entry : catalogue.apps()) {
            const auto row = entry.toMap();
            const auto id = row.value("id").toString();
            const auto observedPath = id == QLatin1String("society") ? currentSocietyBundle().string()
                                                                     : row.value("path").toString().toStdString();
            candidates.push_back({id.toStdString(), row.value("name").toString().toStdString(),
                                  observedPath, row.value("bundleId").toString().toStdString(),
                                  row.value("installed").toBool()});
        }
        return selectProductUpdateTargets(candidates, "/Applications", QDir::home().filePath("Applications").toStdString(),
                                          currentSocietyBundle().string());
    }();
    input.includeSociety = findProductUpdateTarget(updateTargets, "society") != nullptr;
    const auto inspectUpdateTarget = [](const ProductUpdateTarget &target) {
        return inspectNativeInstalledProduct(QString::fromStdString(target.path), QString::fromStdString(target.bundleId));
    };
    QHash<QString, QString> initialUpdateVersions;
    for (const auto &target : updateTargets) {
        const auto observed = inspectUpdateTarget(target);
        if (!observed.version.isEmpty()) initialUpdateVersions.insert(QString::fromStdString(target.id), observed.version);
    }
    QHash<QString, QPair<QString, QString>> updateOffers;
    // At most one update runs at a time; a staged application is not installed.
    std::optional<iisacc::updates::native::PreparedApplication> preparedUpdate;
    bool productUpdateInFlight = false;
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
    std::optional<society::native::NativePhotoView> photoView;
    // Queue only values or explicitly owned completions across the worker boundary.
    const auto dispatchStorage = [&](std::function<void(NativeStorageServices &)> action) {
        if (!accountWorker || !accountThread.isRunning()) return false;
        return QMetaObject::invokeMethod(accountWorker,[account,action=std::move(action)] {
            if (account->storage) action(*account->storage);
        },Qt::QueuedConnection);
    };
#endif
    std::shared_ptr<iisacc::accounts::presentation::AccountViewModel> accountModel;
    std::atomic<bool> initializationFailed{false};

    // A request is accepted synchronously on the account thread, but all HTTP,
    // secure storage, and resulting state changes remain asynchronous there.
    // The worker is created before any input can be delivered and is retired
    // only after the native host has stopped accepting input.
    const auto dispatchAccount = [&](AppsAccountCommand command) {
        if (!accountWorker || !accountThread.isRunning()) return false;
        bool accepted = false;
        const bool invoked = QMetaObject::invokeMethod(accountWorker, [account, command = std::move(command), &accepted] {
            if (account->adapter) accepted = account->adapter->execute(command);
        }, Qt::BlockingQueuedConnection);
        return invoked && accepted;
    };

    // Showing the account is an asynchronous request: a busy account worker
    // must never stop the native UI thread from processing pointer input.
    const auto requestAccountView = [&] {
        if (!accountWorker || !accountThread.isRunning()) return false;
        const std::weak_ptr<View::Scope> weak = scope;
        return QMetaObject::invokeMethod(accountWorker, [account, weak, ui] {
            if (!account->adapter || !account->adapter->execute({.kind = AppsAccountCommand::Kind::show}))
                (void)ui.post([weak] {
                    if (const auto view = weak.lock())
                        (void)view->backend_0.execute({.kind = Command::Kind::accountState, .text = "Account unavailable"});
                });
        }, Qt::QueuedConnection);
    };

    // The catalogue remains on the host thread. Projection and the state
    // transition are pure value operations; neither can open or install a file.
    const auto publish = [&] {
        if (!scope) return;
        observeCatalogue(catalogue, input);
#ifdef SOCIETY_NATIVE_UPDATES
        input.updateVersions.clear();
        input.installedVersions.clear();
        for (const auto &candidate : updateTargets) {
            const auto productId = QString::fromStdString(candidate.id);
            const auto target = inspectUpdateTarget(candidate);
            if (!target.version.isEmpty()) input.installedVersions.insert(productId, target.version);
            const auto offer = updateOffers.value(productId);
            if (!target.version.isEmpty() && target.version == offer.first && !offer.second.isEmpty())
                input.updateVersions.insert(productId, offer.second);
        }
#endif
        Command command{.kind = Command::Kind::catalogue};
        command.products = AppsCatalogueProjection{}.execute(input);
        (void)scope->backend_0.execute(command);
        if (known.isEmpty()) (void)scope->backend_0.execute({.kind = Command::Kind::unavailable});
    };
    const auto refresh = [&] { catalogue.refresh(); publish(); };
    QObject::connect(&catalogue, &EnvironmentAppsModel::changed, &application, publish, Qt::DirectConnection);

#ifdef SOCIETY_NATIVE_UPDATES
    // Preparing a delta is not installation. The account thread schedules a
    // durable job and the UI observes the worker's terminal installed version.
    const auto handoffUpdate = [&](const iisacc::updates::native::PreparedApplication &package) {
        if (!scope) return;
        const auto *candidate = findProductUpdateTarget(updateTargets, package.product);
        const auto fail = [&](std::string message) {
            productUpdateInFlight = false;
            (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = std::move(message),
                .id = package.product, .phase = AppsInstallPhase::failed});
        };
        if (!candidate) { fail("The installed app changed. Refresh before updating."); preparedUpdate.reset(); return; }
        const auto offer = updateOffers.value(QString::fromStdString(candidate->id));
        const auto target = inspectUpdateTarget(*candidate);
        if (target.version.isEmpty() || target.version != offer.first ||
            package.version != offer.second.toStdString()) { fail("The installed app changed. Refresh before updating."); return; }
        if (target.running && candidate->id != "society") { fail("Quit " + candidate->name + " before updating, then try again."); return; }
        if (!accountWorker || !accountThread.isRunning()) { fail("The update worker is unavailable."); return; }
        const auto selected = *candidate;
        const auto targetVersion = package.version;
        const ManagedApplicationUpdateRequest request{package, std::filesystem::path(selected.path),
                                                       selected.bundleId, managedApplicationTrustedTeam()};
        const auto gate = request.installed.parent_path() / ".iisacc-update" / package.product;
        const std::weak_ptr<View::Scope> weak = scope;
        (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Verifying the application update…",
                                        .id = package.product, .phase = AppsInstallPhase::installing});
        const bool queued = QMetaObject::invokeMethod(accountWorker,
            [accountWorker, request, gate, selected, targetVersion, weak, ui, &productUpdateInFlight,
             &preparedUpdate, &updateOffers, &catalogue, &publish, &inspectUpdateTarget] {
                const ManagedApplicationUpdateServices services{managedApplicationCallbacks(),
                    [self = selected.id == "society"](const auto &directory) { return launchManagedApplicationWorker(directory, self); },
                    managedApplicationWorkerAvailable};
                const auto result = scheduleManagedApplicationUpdate(request, services);
                (void)ui.post([weak, result, product = selected.id, &productUpdateInFlight, &preparedUpdate] {
                    const auto view = weak.lock();
                    if (!view) return;
                    if (result == ManagedApplicationUpdateResult::scheduled) {
                        preparedUpdate.reset();
                        (void)view->backend_0.execute({.kind = Command::Kind::operation,
                            .text = product == "society" ? "Quit Society to finish the verified update." : "Applying the verified update…",
                            .id = product, .phase = AppsInstallPhase::installing});
                        return;
                    }
                    productUpdateInFlight = false;
                    const auto message = result == ManagedApplicationUpdateResult::recoveryRequired
                        ? "The update requires recovery. Open Society again to resume it."
                        : result == ManagedApplicationUpdateResult::busy
                        ? "Another update is already in progress."
                        : "This app or update cannot be safely managed on this device.";
                    (void)view->backend_0.execute({.kind = Command::Kind::operation, .text = message,
                        .id = product, .phase = AppsInstallPhase::failed});
                });
                if (result != ManagedApplicationUpdateResult::scheduled) return;
                auto *timer = new QTimer(accountWorker);
                timer->setInterval(1000);
                auto attempts = std::make_shared<int>(0);
                QObject::connect(timer, &QTimer::timeout, accountWorker,
                    [timer, attempts, gate, selected, targetVersion, weak, ui, &productUpdateInFlight,
                     &preparedUpdate, &updateOffers, &catalogue, &publish, &inspectUpdateTarget] {
                        std::error_code error;
                        const auto state = std::filesystem::symlink_status(gate / "transaction", error);
                        const bool pending = !error && (std::filesystem::exists(state) || std::filesystem::is_symlink(state));
                        if (pending && ++*attempts < 660) return;
                        const bool uncertain = pending || (error && error != std::errc::no_such_file_or_directory);
                        timer->stop(); timer->deleteLater();
                        (void)ui.post([weak, selected, targetVersion, uncertain, &productUpdateInFlight,
                                       &preparedUpdate, &updateOffers, &catalogue, &publish, &inspectUpdateTarget] {
                            const auto view = weak.lock();
                            if (!view) return;
                            productUpdateInFlight = false; preparedUpdate.reset();
                            const auto installed = inspectUpdateTarget(selected);
                            if (!uncertain && installed.version.toStdString() == targetVersion) {
                                updateOffers.remove(QString::fromStdString(selected.id));
                                catalogue.refresh(); publish();
                                (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                    .text = selected.name + " is up to date.", .id = selected.id, .phase = AppsInstallPhase::idle});
                            } else {
                                (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                    .text = uncertain ? "The update requires recovery. Open Society again to resume it."
                                                      : "The update was rolled back or could not be verified.",
                                    .id = selected.id, .phase = AppsInstallPhase::failed});
                            }
                        });
                    });
                timer->start();
            }, Qt::QueuedConnection);
        if (!queued) fail("The update worker is unavailable.");
    };
#endif
    std::function<void(const Command &)> dispatch;
    dispatch = [&](const Command &command) {
        if (!scope) return;
        const auto effect = scope->backend_0.execute(command);
        const auto id = QString::fromStdString(effect.productId);
        if (effect.kind == Effect::Kind::account) {
            if (!requestAccountView())
                (void)scope->backend_0.execute({.kind = Command::Kind::accountState});
            return;
        }
        if (effect.kind == Effect::Kind::refresh) { refresh(); return; }
        if (effect.kind == Effect::Kind::cancel && worker) {
#ifdef SOCIETY_NATIVE_UPDATES
            if (productUpdateInFlight && accountWorker && accountThread.isRunning()) {
                (void)QMetaObject::invokeMethod(accountWorker, [account, productId = effect.productId] {
                    for (const auto &[product, updates] : account->updates)
                        if (productId.empty() || product == productId)
                            (void)updates->execute(ProductUpdateController::Command::cancel);
                }, Qt::QueuedConnection);
                return;
            }
#endif
            QMetaObject::invokeMethod(worker, [installer] {
                if (installer->controller) (void)installer->controller->execute({.kind = AppsInstallCommand::Kind::cancel});
            }, Qt::QueuedConnection);
            return;
        }
#ifdef SOCIETY_NATIVE_UPDATES
        if (effect.kind == Effect::Kind::update) {
            const auto *candidate = findProductUpdateTarget(updateTargets, effect.productId);
            if (!candidate) { publish(); return; }
            const auto offer = updateOffers.value(id);
            const auto target = inspectUpdateTarget(*candidate);
            if (target.version.isEmpty()) { publish(); return; }
            if (productUpdateInFlight) {
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "Another update is in progress. Try again when it finishes.",
                    .id = effect.productId, .phase = AppsInstallPhase::failed});
                return;
            }
            if (target.version != initialUpdateVersions.value(id)) {
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "The installed version changed. Restart Society and try again.",
                    .id = effect.productId, .phase = AppsInstallPhase::failed});
                return;
            }
            if (!scope->backend_0.accountAuthenticated.get()) {
                const bool requested = scope->backend_0.accountReady.get() && requestAccountView();
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = requested ? "Sign in to Society, then try the update again."
                                      : "Society account is unavailable. Try again shortly.",
                    .id = effect.productId, .phase = AppsInstallPhase::failed});
                return;
            }
            if (target.running && candidate->id != "society") {
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "Quit " + candidate->name + " before updating, then try again.", .id = effect.productId,
                    .phase = AppsInstallPhase::failed});
                return;
            }
            if (preparedUpdate && preparedUpdate->product == candidate->id && target.version == offer.first &&
                !offer.second.isEmpty() && preparedUpdate->version == offer.second.toStdString()) {
                handoffUpdate(*preparedUpdate); return;
            }
            if (!accountWorker || !accountThread.isRunning()) {
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "Society account is unavailable. Try again shortly.", .id = effect.productId,
                    .phase = AppsInstallPhase::failed});
                return;
            }
            productUpdateInFlight = true;
            (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Checking for updates…",
                .id = effect.productId, .phase = AppsInstallPhase::checkingUpdate});
            const std::weak_ptr<View::Scope> weak = scope;
            const bool queued = QMetaObject::invokeMethod(accountWorker,
                    [account, weak, ui, productId = candidate->id, &productUpdateInFlight] {
                const auto found = account->updates.find(productId);
                if (!account->updateAuthenticated || found == account->updates.end() ||
                    !found->second->execute(ProductUpdateController::Command::checkAndPrepare))
                    (void)ui.post([weak, productId, &productUpdateInFlight] {
                        if (const auto view = weak.lock()) {
                            productUpdateInFlight = false;
                            (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                .text = "The update could not be started. Refresh and try again.",
                                .id = productId, .phase = AppsInstallPhase::failed});
                        }
                    });
            }, Qt::QueuedConnection);
            if (!queued) {
                productUpdateInFlight = false;
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "The update could not be started. Try again.", .id = effect.productId,
                    .phase = AppsInstallPhase::failed});
            }
            return;
        }
#endif
        if (effect.kind != Effect::Kind::install && effect.kind != Effect::Kind::open) return;
        catalogue.refresh();
        QVariantMap current;
        for (const auto &entry : catalogue.apps()) {
            const auto value = entry.toMap();
            if (value.value("id").toString() == id) { current = value; break; }
        }
        if (effect.kind == Effect::Kind::open) {
            if (effect.productId == "society") return;
            const auto path = current.value("path").toString();
            if (!current.value("installed").toBool() || path.isEmpty() || !openTarget(QUrl::fromLocalFile(path)))
                (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "The app could not be opened.",
                                               .id = effect.productId, .phase = AppsInstallPhase::openFailed});
            return;
        }
        if (current.value("installed").toBool() || !current.value("actionEnabled").toBool()) { publish(); return; }
        const auto release = catalogue.installRelease(id);
        if (release.isEmpty()) {
            (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                .text = "In-app installation is unavailable for this distribution.",
                .id = effect.productId, .phase = AppsInstallPhase::failed});
            return;
        }
        if (!worker) return;
        (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Preparing app…",
                                       .id = effect.productId, .phase = AppsInstallPhase::downloading});
        const std::weak_ptr<View::Scope> weak = scope;
        QMetaObject::invokeMethod(worker, [installer, release, id, weak, ui] {
            installer->productId = id;
            if (!installer->controller || !installer->controller->execute({.kind = AppsInstallCommand::Kind::start, .release = release}))
                (void)ui.post([weak, id] {
                    if (const auto live = weak.lock())
                        (void)live->backend_0.execute({.kind = Command::Kind::operation, .text = "The app installation could not be started.",
                                                      .id = id.toStdString(), .phase = AppsInstallPhase::failed});
                });
        }, Qt::QueuedConnection);
    };

    (void)host.set_application_activity_handler([&](bool active) { if (active) refresh(); });
    const auto result = host.run({
        .opened = [&] {
            auto view = host.mount_widgets([&](ii::gui::WidgetBuilder &builder) -> ii::core::Result<void> {
                auto root = builder.zstack({}, "apps010-root", {.alignment = ii::gui::StackAlignment::stretch});
                if (!root) return std::unexpected(root.error());
                auto loop = builder.event_loop();
                if (!loop) return std::unexpected(loop.error());
                const auto pump = loop->get().every(std::chrono::milliseconds(20), [&] {
                    if (qtPumping) return;
                    qtPumping = true;
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                    qtPumping = false;
                });
                if (!pump) throw std::runtime_error("Cannot schedule the Society Qt event bridge");
                qtPump.emplace(pump.token);
                accountModel = std::make_shared<iisacc::accounts::presentation::AccountViewModel>(
                    iisacc::accounts::presentation::coreCooldownScheduler(loop->get().sender()));
                accountModel->setActions(appsAccountActions(dispatchAccount));
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
                photoView.emplace(society::native::makeNativePhotoView([&,ui](std::string source,std::uint32_t width,std::uint32_t height,
                                                                                 society::native::PhotoPreviewResolver::Completion done) {
                    auto completion=std::make_shared<society::native::PhotoPreviewResolver::Completion>(std::move(done));
                    const bool queued=accountWorker && accountThread.isRunning() && QMetaObject::invokeMethod(accountWorker,
                        [account,source=std::move(source),width,height,completion,ui] {
                            if (!account->storage) {
                                (void)ui.post([completion] {if (*completion) (*completion)({});}); return;
                            }
                            account->storage->loadPreview(source,width,height,[completion,ui](auto image) {
                                (void)ui.post([completion,image=std::move(image)] {if (*completion) (*completion)(image);});
                            });
                        },Qt::QueuedConnection);
                    if (!queued && *completion) (*completion)({});
                }));
                iiPhotoLibrary::presentation::PhotoActions photoActions;
                photoActions.connect=[&] { (void)dispatchStorage([](auto &service){service.photoConnect();}); };
                photoActions.refresh=[&] { (void)dispatchStorage([](auto &service){service.photoRefresh();}); };
                photoActions.addFiles=[&](const auto &paths) { (void)dispatchStorage([paths](auto &service){service.photoAdd(paths);}); };
                photoActions.use=[&](auto action,std::string_view id) {
                    (void)dispatchStorage([action,id=std::string(id)](auto &service){service.photoUse(action,id);});
                };
                photoActions.prioritize=[&](const auto &keys) { (void)dispatchStorage([keys](auto &service){service.photoPrioritize(keys);}); };
                photoActions.previewChanged=[weak=std::weak_ptr(photoView->previews)](std::string_view source) {
                    if (auto resolver=weak.lock()) resolver->invalidate(source);
                };
                photoActions.pickFiles=[&] {
                    ii::gui::FileDialogOptions options;
                    options.mode=ii::gui::FileDialogMode::open; options.title="Add photos"; options.multiple=true;
                    const std::weak_ptr<iiPhotoLibrary::presentation::PhotoViewModel> weak=photoView->model;
                    (void)host.choose_file(std::move(options),[weak](ii::core::Result<ii::gui::FileDialogSelection> result) {
                        if (auto model=weak.lock(); model && result && !result->canceled) (void)model->dropFiles(result->paths);
                    });
                };
                photoView->model->setActions(std::move(photoActions));
#endif
                auto storageSource = ii::gui::compiled_view_source([&](ii::gui::WidgetBuilder &widgets) {
                    return StorageView::build(widgets, {}, [&](StorageView::Scope &value) {
                        auto &model = value.backend_0;
                        model.storageIconSource = *iconSource;
                        model.networkEnabled = true;
                        model.onPairingQrChanged=[&model](const std::string &link) {model.pairingImage.set(pairingRaster(link));};
                        model.onCopyPairingLink=[](const std::string &link) {(void)ii::gui::write_clipboard({.text=link});};
                        model.onAccountRequested=[&] {dispatch({.kind=Command::Kind::accountAction});};
                        model.setStorageSections(storageSections);
                        if (openGenerationHistory)
                            model.activateStorageSection(iiSocietyContainer::storeSectionKey(
                                iiSocietyContainer::StoreSection::GenerationHistory).toStdString());
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
                        model.photoSource=photoView->source;
                        model.photoAvailable.set(true);
                        model.onPhotoVisibilityChanged=[&](bool visible) {
                            if (visible) photoView->model->show(); else photoView->model->hide();
                            (void)dispatchStorage([visible](auto &service){service.setPhotoVisible(visible);});
                        };
                        model.onContainerChanged=[&](const std::string &container) {
                            if (storageScope) storageScope->backend_0.setModelCards({},{});
                            (void)photoView->model->update.send({});
                            (void)dispatchStorage([container](auto &service){service.setContainer(container);});
                        };
                        model.modelAction=[&](const std::string &id) {
                            return [&,id] { (void)dispatchStorage([id](auto &service){service.activateModel(id);}); };
                        };
#endif
                        model.onSearchChanged = [&](const std::string &text) {
                            if (scope) (void)scope->backend_0.execute({.kind = Command::Kind::storageSearch, .text = text});
                        };
                        model.storageSectionAction = [&](const std::string &id) {
                            return [&, id] {
                                if (!storageScope) return;
                                storageScope->backend_0.activateStorageSection(id);
                                if (scope) (void)scope->backend_0.execute({.kind = Command::Kind::storageSearch,
                                    .text = storageScope->backend_0.searchDraft.get()});
                            };
                        };
                        if (scope) model.resizeStorage(scope->backend_0.viewportWidth.get(), scope->backend_0.bodyHeight.get());
                        model.onOpenFile = [](const std::string &path) { return society::native::openNativeFile(path); };
                        model.onRevealFile = [](const std::string &path) { return society::native::revealNativeFile(path); };
                        model.onShareFiles = [](const std::vector<std::string> &paths) { return society::native::shareNativeFiles(paths); };
                        model.onCopyFiles = [](const std::vector<std::string> &paths)->std::optional<std::string> {
                            auto result=ii::gui::write_clipboard({.files=paths});
                            if (!result) return result.error().message;
                            return {};
                        };
                        // Previews decode on a pool thread; the model drops results for rows no longer shown.
                        model.onThumbnails = [&](std::vector<std::pair<std::string, std::string>> items) {
                            if (!storageScope) return;
                            const std::weak_ptr<StorageView::Scope> weak = storageScope;
                            QThreadPool::globalInstance()->start([ui, weak, items = std::move(items)] {
                                const iiSocietyContainer::PreviewCache cache;
                                for (const auto &[id, path] : items) {
                                    if (weak.expired()) return;
                                    auto image = thumbnailRaster(cache, path);
                                    if (!image) continue;
                                    (void)ui.post([weak, id, image = std::move(image)]() mutable {
                                        if (const auto live = weak.lock()) live->backend_0.setGridThumbnail(id, std::move(image));
                                    });
                                }
                            });
                        };
                        model.onReadFiles = [](std::vector<std::string> &paths)->std::optional<std::string> {
                            auto result=ii::gui::read_clipboard();
                            if (!result) return result.error().message;
                            paths=std::move(result->files); return {};
                        };
                        model.onChooseFiles = [&] {
                            if (!storageScope) return;
                            ii::gui::FileDialogOptions options;
                            options.mode = ii::gui::FileDialogMode::open; options.title = "Import files"; options.multiple = true;
                            const std::weak_ptr<StorageView::Scope> weak = storageScope;
                            const auto started = host.choose_file(std::move(options), [weak](ii::core::Result<ii::gui::FileDialogSelection> result) {
                                const auto live = weak.lock(); if (!live) return;
                                if (!result) live->backend_0.fileChooserFailed(result.error().message);
                                else live->backend_0.filesChosen(result->canceled ? std::vector<std::string>{} : result->paths);
                            });
                            if (!started) storageScope->backend_0.fileChooserFailed(started.error().message);
                        };
                        model.onChooseModels = [&] {
                            if (!storageScope) return;
                            ii::gui::FileDialogOptions options;
                            options.mode = ii::gui::FileDialogMode::open; options.title = "Import models"; options.multiple = true;
                            options.filters = {{"Safetensors", {"safetensors", "safetensor"}}};
                            const std::weak_ptr<StorageView::Scope> weak = storageScope;
                            const auto started = host.choose_file(std::move(options), [weak](ii::core::Result<ii::gui::FileDialogSelection> result) {
                                const auto live = weak.lock(); if (!live) return;
                                if (!result) live->backend_0.modelChooserFailed(result.error().message);
                                else live->backend_0.modelsChosen(result->canceled ? std::vector<std::string>{} : result->paths);
                            });
                            if (!started) storageScope->backend_0.modelChooserFailed(started.error().message);
                        };
                        auto childLoop = widgets.event_loop();
                        if (!childLoop) { model.backendError("The Storage event loop is unavailable"); return; }
                        auto session = std::make_shared<StorageSession>(childLoop->get(), model);
                        model.retainServices(session);
                        const std::weak_ptr<StorageSession> weak = session;
                        const auto address = storageSocketPath();
                        model.onReconnect = [weak, &model, address] {
                            const auto session = weak.lock(); if (!session) return;
                            session->connection.close();
                            if (address.empty()) { model.backendError("Cannot locate the Society backend"); return; }
                            if (auto result = session->connection.connect(address); !result) model.backendError(result.error());
                        };
                        if (storageRequested) model.onReconnect();
                    }, &storageScope);
                });
                auto apps = View::build_window_content(builder, *root, [&](View::Scope &value) {
                auto &vm = value.backend_0;
                vm.iconSource = *iconSource;
                vm.storageSource = storageSource;
                vm.version.set(std::string("Society ") + SOCIETY_APP_VERSION);
                vm.accountLabel.set(accountStrings->get("account.sign_in"));
                vm.showAll = [&] { dispatch({.kind = Command::Kind::all}); };
                vm.showInstalled = [&] { dispatch({.kind = Command::Kind::installed}); };
                vm.searchChanged = [&](const std::string &text) {
                    if (!scope || scope->backend_0.appsPage.get()) dispatch({.kind = Command::Kind::search, .text = text});
                    else {
                        (void)scope->backend_0.execute({.kind = Command::Kind::storageSearch, .text = text});
                        if (storageScope) { storageScope->backend_0.searchEdited(text); storageScope->backend_0.search(); }
                    }
                };
                vm.showAppsPage = [&] { if (storageScope) storageScope->backend_0.setStorageVisible(false); dispatch({.kind = Command::Kind::appsPage}); };
                vm.showStoragePage = [&] {
                    dispatch({.kind = Command::Kind::storagePage});
                    if (storageScope) storageScope->backend_0.setStorageVisible(true);
                    if (!storageRequested) {
                        storageRequested = true;
                        if (storageScope && storageScope->backend_0.onReconnect) storageScope->backend_0.onReconnect();
                    }
                };
                vm.selectProduct = [&](const std::string &id) {
                    return [&, id] { dispatch({.kind = Command::Kind::select, .text = id}); };
                };
                vm.primaryAction = [&] { dispatch({.kind = Command::Kind::primaryAction}); };
                vm.retryCatalogue = [&] { dispatch({.kind = Command::Kind::refresh}); };
                vm.openAccount = [&] { dispatch({.kind = Command::Kind::accountAction}); };
                vm.dragWindow = [&](const ii::gui::WidgetInput &input) -> ii::core::Result<bool> {
                    if (input.kind != ii::gui::WidgetInputKind::pointer_down || !(input.buttons & 1u)) return false;
#if defined(__APPLE__)
                    if (auto result = host.begin_window_drag(); !result) return std::unexpected(result.error());
                    return true;
#else
                    return false;
#endif
                };
                vm.clearNotifications = [&] { dispatch({.kind = Command::Kind::clearNotifications}); };
                vm.dismissNotification = [&](const std::string &id) {
                    return [&, id] { dispatch({.kind = Command::Kind::dismissNotification, .id = id}); };
                };
                vm.openNotifications = [&] {
                    if (!mounted) return;
                    const auto anchor = mounted->find("apps010-notifications");
                    const auto popup = mounted->find("apps010-notifications-popover");
                    if (!anchor || !popup) return;
                    const auto state = popup->snapshot();
                    if (!state) return;
                    if (state->opened) (void)popup->close_popup();
                    else (void)popup->open_for(*anchor, 0, 22);
                };
                }, &scope);
                if (!apps) return apps;
                if (auto accountView = buildAppsAccountView(builder, *root, accountModel, accountStrings); !accountView)
                    return accountView;
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
                if (questionModel) {
                    auto slot = builder.content_host(*root, "apps010-agent-questions-host", {});
                    if (!slot) return std::unexpected(slot.error());
                    if (auto passthrough = slot->set_content_input_passthrough(true); !passthrough) return passthrough;
                    return slot->set_content([model = questionModel](ii::gui::WidgetBuilder &child) {
                        const auto factories = lvui::native::BackendFactories{}.with<question::NativeQuestionBackend>(
                            [model] { return question::NativeQuestionBackend(model); });
                        return lvui_generated::UserQuestionsSheet::build(child, {}, {}, nullptr, factories);
                    });
                }
#endif
                return {};
            }, View::appearance());
            if (!view) throw std::runtime_error(view.error().message);
            mounted.emplace(std::move(*view));
            if (openGenerationHistory && scope && scope->backend_0.showStoragePage)
                scope->backend_0.showStoragePage();
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
            if (mcpLifetime && questionInbox) {
                const auto selectedDrive = [&]() -> std::optional<iiSocietyContainer::SocietyDrive> {
                    if (!storageScope) return {};
                    const auto root = QString::fromStdString(storageScope->backend_0.activeContainer.get());
                    return root.isEmpty() ? std::nullopt : iiSocietyContainer::SocietyDrive::inspect(root);
                };
                SocietyMcpNavigation navigation;
                navigation.status = [&, selectedDrive] {
                    const auto drive = selectedDrive();
                    if (!drive) return QJsonObject{{"has_drive", false}, {"contents_available", false}};
                    const auto relative = QString::fromStdString(storageScope->backend_0.path.get());
                    const auto current = drive->resolvePath(relative);
                    QJsonArray sections;
                    for (const auto section : drive->sections())
                        sections.append(QJsonObject{{"key", iiSocietyContainer::storeSectionKey(section)},
                            {"name", iiSocietyContainer::storeSectionName(section)}, {"path", drive->sectionPath(section)}});
                    const bool ready = drive->isReady();
                    return QJsonObject{{"has_drive", true}, {"root_path", drive->rootPath()}, {"current_path", current},
                        {"identifier", drive->identifier()}, {"at_root", current == drive->rootPath()},
                        {"busy", false}, {"contents_available", ready}, {"mirror_pending", !ready},
                        {"sections", sections}, {"error", QString{}}};
                };
                navigation.openSection = [&, selectedDrive](const QString &key) -> QString {
                    const auto drive = selectedDrive();
                    if (!drive || !drive->isReady() || !storageScope || !scope)
                        return QStringLiteral("The Society Storage view is not ready.");
                    for (const auto section : drive->sections()) {
                        if (iiSocietyContainer::storeSectionKey(section) != key) continue;
                        if (!QFileInfo(drive->sectionPath(section)).isDir()) return QStringLiteral("The section is unavailable.");
                        scope->backend_0.showStoragePage();
                        storageScope->backend_0.activateStorageSection(key.toStdString());
                        return {};
                    }
                    return QStringLiteral("Unknown drive section.");
                };
                navigation.navigate = [&, selectedDrive](const QString &path) -> QString {
                    const auto drive = selectedDrive();
                    if (!drive || !drive->isReady() || !storageScope || !scope)
                        return QStringLiteral("The Society Storage view is not ready.");
                    const QFileInfo info(path);
                    if (!info.isAbsolute() || !info.isDir() || !info.isReadable()) return QStringLiteral("This folder is unavailable.");
                    const auto canonical = info.canonicalFilePath();
                    const auto section = drive->sectionForPath(canonical);
                    if (!section) return QStringLiteral("This folder is outside the drive sections.");
                    if (*section == iiSocietyContainer::StoreSection::GenerationHistory &&
                        canonical != drive->sectionPath(*section))
                        return QStringLiteral("Generation History contains generated images without folders.");
                    const auto relative = drive->relativePath(canonical);
                    if (relative.isEmpty()) return QStringLiteral("This folder is unavailable.");
                    scope->backend_0.showStoragePage();
                    if (!storageScope->backend_0.navigateRelative(relative.toStdString()))
                        return QStringLiteral("The section cannot be opened.");
                    return {};
                };
                navigation.refresh = [&, selectedDrive]() -> QString {
                    if (!selectedDrive() || !storageScope) return QStringLiteral("The Society Storage view is not ready.");
                    storageScope->backend_0.refresh(); return {};
                };
                installNativeSocietyMcp(std::move(navigation), mcpLifetime.get(), questionInbox);
            }
#endif
            publish();
            societyRuntime.setApplicationState(Qt::ApplicationActive);
            // Opt-in startup evidence lets the packaged-runtime probe verify
            // that the native LVUI content was mounted without depending on
            // the removed QML bootstrap or exposing test controls in the UI.
            if (qEnvironmentVariableIsSet("SOCIETY_STARTUP_TRACE")) {
                std::fputs("society.native.apps.ready\n", stderr);
                std::fflush(stderr);
            }

            accountWorker = new QObject;
            accountWorker->moveToThread(&accountThread);
            QObject::connect(&accountThread, &QThread::finished, accountWorker, &QObject::deleteLater);
            const std::weak_ptr<View::Scope> accountView = scope;
            const std::weak_ptr<iisacc::accounts::presentation::AccountViewModel> accountPresentation = accountModel;
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
            const std::weak_ptr<StorageView::Scope> storagePresentation=storageScope;
            const std::weak_ptr<iiPhotoLibrary::presentation::PhotoViewModel> photos=photoView->model;
#endif
            QObject::connect(&accountThread, &QThread::started, accountWorker, [accountWorker, account, accountView, accountPresentation, accountStrings, ui
#ifdef SOCIETY_NATIVE_UPDATES
                ,updateTargets,initialUpdateVersions,&updateOffers,&preparedUpdate,&productUpdateInFlight,&publish,&handoffUpdate
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
                ,storagePresentation,photos
#endif
            ] {
                try {
                    // The default controller uses the same encrypted group
                    // session store and device identity as SocietyDaemon. On a
                    // fresh installation the SDK creates its default logical
                    // store; an existing or invalid selection is never replaced.
                    QString storageError;
                    (void)iiSocietyContainer::ApplicationStorage::openForApplication(
                        QStringLiteral("com.iisacc.society"), &storageError);
                    auto *controller = new AccountController(accountWorker);
                    // A settled, signed-in license decision becomes a local
                    // notification. Tokens never leave this worker thread.
                    QObject::connect(controller->manager()->licenseManager(), &iisacc::accounts::LicenseManager::changed,
                        accountWorker, [controller, accountView, ui] {
                            auto *manager = controller->manager();
                            auto *licenses = manager->licenseManager();
                            if (licenses->busy() || !manager->isAuthenticated()) return;
                            using State = society::notifications::AppsLicenseState;
                            const bool decided = !licenses->authorizationToken().isEmpty();
                            for (const auto &[id, name] : {std::pair{"congregation", "Congregation"}, std::pair{"dreamscapes", "Dreamscapes"}}) {
                                const auto state = licenses->allows(QString::fromLatin1(id)) ? State::licensed
                                    : decided ? State::notOwned : State::unavailable;
                                (void)ui.post([accountView, id = std::string(id), name = std::string(name), state] {
                                    if (auto view = accountView.lock())
                                        (void)view->backend_0.execute({.kind = Command::Kind::license, .text = name, .id = id, .license = state});
                                });
                            }
                        });
                    // Verified local tokens are used first; the service is asked
                    // only when no valid token exists for this account and device.
                    QObject::connect(controller->manager(), &iisacc::accounts::AccountManager::authenticatedChanged, accountWorker,
                        [controller] { if (controller->manager()->isAuthenticated()) (void)controller->manager()->licenseManager()->ensure(); });
#ifdef SOCIETY_NATIVE_UPDATES
                    for (const auto &target : updateTargets) {
                        const auto initialVersion = initialUpdateVersions.value(QString::fromStdString(target.id));
                        if (initialVersion.isEmpty()) continue;
                        auto feed = std::make_unique<SocietyAccountUpdateFeed>(controller->manager());
                        account->updates[target.id] = new ProductUpdateController(std::move(feed), target.id,
                            initialVersion.toStdString(),
                            [accountWorker, account, accountView, ui, &updateOffers, &preparedUpdate, &productUpdateInFlight, &publish, &handoffUpdate]
                            (ProductUpdateSnapshot update) {
                                using Phase = ProductUpdateSnapshot::Phase;
                                if (update.phase == Phase::failed && update.latestVersion.empty() && account->updateAuthenticated) {
                                    const auto generation = ++account->updateRetryGeneration[update.product];
                                    QTimer::singleShot(30000, accountWorker, [account, product = update.product, generation] {
                                        const auto found = account->updates.find(product);
                                        if (account->updateAuthenticated && account->updateChecked && found != account->updates.end() &&
                                            account->updateRetryGeneration[product] == generation)
                                            (void)found->second->execute(ProductUpdateController::Command::check);
                                    });
                                } else if (update.phase != Phase::failed) {
                                    ++account->updateRetryGeneration[update.product];
                                }
                                (void)ui.post([accountView, update = std::move(update), &updateOffers, &preparedUpdate,
                                               &productUpdateInFlight, &publish, &handoffUpdate] {
                                    const auto view = accountView.lock();
                                    if (!view) return;
                                    const auto id = QString::fromStdString(update.product);
                                    using Phase = ProductUpdateSnapshot::Phase;
                                    if (update.phase == Phase::available) {
                                        updateOffers.insert(id, {QString::fromStdString(update.currentVersion),
                                                                 QString::fromStdString(update.latestVersion)});
                                        if (preparedUpdate && preparedUpdate->product == update.product) preparedUpdate.reset();
                                        publish(); return;
                                    }
                                    if (update.phase == Phase::current) {
                                        updateOffers.remove(id);
                                        if (preparedUpdate && preparedUpdate->product == update.product) preparedUpdate.reset();
                                        if (productUpdateInFlight) {
                                            productUpdateInFlight = false;
                                            (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                                .text = "This app is already up to date.", .id = update.product,
                                                .phase = AppsInstallPhase::idle});
                                        }
                                        publish(); return;
                                    }
                                    if (update.phase == Phase::prepared) {
                                        preparedUpdate = update.application;
                                        handoffUpdate(*preparedUpdate); return;
                                    }
                                    if (update.phase == Phase::checking && productUpdateInFlight) {
                                        (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                            .text = update.message, .id = update.product, .phase = AppsInstallPhase::checkingUpdate});
                                    } else if (update.phase == Phase::downloading || update.phase == Phase::verifying) {
                                        (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                            .text = update.message, .id = update.product,
                                            .phase = update.phase == Phase::downloading ? AppsInstallPhase::downloading : AppsInstallPhase::verifying});
                                    } else if (update.phase == Phase::failed && productUpdateInFlight) {
                                        productUpdateInFlight = false;
                                        (void)view->backend_0.execute({.kind = Command::Kind::operation, .text = update.message,
                                            .id = update.product, .phase = AppsInstallPhase::failed});
                                    } else if (update.phase == Phase::cancelled) {
                                        productUpdateInFlight = false;
                                        (void)view->backend_0.execute({.kind = Command::Kind::operation, .text = update.message,
                                            .id = update.product, .phase = AppsInstallPhase::idle});
                                        publish();
                                    }
                                });
                            }, std::filesystem::path(target.path), accountWorker);
                    }
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
                    account->storage=new NativeStorageServices(controller,[storagePresentation,photos,ui](NativeStorageServices::Snapshot snapshot) {
                        (void)ui.post([storagePresentation,photos,snapshot=std::move(snapshot)]() mutable {
                            const auto view=storagePresentation.lock();
                            if (!view || view->backend_0.activeContainer.get()!=snapshot.container) return;
                            view->backend_0.setModelCards(std::move(snapshot.models),std::move(snapshot.status));
                            view->backend_0.setModelCategories(std::move(snapshot.categories));
                            if (auto model=photos.lock()) (void)model->update.send(snapshot.photos);
                        });
                    },[storagePresentation,ui](std::string container,std::string path,bool directory) {
                        (void)ui.post([storagePresentation,container=std::move(container),path=std::move(path),directory] {
                            const auto view=storagePresentation.lock();
                            if (!view || view->backend_0.activeContainer.get()!=container) return;
                            if (directory) view->backend_0.navigateModelFolder(path);
                            else if (const auto failure=society::native::openNativeFile(path)) view->backend_0.activity.set(*failure);
                        });
                    },[storagePresentation,photos,ui](std::string container,iiPhotoLibrary::presentation::PhotoUse action,std::vector<std::string> paths) {
                        (void)ui.post([storagePresentation,photos,container=std::move(container),action,paths=std::move(paths)] {
                            const auto view=storagePresentation.lock();
                            if (!view || view->backend_0.activeContainer.get()!=container || paths.empty()) return;
                            std::string error;
                            if (action==iiPhotoLibrary::presentation::PhotoUse::open) {
                                if (const auto failure=society::native::openNativeFile(paths.front())) error=*failure;
                            } else if (action==iiPhotoLibrary::presentation::PhotoUse::copy) {
                                auto result=ii::gui::write_clipboard({.files=paths});
                                if (!result) error=result.error().message;
                            }
                            if (auto model=photos.lock()) model->status.set(error.empty() && action==iiPhotoLibrary::presentation::PhotoUse::copy
                                ? "Photo originals copied." : error);
                        });
                    },[ui](std::function<void()> task) { return bool(ui.post(std::move(task))); },accountWorker);
#endif
                    account->adapter = new AppsAccountAdapter(controller->manager(),
                        [accountView, accountPresentation, accountStrings, ui
#ifdef SOCIETY_NATIVE_UPDATES
                         ,account,controller,&updateOffers,&preparedUpdate,&productUpdateInFlight,&publish
#endif
                        ](AppsAccountAdapter::Snapshot snapshot) {
#ifdef SOCIETY_NATIVE_UPDATES
                            account->updateAuthenticated = snapshot.authenticated;
                            if (snapshot.authenticated && !account->updates.empty() && !account->updateChecked &&
                                controller->manager()->deviceInfo().value("id").toString().size() == 64) {
                                account->updateChecked = true;
                                for (const auto &[product, updates] : account->updates)
                                    (void)updates->execute(ProductUpdateController::Command::check);
                            } else if (!snapshot.authenticated && account->updateChecked) {
                                account->updateChecked = false;
                                for (const auto &[product, updates] : account->updates) {
                                    ++account->updateRetryGeneration[product];
                                    (void)updates->execute(ProductUpdateController::Command::cancel);
                                }
                                (void)ui.post([accountView, &updateOffers, &preparedUpdate, &productUpdateInFlight, &publish] {
                                    if (!accountView.lock()) return;
                                    updateOffers.clear(); preparedUpdate.reset(); productUpdateInFlight = false; publish();
                                });
                            }
#endif
                            (void)ui.post([accountView, accountPresentation, accountStrings, snapshot = std::move(snapshot)] {
                                if (auto model = accountPresentation.lock()) (void)model->update.send(snapshot);
                                if (auto view = accountView.lock())
                                    (void)view->backend_0.execute({.kind = Command::Kind::accountState,
                                        .text = accountStrings->get(snapshot.authenticated ? "account.title" : "account.sign_in"),
                                        .accountReady = true, .accountAuthenticated = snapshot.authenticated});
                            });
                        }, [ui](std::string address) {
                            (void)ui.post([address = std::move(address)] { (void)ii::gui::open_external_url(address); });
                        }, accountWorker);
                } catch (...) {
                    (void)ui.post([accountView] {
                        if (auto view = accountView.lock())
                            (void)view->backend_0.execute({.kind = Command::Kind::accountState});
                    });
                }
            });
            accountThread.start();

            worker = new QObject;
            worker->moveToThread(&installerThread);
            QObject::connect(&installerThread, &QThread::finished, worker, &QObject::deleteLater);
            const std::weak_ptr<View::Scope> weak = scope;
            QObject::connect(&installerThread, &QThread::started, worker, [&, weak, ui, installer] {
                installer->controller = new AppInstallController(worker);
#ifdef SOCIETY_UNINSTALL_INVENTORY
                if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) startInventoryRecording(worker);
#endif
                QObject::connect(installer->controller, &AppInstallController::stageChanged, worker,
                    [weak, ui, installer](AppInstallController::Stage stage, int percent, const QString &message) {
                        const auto id = installer->productId.toStdString();
                        auto description = message.toStdString();
                        if (stage == AppInstallController::Stage::downloading && percent > 0)
                            description += " · " + std::to_string(percent) + "%";
                        const auto phase = stage == AppInstallController::Stage::downloading ? AppsInstallPhase::downloading
                            : stage == AppInstallController::Stage::verifying ? AppsInstallPhase::verifying : AppsInstallPhase::installing;
                        (void)ui.post([weak, id, description, phase] {
                            if (const auto live = weak.lock())
                                (void)live->backend_0.execute({.kind = Command::Kind::operation, .text = description, .id = id, .phase = phase});
                        });
                    });
                QObject::connect(installer->controller, &AppInstallController::completed, worker,
                    [&, weak, ui, installer](const QString &message, bool installed, bool cancelled) {
                        const auto id = installer->productId.toStdString();
                        const auto text = message.toStdString();
                        const auto phase = cancelled || installed ? AppsInstallPhase::idle : AppsInstallPhase::failed;
                        (void)ui.post([&, weak, id, text, phase] {
                            if (const auto live = weak.lock()) {
                                (void)live->backend_0.execute({.kind = Command::Kind::operation, .text = text, .id = id, .phase = phase});
                                refresh();
                            }
                        });
                    });
#ifdef SOCIETY_LIFECYCLE_GATE
                if (!lifecycleRoot.isEmpty()) {
                    const auto channel = society::uninstall::installSocietyShutdownChannel(worker, lifecycleRoot,
                        static_cast<quint64>(QCoreApplication::applicationPid()), [ui, &host] {
                            (void)ui.post([&host] { (void)host.request_close(); });
                        });
                    if (!channel.ok) {
                        initializationFailed.store(true);
                        (void)ui.post([&host] { (void)host.request_close(); });
                    }
                }
#endif
            });
            installerThread.start();
        },
        .resized = [&](ii::gui::Size size) {
            if (scope) (void)scope->backend_0.execute({.kind = Command::Kind::resize, .width = size.width, .height = size.height});
            if (storageScope) storageScope->backend_0.resizeStorage(size.width, std::max(0.0, size.height - 56.0));
        }
    });
#if defined(SOCIETY_WITH_LOCAL_MCP) && defined(SOCIETY_NATIVE_QUESTION_PRESENTER)
    // Closing the inbox cancels question waiters; destroying the bridge then
    // cancels queued actions before the presentation models leave scope.
    if (questionInbox) questionInbox->close();
    mcpLifetime.reset();
#endif
    if (qtPump) qtPump->cancel();
    // Drain the helper before releasing the managed-application lease. Once
    // the native host has stopped, Qt must drive this final completion itself.
    QEventLoop runtimeDrain;
    QObject::connect(societyRuntime.helper(), &iiSocietyHelper::Helper::stopFinished,
                     &runtimeDrain, &QEventLoop::quit);
    societyRuntime.stop();
    if (societyRuntime.helper()->isStopping()) runtimeDrain.exec();
    if (accountModel) accountModel->setActions({});
    if (accountThread.isRunning()) {
        accountThread.quit();
        accountThread.wait();
    }
    accountWorker = nullptr;
    if (installerThread.isRunning()) {
        QMetaObject::invokeMethod(worker, [installer] { if (installer->controller) (void)installer->controller->execute({.kind = AppsInstallCommand::Kind::cancel}); },
                                  Qt::BlockingQueuedConnection);
        installerThread.quit();
        installerThread.wait();
    }
    if (!result || initializationFailed.load()) {
        QTextStream(stderr) << (result ? QStringLiteral("Society could not initialize its lifecycle channel.")
                                      : QString::fromStdString(result.error().message)) << Qt::endl;
        return 1;
    }
    return 0;
}
