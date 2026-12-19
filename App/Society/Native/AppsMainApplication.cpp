#if defined(IISACC_FIRST_LAUNCH_ENABLED)
#include "../../FirstLaunchMetrics.h"
#endif
#include "AppsMainApplication.h"
#include "Shared/InstalledProductName.h"
#include "AppsCatalogueProjection.h"
#include "AppsMainAgentCatalog.h"
#include "AppsAccountAdapter.h"
#include "AppsAccountView.h"
#include "AppsMain.generated.h"
#include "StorageMain.generated.h"
#include "NativeFilesSession.h"
#if defined(Q_OS_IOS)
#include "NativeEmbeddedFilesSession.h"
#include "Daemon/BackendRuntime.h"
#include <unistd.h>
#endif
#include "NativeFileOpen.h"
#include "ThumbnailWorker.h"
#include "NativeThumbnailBinding.h"
#if defined(_WIN32)
#include "NativeWindowsDaemon.h"
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
#include "NativePhotoView.h"
#include "NativeStorageServices.h"
#endif
#include "Society/Drive/StorageNavigation.h"
#include "Society/Files/DirectoryLocation.h"
#include "Society/Files/ModelBackendClient.h"
#include "Society/Network/PairingQr.h"
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
#include "Society/Network/ClientReplication.h"
#include "Society/Network/NetworkDriveController.h"
#endif
#include "Shared/LocalBackendAddress.h"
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
#if defined(Q_OS_MACOS)
#include "NativeProductRemoval.h"
#endif
#include "Society/Updates/ProductUpdateController.h"
#include "Society/Updates/ProductUpdateTargets.h"
#include "Society/Updates/SocietyAccountUpdateFeed.h"
#include "Society/Updates/ManagedApplicationUpdate.h"
#include "Society/Updates/ManagedApplicationWorker.h"
#include "Society/Updates/UserReleaseSource.h"
#include <iiUpdateManager/MacBundleTrust.h>
#include <QTimer>
#endif

#include <iiGUI>
#include <iiGUI/CompiledViewSource.h>
#include <iiAccountManager/CoreCooldown.h>
#include <ApplicationStorage.h>
#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QDateTime>
#include <QDesktopServices>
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
#include <QMap>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QSettings>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QThreadPool>
#include <iiSocietyContainer>
#include <QVersionNumber>

#include <algorithm>
#include <atomic>
#include <utility>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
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
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif

// The resource is linked from the existing catalogue adapter library. Referencing
// it explicitly prevents static linkers from discarding the bundled artwork.
static void initializeAppsResources() { Q_INIT_RESOURCE(NativeAppsAssets); Q_INIT_RESOURCE(WorkspaceIcons); }

namespace {

// Opt-in diagnostics report only initialization stages, never account data.
void traceAccountStartup(const char *stage) {
    if (!qEnvironmentVariableIsSet("SOCIETY_STARTUP_TRACE")) return;
    std::fputs(stage, stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}
// Diagnostics intentionally match fixed SDK errors and never emit paths,
// account details, OS-localized descriptions, or other arbitrary data.
void traceAccountStorageFailure(const QString &error) {
    const std::pair<const char *, const char *> categories[] = {
        {"Configure SocietyAppGroup and the matching App Group entitlement.", "group_config"},
        {"This app needs the Society App Group entitlement.", "group_entitlement"},
        {"The shared application container is unavailable or redirected.", "group_unavailable"},
        {"The iisacc shared storage root must be an absolute canonical directory.", "root_invalid"},
        {"The shared storage parent is unavailable.", "root_parent"},
        {"The shared storage root or parent is redirected or is not a directory.", "root_redirected"},
        {"The iisacc shared storage directory could not be prepared safely.", "root_prepare"},
        {"The shared application group must be an existing canonical directory.", "group_invalid"},
        {"Application-owned storage must stay inside the entitled shared App Group.", "group_boundary"},
        {"The shared storage ownership lock is unavailable.", "lock_unavailable"},
        {"Another application is preparing shared storage.", "lock_busy"},
        {"Invalid shared storage path.", "path_invalid"},
        {"The shared storage directory could not be created.", "path_create"},
        {"The shared storage path is redirected or has conflicting contents.", "path_conflict"},
        {"The shared storage registration could not be committed.", "registration_commit"},
        {"The shared storage registration is unreadable.", "registration_unreadable"},
        {"The shared storage registration is invalid or unsupported.", "registration_invalid"},
        {"The registered shared disk identity or owner changed.", "registration_identity"},
        {"No shared Society storage has been prepared.", "not_prepared"},
        {"Use a valid application identifier.", "application_invalid"}
    };
    if (!qEnvironmentVariableIsSet("SOCIETY_STARTUP_TRACE")) return;
    for (const auto &[message, category] : categories) if (error == QLatin1String(message)) {
        std::fprintf(stderr, "society.account.storage.failure.%s\n", category);
        std::fflush(stderr);
        return;
    }
    traceAccountStartup("society.account.storage.failure.other");
}
using View = lvui_generated::AppsMain;
using StorageView = lvui_generated::StorageMain;
using Command = AppsMainCommand;
using Effect = AppsMainEffect;

/// Resolve the currently mounted gallery controls by their authored identities.
/// Conditional LVUI scopes can be recreated, so generated scope ids and widget
/// handles are deliberately not retained between user actions.
void toggleStoragePopup(const std::optional<ii::gui::WidgetMount> &mount,
                        std::string_view anchorId, std::string_view menuId) {
    if (!mount) return;
    const auto snapshots=mount->snapshot();
    if (!snapshots) return;
    const auto lookup=[&](std::string_view name) -> std::optional<ii::gui::Widget> {
        const auto found=std::find_if(snapshots->begin(),snapshots->end(),[&](const auto &item) {
            return item.id==name || (item.id.size()>name.size() && item.id.ends_with(name)
                                    && item.id[item.id.size()-name.size()-1]=='/');
        });
        if (found==snapshots->end()) return {};
        const auto widget=mount->find(found->id);
        if (!widget) return {};
        return *widget;
    };
    const auto anchor=lookup(anchorId), menu=lookup(menuId);
    if (!anchor || !menu) return;
    const auto state=menu->snapshot();
    if (!state) return;
    if (state->opened) (void)menu->close_popup();
    else (void)menu->open_for(*anchor,0,22);
}

/// Resolve the same local broker address as the existing native Files view.
std::string storageSocketPath() {
    auto root = qEnvironmentVariable("SOCIETY_LOCAL_BROKER_DIR");
    if (root.isEmpty()) {
        const auto home = QDir::homePath();
        if (home.isEmpty()) return {};
        root = home + QStringLiteral("/.iisacc-society-ipc-v1");
    }
    return societyBackendAddress(root).toUtf8().toStdString();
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
        for (const auto &bundle : society::products::bundleNames(name.toStdString())) {
            const auto candidate = base + '/' + QString::fromStdString(bundle);
            std::error_code error;
            if (std::filesystem::is_regular_file((candidate + "/Contents/MacOS/" + name).toStdString(), error))
                return candidate;
        }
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
#if defined(Q_OS_WIN)
    // iiGUI intentionally limits its general external-URL API to web, mail
    // and account links. Only the validated Store catalogue can supply this
    // separate Windows protocol, whose ID is checked before this boundary.
    if (url.scheme() == QLatin1String("ms-windows-store")) return QDesktopServices::openUrl(url);
#endif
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
        if (id == QLatin1String("dreamscapes") && input.dreamscapesUsesUserSource) {
            // An explicitly selected, signed release folder supplies the only
            // Dreamscapes image; remote catalogue data is never an offer.
            row.insert("publishedVersion", QString{});
            row.insert("minimumSystemVersion", QString{});
            row.insert("actionEnabled", true);
            row.insert("managedInstallAvailable", true);
            entry = row;
            continue;
        }
        const auto release = catalogue.installRelease(id);
        if (!release.isEmpty()) input.minimumVersions.insert(id, release.value("minimumSystemVersion").toString());
        else if (!row.value("installed").toBool() && row.value("actionEnabled").toBool() &&
                 !row.value("storeInstallAvailable").toBool()) {
            // Do not advertise an ordinary download as a managed install. A
            // Store offer is an explicit separate action and needs observation.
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

/// Convert the former Files inspector's optional provider metadata into stable
/// view values. Missing metadata is omitted rather than invented.
std::vector<NativeFileInformationRow> fileInformationRows(const QVariantMap &details) {
    std::vector<NativeFileInformationRow> rows;
    const auto add=[&](const QString &label, const QString &value) {
        if (!value.isEmpty()) rows.push_back({std::to_string(rows.size()),label.toStdString(),value.toStdString()});
    };
    const auto list=[&](const char *key) { return details.value(QLatin1String(key)).toStringList().join(QStringLiteral(", ")); };
    add(QStringLiteral("Title"),details.value(QStringLiteral("title")).toString());
    add(QStringLiteral("Description"),details.value(QStringLiteral("description")).toString());
    add(QStringLiteral("Keywords"),list("keywords"));
    const auto rating=details.value(QStringLiteral("rating")).toInt();
    if (rating>0) add(QStringLiteral("Rating"),QStringLiteral("%1 / 5").arg(rating));
    const auto color=details.value(QStringLiteral("colorLabel")).toString();
    const QMap<QString,QString> colors{{"red","Red"},{"orange","Orange"},{"yellow","Yellow"},{"green","Green"},
                                       {"blue","Blue"},{"purple","Purple"},{"gray","Gray"}};
    add(QStringLiteral("Color label"),colors.value(color));
    add(QStringLiteral("Collections"),list("collections"));
    add(QStringLiteral("File format"),details.value(QStringLiteral("mimeType")).toString());
    const auto properties=details.value(QStringLiteral("properties")).toMap();
    for (const auto &[key,label] : std::initializer_list<std::pair<const char *,const char *>>{
             {"sampleRate","Sample rate (Hz)"},{"channels","Channels"},{"durationSeconds","Duration (seconds)"},
             {"bitsPerSample","Bits per sample"},{"cameraMake","Camera make"},{"cameraModel","Camera model"},
             {"capturedAt","Captured"},{"exposureSeconds","Exposure (seconds)"},{"fNumber","Aperture"},
             {"iso","ISO"},{"colorModel","Color model"},{"orientation","Orientation"},{"textEncoding","Text encoding"}})
        add(QLatin1String(label),properties.value(QLatin1String(key)).toString());
    const auto fields=details.value(QStringLiteral("fields")).toMap();
    for (auto it=fields.cbegin();it!=fields.cend();++it) add(it.key(),it.value().toString());
    if (details.value(QStringLiteral("classificationStatus")).toString()==QStringLiteral("invalid"))
        add(QStringLiteral("Classification"),QStringLiteral("The saved classification could not be read."));
    if (details.value(QStringLiteral("managedStatus")).toString()==QStringLiteral("ready")) {
        for (const auto &[key,label] : std::initializer_list<std::pair<const char *,const char *>>{
                 {"version","Revision"},{"originalName","Original file"},{"originalSha256","Original checksum"},
                 {"sessionDescription","Work session"},{"application","Application"}})
            add(QLatin1String(label),details.value(QLatin1String(key)).toString());
    }
    return rows;
}

/// Decode only bounded, embedded image previews returned by the provider. The
/// returned pixels are copied and contain no borrowed Qt buffers.
std::shared_ptr<const ii::gui::RasterImage> inspectorRaster(const QVariantMap &details) {
    const auto source=details.value(QStringLiteral("previewSource")).toUrl().toString();
    const auto marker=source.indexOf(QStringLiteral(";base64,"));
    if (!source.startsWith(QStringLiteral("data:image/")) || marker<0 || source.size()-marker>16*1024*1024) return {};
    auto bytes=QByteArray::fromBase64(source.mid(marker+8).toLatin1());
    QBuffer buffer(&bytes); if (!buffer.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&buffer); const auto size=reader.size();
    if (!size.isValid() || size.width()>16384 || size.height()>16384) return {};
    reader.setScaledSize(size.scaled(512,512,Qt::KeepAspectRatio));
    return rasterFromImage(reader.read().convertToFormat(QImage::Format_RGBA8888));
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
#if defined(Q_OS_IOS)
    // Used only on the account worker thread; the worker owns the runtime.
    QPointer<BackendRuntime> embeddedBackend;
#elif defined(Q_OS_ANDROID)
    QPointer<NetworkDriveController> clientNetwork;
#endif
#ifdef SOCIETY_NATIVE_UPDATES
    // One controller per selected update target, keyed by catalogue id.
    std::unordered_map<std::string, ProductUpdateController *> updates;
    std::unordered_map<std::string, unsigned long long> updateRetryGeneration;
    std::unordered_map<std::string, std::pair<std::string, std::string>> updateIdentities;
    std::function<void(std::vector<ProductUpdateTarget>, QHash<QString, QString>)> reconcileUpdates;
    bool updateChecked = false;
    bool updateAuthenticated = false;
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
    NativeStorageServices *storage = nullptr;
#endif
};

#if defined(Q_OS_IOS)
/// Keeps a queued socket endpoint alive until the account thread adopts it.
/// A rejected or cancelled queued invocation closes the endpoint exactly once.
struct PendingEmbeddedDescriptor final {
    explicit PendingEmbeddedDescriptor(int descriptor) : value(descriptor) {}
    ~PendingEmbeddedDescriptor() { if (value>=0) ::close(value); }
    int release() { return std::exchange(value,-1); }
    int value=-1;
};
#endif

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

    // This child has no UI, account, network or mutable cache. A view can
    // terminate it while an image plugin is inside an uninterruptible decode.
    if (arguments.size() == 3 && arguments.at(1) == QLatin1String("--thumbnail-worker")) {
#ifdef Q_OS_MACOS
        const auto plugins = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../PlugIns");
        if (QDir(plugins).exists()) QCoreApplication::setLibraryPaths({plugins});
#elif defined(Q_OS_WIN)
        (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
        const auto png = society::native::decodeThumbnailPng(arguments.at(2));
        if (png.isEmpty()) return 1;
        return std::fwrite(png.constData(), 1, size_t(png.size()), stdout) == size_t(png.size()) ? 0 : 1;
    }

#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    // Private, user-owned Society installations participate in the same gate
    // as the independent worker. An unmanaged shared system location remains
    // launchable but is never accepted by the managed update transaction.
    std::optional<iisacc::updates::native::ApplicationLease> updateLease;
    const auto selfBundle = currentSocietyBundle();
    if (!selfBundle.empty()) {
        const auto productDirectory = currentSocietyProductDirectory();
        std::error_code markerError;
        const auto marker = std::filesystem::symlink_status(selfBundle.parent_path() / ".iisdkbuilder-package", markerError);
        const bool unmanagedProduct = productDirectory.empty() && !markerError && std::filesystem::is_regular_file(marker);
        const auto gateParent = productDirectory.empty() ? selfBundle.parent_path() : productDirectory.parent_path();
        struct stat parent{};
        if (!unmanagedProduct && ::lstat(gateParent.c_str(), &parent) == 0 && S_ISDIR(parent.st_mode) &&
            parent.st_uid == ::geteuid() && (parent.st_mode & 0077) == 0) {
            const auto gate = productDirectory.empty()
                ? iisacc::updates::native::prepare_application_gate(selfBundle, "society")
                : iisacc::updates::native::prepare_product_gate(productDirectory, "society");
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
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
            "  --dreamscapes-release-source <absolute-folder>  Verify and select your release folder.\n"
#endif
            "Use society-cli for the existing background service commands." << Qt::endl;
        return 0;
    }
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    if (arguments.contains(QStringLiteral("--dreamscapes-release-source"))) {
        const auto option = arguments.indexOf(QStringLiteral("--dreamscapes-release-source"));
        const auto path = option + 1 < arguments.size() ? arguments.at(option + 1) : QString{};
        initializeAppsResources();
        const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        std::optional<UserRelease> release;
        if (arguments.size() == 3 && option == 1 && QDir::isAbsolutePath(path) && !cache.isEmpty() && QDir().mkpath(cache))
            release = readUserRelease(path, cache, QString::fromStdString(managedApplicationTrustedTeam()),
                [](const auto &bundlePath, auto bundle, auto version, auto team) {
                    return iisacc::updates::native::verify_mac_bundle_trust(bundlePath,
                        {std::string(bundle), std::string(version), std::string(team)}) ==
                            iisacc::updates::native::MacBundleTrustResult::Verified;
                });
        if (release) {
            QSettings settings;
            settings.setValue(QStringLiteral("distribution/dreamscapesUserSource"), path);
            settings.sync();
            if (settings.status() == QSettings::NoError) {
                QTextStream(stdout) << QJsonDocument(QJsonObject{{"ok", true}, {"product", "dreamscapes"},
                    {"version", release->version}}).toJson(QJsonDocument::Compact) << Qt::endl;
                return 0;
            }
        }
        QTextStream(stdout) << R"({"ok":false,"error":"The release folder could not be verified or saved."})" << Qt::endl;
        return 1;
    }
#endif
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
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
        input.dreamscapesUsesUserSource = platform() == EnvironmentAppsModel::DistributionPlatform::MacOSArm64;
#endif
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

#if defined(IISACC_FIRST_LAUNCH_ENABLED)
    // CLI helpers and isolated test runs return earlier or opt out; only the
    // native window's direct-distribution launch may schedule a report.
    if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
        try {
            const auto location = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
            if (!location.isEmpty()) {
#if defined(_WIN32)
                const std::filesystem::path directory(location.toStdWString());
#else
                const std::filesystem::path directory(location.toStdString());
#endif
                first_launch_metrics::schedule_native({
                    .enabled=true, .direct_distribution=true, .marker=directory/"first_launch_reported",
                    .product="society", .app_version=IISACC_FIRST_LAUNCH_VERSION,
                    .endpoint=IISACC_FIRST_LAUNCH_ENDPOINT});
            }
        } catch (...) {}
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
#if defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
    // Reuse the existing bounded backend connector: it probes the local
    // service first and starts the bundled daemon only after a failed connect.
    // The window and this connector share the Qt event loop pumped below.
    std::unique_ptr<ModelBackendClient> desktopDaemon;
    if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR") && !qEnvironmentVariableIsSet("SOCIETY_SKIP_DAEMON_AUTOSTART")) {
        desktopDaemon = std::make_unique<ModelBackendClient>();
        desktopDaemon->start();
    }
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
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    input.dreamscapesUsesUserSource = platform() == EnvironmentAppsModel::DistributionPlatform::MacOSArm64;
#endif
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
    // The Files ribbon uses the same LVUI icon resources as Workspace. Keep
    // app-specific assets on name collisions and add the remaining catalog.
    const QDir ribbonIconDirectory(QStringLiteral(":/society/workspace"));
    for (const auto &filename : ribbonIconDirectory.entryList({QStringLiteral("*.svg")}, QDir::Files)) {
        const auto name=filename.left(filename.size()-4).toStdString();
        if (std::any_of(icons.begin(),icons.end(),[&](const auto &icon){return icon.name==name;})) continue;
        const auto bytes=resource(ribbonIconDirectory.filePath(filename));
        if (bytes.isEmpty()) {
            QTextStream(stderr) << "Society ribbon icon resource is unavailable." << Qt::endl;
            return 1;
        }
        icons.push_back({name,bytes.toStdString()});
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
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
    auto mobileForeground = std::make_shared<std::atomic_bool>(true);
#endif
#ifdef SOCIETY_NATIVE_UPDATES
    // The selected path names storage controlled by the user. Only the signed
    // descriptor in that folder, never the path itself, authorizes a release.
    QString dreamscapesSource = QSettings().value(QStringLiteral("distribution/dreamscapesUserSource")).toString();
    std::optional<UserRelease> dreamscapesRelease;
    std::uint64_t dreamscapesSourceGeneration = 0;
    std::shared_ptr<QTemporaryDir> dreamscapesUpdateStaging;
    // Every installed catalogue product with a registered bundle identity at its
    // exact system or user Applications location is an update target. An
    // unrelated bundle or malformed version must never become one. Reobserve
    // the target after installations, removals and completed updates.
    const auto selectUpdateTargets = [&] {
        std::vector<ProductUpdateCandidate> candidates;
        for (const auto &entry : catalogue.apps()) {
            const auto row = entry.toMap();
            const auto id = row.value("id").toString();
            if (id == QLatin1String("society") && currentSocietyProductDirectory().empty()) continue;
            const auto observedPath = id == QLatin1String("society") ? currentSocietyBundle().string()
                                                                     : row.value("path").toString().toStdString();
            candidates.push_back({id.toStdString(), row.value("name").toString().toStdString(),
                                  observedPath, row.value("bundleId").toString().toStdString(),
                                  row.value("installed").toBool()});
        }
        return selectProductUpdateTargets(candidates, "/Applications", QDir::home().filePath("Applications").toStdString(),
                                          currentSocietyBundle().string());
    };
    auto updateTargets = selectUpdateTargets();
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
    bool dreamscapesUpdateInFlight = false;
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
        if (dreamscapesRelease) input.minimumVersions.insert(QStringLiteral("dreamscapes"), dreamscapesRelease->minimumSystemVersion);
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
    QObject::connect(&catalogue, &EnvironmentAppsModel::changed, &application, publish, Qt::DirectConnection);

    // The release-controlled bundled URL chooses the endpoint. The response
    // is bounded, does not follow redirects and only supplies candidate data;
    // EnvironmentAppsModel retains the embedded signing and product trust.
    QPointer<QNetworkReply> distributionReply;
    QNetworkAccessManager distributionNetwork;
    const QUrl distributionUrl(QJsonDocument::fromJson(macData).object().value("catalogUrl").toString(), QUrl::StrictMode);
    const auto refreshDistribution = [&] {
        constexpr qsizetype limit = 256 * 1024;
        if (platform() != EnvironmentAppsModel::DistributionPlatform::MacOSArm64 || distributionReply ||
            !distributionUrl.isValid() || distributionUrl.scheme() != QLatin1String("https") ||
            distributionUrl.host() != QLatin1String("iisacc.com") || distributionUrl.port() != -1 ||
            !distributionUrl.userInfo().isEmpty() || distributionUrl.hasQuery() || distributionUrl.hasFragment()) return;
        QNetworkRequest request(distributionUrl);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(15000);
        auto *reply = distributionNetwork.get(request);
        distributionReply = reply;
        reply->setReadBufferSize(limit + 1);
        auto data = std::make_shared<QByteArray>();
        auto overflow = std::make_shared<bool>(false);
        const auto drain = [reply, data, overflow] {
            constexpr qsizetype maximum = 256 * 1024;
            data->append(reply->read(maximum - data->size() + 1));
            if (data->size() > maximum || reply->bytesAvailable() > 0) {
                *overflow = true;
                reply->abort();
            }
        };
        QObject::connect(reply, &QIODevice::readyRead, reply, drain);
        QObject::connect(reply, &QNetworkReply::finished, &application,
            [reply, data, overflow, drain, &catalogue, &distributionReply] {
                if (!*overflow) drain();
                if (!*overflow && reply->error() == QNetworkReply::NoError &&
                    reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 &&
                    !reply->attribute(QNetworkRequest::RedirectionTargetAttribute).isValid())
                    (void)catalogue.replaceMacOSDistribution(*data);
                distributionReply.clear();
                reply->deleteLater();
            });
    };
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
    // Inspect a user-selected descriptor on the installer thread: the folder
    // can be a slow sync mount. Only a verified snapshot becomes an offer, and
    // a later folder selection invalidates results from earlier requests.
    const auto refreshUserRelease = [&] {
        const auto generation = ++dreamscapesSourceGeneration;
        input.dreamscapesUserSourceReady = false;
        dreamscapesRelease.reset();
        updateOffers.remove(QStringLiteral("dreamscapes"));
        if (dreamscapesSource.isEmpty() || !worker || !installerThread.isRunning()) {publish(); return;}
        const auto source = dreamscapesSource;
        const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        const auto team = QString::fromStdString(managedApplicationTrustedTeam());
        const std::weak_ptr<View::Scope> weak = scope;
        const bool queued = QMetaObject::invokeMethod(worker, [&, source, cache, team, generation, weak, ui] {
            std::optional<UserRelease> release;
            if (!cache.isEmpty() && QDir().mkpath(cache))
                release = readUserRelease(source, cache, team, [](const auto &path, auto bundle, auto version, auto developerTeam) {
                    return iisacc::updates::native::verify_mac_bundle_trust(path,
                        {std::string(bundle), std::string(version), std::string(developerTeam)}) ==
                            iisacc::updates::native::MacBundleTrustResult::Verified;
                });
            (void)ui.post([&, source, generation, release = std::move(release), weak] {
                if (!weak.lock() || generation != dreamscapesSourceGeneration || source != dreamscapesSource) return;
                dreamscapesRelease = release;
                input.dreamscapesUserSourceReady = release.has_value();
                const auto current = initialUpdateVersions.value(QStringLiteral("dreamscapes"));
                if (release && !current.isEmpty() && QVersionNumber::compare(QVersionNumber::fromString(release->version),
                    QVersionNumber::fromString(current)) > 0 && QVersionNumber::compare(QVersionNumber::fromString(input.systemVersion),
                    QVersionNumber::fromString(release->minimumSystemVersion)) >= 0 &&
                    std::any_of(release->deltas.begin(), release->deltas.end(), [&](const auto &delta) {return delta.baseVersion == current;}))
                    updateOffers.insert(QStringLiteral("dreamscapes"), {current, release->version});
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = release ? "Release folder verified." : "The selected release folder could not be verified.",
                    .id = "dreamscapes", .phase = release ? AppsInstallPhase::idle : AppsInstallPhase::failed});
                publish();
            });
        }, Qt::QueuedConnection);
        if (!queued) publish();
    };
#endif
    const auto refresh = [&] {
        catalogue.refresh();
#ifdef SOCIETY_NATIVE_UPDATES
        auto nextTargets = selectUpdateTargets();
        QHash<QString, QString> nextVersions;
        for (const auto &target : nextTargets) {
            const auto observed = inspectUpdateTarget(target);
            if (!observed.version.isEmpty()) nextVersions.insert(QString::fromStdString(target.id), observed.version);
        }
        if (nextTargets != updateTargets || nextVersions != initialUpdateVersions) {
            for (auto it = updateOffers.begin(); it != updateOffers.end();) {
                const auto *before = findProductUpdateTarget(updateTargets, it.key().toStdString());
                const auto *after = findProductUpdateTarget(nextTargets, it.key().toStdString());
                if (!before || !after || *before != *after || initialUpdateVersions.value(it.key()) != nextVersions.value(it.key()))
                    it = updateOffers.erase(it);
                else ++it;
            }
            if (preparedUpdate) {
                const auto product = QString::fromStdString(preparedUpdate->product);
                const auto *before = findProductUpdateTarget(updateTargets, preparedUpdate->product);
                const auto *after = findProductUpdateTarget(nextTargets, preparedUpdate->product);
                if (!before || !after || *before != *after || initialUpdateVersions.value(product) != nextVersions.value(product))
                    preparedUpdate.reset();
            }
            updateTargets = std::move(nextTargets);
            initialUpdateVersions = std::move(nextVersions);
            input.includeSociety = findProductUpdateTarget(updateTargets, "society") != nullptr;
            if (accountWorker && accountThread.isRunning()) {
                const auto targets = updateTargets;
                const auto versions = initialUpdateVersions;
                (void)QMetaObject::invokeMethod(accountWorker, [account, targets, versions] {
                    if (account->reconcileUpdates) account->reconcileUpdates(targets, versions);
                }, Qt::QueuedConnection);
            }
        }
#endif
        publish();
        refreshDistribution();
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
        if (!productUpdateInFlight) {
            dreamscapesSource = QSettings().value(QStringLiteral("distribution/dreamscapesUserSource")).toString();
            refreshUserRelease();
        }
#endif
    };
    refreshDistribution();

#ifdef SOCIETY_NATIVE_UPDATES
    // Preparing a delta is not installation. The account thread schedules a
    // durable job and the UI observes the worker's terminal installed version.
    const auto handoffUpdate = [&](const iisacc::updates::native::PreparedApplication &package) {
        if (!scope) return;
        const auto *candidate = findProductUpdateTarget(updateTargets, package.product);
        const auto fail = [&](std::string message) {
            productUpdateInFlight = false;
            if (package.product == "dreamscapes") {dreamscapesUpdateInFlight = false; dreamscapesUpdateStaging.reset();}
            (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = std::move(message),
                .id = package.product, .phase = AppsInstallPhase::failed});
        };
        if (!candidate) { fail("The installed app changed. Refresh before updating."); preparedUpdate.reset(); return; }
        const auto offer = updateOffers.value(QString::fromStdString(candidate->id));
        const auto target = inspectUpdateTarget(*candidate);
        if (target.version.isEmpty() || target.version != offer.first ||
            package.version != offer.second.toStdString()) { fail("The installed app changed. Refresh before updating."); return; }
        if (!accountWorker || !accountThread.isRunning()) { fail("The update worker is unavailable."); return; }
        const auto selected = *candidate;
        const auto targetVersion = package.version;
        const bool productDirectory = selected.id == "society";
        const auto installed = productDirectory ? currentSocietyProductDirectory() : std::filesystem::path(selected.path);
        if (installed.empty()) { fail("The Society product directory is unavailable."); return; }
        const auto finalInstalled = selected.id == "congregation" && installed.filename() == "Congregation.app"
            ? installed.parent_path() / "iisacc Congregation.app" : std::filesystem::path{};
        const ManagedApplicationUpdateRequest request{package, installed, selected.bundleId, managedApplicationTrustedTeam(),
            productDirectory ? iisacc::updates::native::ApplicationUpdateUnit::product_directory
                             : iisacc::updates::native::ApplicationUpdateUnit::application_bundle, finalInstalled};
        // A locally prepared tree must outlive the queued handoff. The worker
        // makes its own durable copy before reporting the scheduling result.
        const auto retainedUserStage = selected.id == "dreamscapes" ? dreamscapesUpdateStaging : nullptr;
        if (selected.id == "dreamscapes" && !retainedUserStage) {fail("The prepared update is unavailable."); return;}
        const auto gate = request.installed.parent_path() / ".iisacc-update" / package.product;
        const std::weak_ptr<View::Scope> weak = scope;
        (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Verifying the application update…",
                                        .id = package.product, .phase = AppsInstallPhase::installing});
        const bool queued = QMetaObject::invokeMethod(accountWorker,
            [accountWorker, request, gate, selected, targetVersion, weak, ui, retainedUserStage, &host, &productUpdateInFlight,
             &preparedUpdate, &updateOffers, &refresh, &inspectUpdateTarget, &dreamscapesUpdateStaging, &dreamscapesUpdateInFlight] {
                const ManagedApplicationUpdateServices services{managedApplicationCallbacks(),
                    [self = selected.id == "society"](const auto &directory) { return launchManagedApplicationWorker(directory, self); },
                    managedApplicationWorkerAvailable};
                const auto result = scheduleManagedApplicationUpdate(request, services);
                (void)ui.post([weak, result, product = selected.id, &host, &productUpdateInFlight, &preparedUpdate, &dreamscapesUpdateStaging, &dreamscapesUpdateInFlight] {
                    const auto view = weak.lock();
                    if (!view) {
                        // A navigation change must not leave a scheduled
                        // self-update waiting forever for its caller to exit.
                        if (result == ManagedApplicationUpdateResult::scheduled && product == "society")
                            (void)host.request_close();
                        return;
                    }
                    if (product == "dreamscapes") dreamscapesUpdateStaging.reset();
                    if (result == ManagedApplicationUpdateResult::scheduled) {
                        preparedUpdate.reset();
                        (void)view->backend_0.execute({.kind = Command::Kind::operation,
                            .text = product == "society" ? "Restarting Society to finish the verified update…" : "Restarting the app to apply the verified update…",
                            .id = product, .phase = AppsInstallPhase::installing});
                        if (product == "society") (void)host.request_close();
                        return;
                    }
                    productUpdateInFlight = false;
                    if (product == "dreamscapes") dreamscapesUpdateInFlight = false;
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
                     &preparedUpdate, &updateOffers, &refresh, &inspectUpdateTarget, &dreamscapesUpdateInFlight] {
                        std::error_code error;
                        const auto state = std::filesystem::symlink_status(gate / "transaction", error);
                        const bool pending = !error && (std::filesystem::exists(state) || std::filesystem::is_symlink(state));
                        if (pending && ++*attempts < 660) return;
                        const bool uncertain = pending || (error && error != std::errc::no_such_file_or_directory);
                        timer->stop(); timer->deleteLater();
                        (void)ui.post([weak, selected, targetVersion, uncertain, &productUpdateInFlight,
                                       &preparedUpdate, &updateOffers, &refresh, &inspectUpdateTarget, &dreamscapesUpdateInFlight] {
                            const auto view = weak.lock();
                            if (!view) return;
                            productUpdateInFlight = false; preparedUpdate.reset();
                            if (selected.id == "dreamscapes") dreamscapesUpdateInFlight = false;
                            auto observed = selected;
                            const std::filesystem::path previous(selected.path);
                            if (selected.id == "congregation" && previous.filename() == "Congregation.app")
                                observed.path = (previous.parent_path() / "iisacc Congregation.app").string();
                            const auto installed = inspectUpdateTarget(observed);
                            if (!uncertain && installed.version.toStdString() == targetVersion) {
                                updateOffers.remove(QString::fromStdString(selected.id));
                                refresh();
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
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
        if (effect.kind == Effect::Kind::chooseReleaseSource && effect.productId == "dreamscapes") {
            ii::gui::FileDialogOptions options;
            options.mode = ii::gui::FileDialogMode::directory;
            options.title = "Choose your Dreamscapes release folder";
            const std::weak_ptr<View::Scope> weak = scope;
            const auto started = host.choose_file(std::move(options), [&, weak](ii::core::Result<ii::gui::FileDialogSelection> result) {
                const auto view = weak.lock();
                if (!view || !result || result->canceled || result->paths.size() != 1) return;
                const auto selected = QString::fromStdString(result->paths.front());
                if (!QDir::isAbsolutePath(selected)) return;
                QSettings settings;
                settings.setValue(QStringLiteral("distribution/dreamscapesUserSource"), selected);
                settings.sync();
                if (settings.status() != QSettings::NoError) {
                    (void)view->backend_0.execute({.kind = Command::Kind::operation,
                        .text = "The release folder could not be saved.", .id = "dreamscapes", .phase = AppsInstallPhase::failed});
                    return;
                }
                dreamscapesSource = selected;
                refreshUserRelease();
            });
            if (!started) (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                .text = "The release folder chooser is unavailable.", .id = "dreamscapes", .phase = AppsInstallPhase::failed});
            return;
        }
#endif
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
#if defined(Q_OS_MACOS)
        if (effect.kind == Effect::Kind::uninstall) {
            catalogue.refresh();
            std::vector<ProductUpdateCandidate> candidates;
            for (const auto &entry : catalogue.apps()) {
                const auto row = entry.toMap();
                if (row.value("id").toString() != id) continue;
                candidates.push_back({effect.productId, row.value("name").toString().toStdString(),
                    row.value("path").toString().toStdString(), row.value("bundleId").toString().toStdString(),
                    row.value("installed").toBool()});
            }
            const auto targets = selectProductUpdateTargets(candidates, "/Applications", QDir::home().filePath("Applications").toStdString());
            const auto *target = findProductUpdateTarget(targets, effect.productId);
            const auto observed = target ? inspectUpdateTarget(*target) : NativeInstalledProduct{};
            if (!target || observed.version.isEmpty() || !worker || !installerThread.isRunning()) {
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "The installed app could not be verified. Refresh and try again.",
                    .id = effect.productId, .phase = AppsInstallPhase::removeFailed});
                return;
            }
            using namespace society::uninstall;
            RuntimeInventoryInputs protection{{DesktopPlatform::MacOS, nativeInventoryPath(QDir::homePath()),
                nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)),
                nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)),
                nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)),
                nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))},
                nativeInventoryPath(iiSocietyContainer::SharedStorage::settingsPath()),
                nativeInventoryPath(qEnvironmentVariable("SOCIETY_CONTAINER_PATH"))};
            protection.additionalProtectedPaths = sharedGroupProtection(DesktopPlatform::MacOS, protection.locations.home,
                nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)),
                nativeInventoryPath(qEnvironmentVariable("IISACC_SHARED_STORAGE_ROOT")));
            const NativeProductRemovalRequest request{*target, observed.version.toStdString(), managedApplicationTrustedTeam(),
                std::filesystem::path(QDir::home().filePath("Applications").toStdString()), std::move(protection)};
            const std::weak_ptr<View::Scope> weak = scope;
            (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Uninstalling " + target->name + "…",
                .id = effect.productId, .phase = AppsInstallPhase::removing});
            const bool queued = QMetaObject::invokeMethod(worker, [request, weak, ui, &refresh] {
                const auto result = removeNativeProduct(request);
                (void)ui.post([request, result, weak, &refresh] {
                    const auto view = weak.lock();
                    if (!view) return;
                    if (result == ManagedProductRemovalResult::removed) {
                        (void)view->backend_0.execute({.kind = Command::Kind::operation,
                            .text = request.target.name + " was uninstalled.", .id = request.target.id,
                            .phase = AppsInstallPhase::idle});
                        refresh();
                        return;
                    }
                    const auto message = result == ManagedProductRemovalResult::running
                        ? "Quit " + request.target.name + " before removing it."
                        : result == ManagedProductRemovalResult::recoveryRequired
                        ? "Removal stopped. Some app files may remain; check the installation before retrying."
                        : result == ManagedProductRemovalResult::unsupported
                        ? "This installation cannot be safely uninstalled by Society."
                        : result == ManagedProductRemovalResult::invalid
                        ? "The app identity or signature could not be verified."
                        : "The app could not be uninstalled.";
                    (void)view->backend_0.execute({.kind = Command::Kind::operation, .text = message,
                        .id = request.target.id, .phase = AppsInstallPhase::removeFailed});
                    refresh();
                });
            }, Qt::QueuedConnection);
            if (!queued)
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "The removal worker is unavailable.", .id = effect.productId, .phase = AppsInstallPhase::removeFailed});
            return;
        }
#endif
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
#if defined(Q_OS_MACOS)
            if (candidate->id == "dreamscapes") {
                if (!managedApplicationSupportsGate(std::filesystem::path(candidate->path))) {
                    (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                        .text = "This Dreamscapes installation predates Society-managed updates. Its files have not been changed.",
                        .id = effect.productId, .phase = AppsInstallPhase::failed});
                    return;
                }
                if (!input.dreamscapesUserSourceReady || !dreamscapesRelease || !worker || !installerThread.isRunning() ||
                    !accountWorker || !accountThread.isRunning() || offer.first != target.version || offer.second.isEmpty()) {
                    (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                        .text = "Choose a verified release folder and refresh before updating.", .id = effect.productId,
                        .phase = AppsInstallPhase::failed});
                    return;
                }
                productUpdateInFlight = true;
                dreamscapesUpdateInFlight = true;
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = "Verifying your release folder…", .id = effect.productId, .phase = AppsInstallPhase::checkingUpdate});
                const auto selected = *candidate;
                const auto source = dreamscapesSource;
                const auto baseVersion = target.version;
                const auto targetVersion = offer.second;
                const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
                const auto team = QString::fromStdString(managedApplicationTrustedTeam());
                const std::weak_ptr<View::Scope> weak = scope;
                const bool queued = QMetaObject::invokeMethod(worker, [&, selected, source, baseVersion, targetVersion, cache, team, weak, ui] {
                    using namespace iisacc::updates::native;
                    std::optional<PreparedApplication> prepared;
                    std::shared_ptr<QTemporaryDir> stage;
                    if (!cache.isEmpty() && QDir().mkpath(cache)) {
                        stage = std::make_shared<QTemporaryDir>(QDir(cache).filePath(QStringLiteral("society-user-update-XXXXXX")));
                        if (stage->isValid() && QFile::setPermissions(stage->path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)) {
                            const auto descriptor = readUserRelease(source, stage->path(), team,
                                [](const auto &path, auto bundle, auto version, auto developerTeam) {
                                    return verify_mac_bundle_trust(path, {std::string(bundle), std::string(version),
                                        std::string(developerTeam)}) == MacBundleTrustResult::Verified;
                                });
                            if (descriptor && descriptor->version == targetVersion &&
                                QVersionNumber::compare(QVersionNumber::fromString(QSysInfo::productVersion()),
                                                        QVersionNumber::fromString(descriptor->minimumSystemVersion)) >= 0) {
                                const auto delta = std::find_if(descriptor->deltas.begin(), descriptor->deltas.end(),
                                    [&](const auto &value) {return value.baseVersion == baseVersion;});
                                const auto installed = std::filesystem::path(selected.path);
                                const auto patch = stage->filePath(QStringLiteral("update.iiapp"));
                                const auto staged = std::filesystem::path(stage->filePath(QStringLiteral("prepared.app")).toStdString());
                                const MacBundleTrust before{selected.bundleId, baseVersion.toStdString(), team.toStdString()};
                                const MacBundleTrust after{selected.bundleId, targetVersion.toStdString(), team.toStdString()};
                                if (delta != descriptor->deltas.end() && verify_mac_bundle_trust(installed, before) == MacBundleTrustResult::Verified &&
                                    copyUserReleaseArtifact(source, delta->patch, patch)) {
                                    const ApplicationDeltaIdentity identity{delta->base, descriptor->image.identity, delta->patch.identity, {}};
                                    const auto result = prepare_application_delta(installed, std::filesystem::path(patch.toStdString()), staged,
                                        std::filesystem::path(stage->filePath(QStringLiteral("base.iiapp")).toStdString()),
                                        std::filesystem::path(stage->filePath(QStringLiteral("target.iiapp")).toStdString()), identity);
                                    if (result && verify_mac_bundle_trust(staged, after) == MacBundleTrustResult::Verified &&
                                        managedApplicationSupportsGate(staged))
                                        prepared = PreparedApplication{staged, selected.id, baseVersion.toStdString(), targetVersion.toStdString(),
                                            "macos-arm64", descriptor->image.identity.sha256, descriptor->image.identity.size,
                                            delta->base.sha256, delta->base.size};
                                }
                            }
                        }
                    }
                    (void)ui.post([&, selected, source, baseVersion, targetVersion, prepared = std::move(prepared), stage, weak] {
                        const auto view = weak.lock();
                        if (!view) return;
                        const auto current = updateOffers.value(QStringLiteral("dreamscapes"));
                        if (!prepared || source != dreamscapesSource || current.first != baseVersion || current.second != targetVersion) {
                            productUpdateInFlight = false;
                            dreamscapesUpdateInFlight = false;
                            (void)view->backend_0.execute({.kind = Command::Kind::operation,
                                .text = "The signed incremental update could not be verified.", .id = selected.id,
                                .phase = AppsInstallPhase::failed});
                            return;
                        }
                        dreamscapesUpdateStaging = stage;
                        preparedUpdate = std::move(*prepared);
                        handoffUpdate(*preparedUpdate);
                    });
                }, Qt::QueuedConnection);
                if (!queued) {
                    productUpdateInFlight = false;
                    dreamscapesUpdateInFlight = false;
                    (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                        .text = "The update worker is unavailable.", .id = effect.productId, .phase = AppsInstallPhase::failed});
                }
                return;
            }
#endif
            if (!scope->backend_0.accountAuthenticated.get()) {
                const bool requested = scope->backend_0.accountReady.get() && requestAccountView();
                (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                    .text = requested ? "Sign in to Society, then try the update again."
                                      : "Society account is unavailable. Try again shortly.",
                    .id = effect.productId, .phase = AppsInstallPhase::failed});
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
            if (!current.value("installed").toBool() || !catalogue.open(id))
                (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "The app could not be opened.",
                                               .id = effect.productId, .phase = AppsInstallPhase::openFailed});
            return;
        }
        if (current.value("installed").toBool() ||
            (!current.value("actionEnabled").toBool() && !(effect.productId == "dreamscapes" && input.dreamscapesUsesUserSource))) { publish(); return; }
        if (current.value("storeInstallAvailable").toBool()) {
            const bool opened = catalogue.open(id);
            (void)scope->backend_0.execute({.kind = Command::Kind::operation,
                .text = opened ? "Finish installing the app in Microsoft Store, then return to Society."
                               : "Microsoft Store could not be opened.",
                .id = effect.productId, .phase = opened ? AppsInstallPhase::storeOpened : AppsInstallPhase::failed});
            return;
        }
        auto release = catalogue.installRelease(id);
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
        if (effect.productId == "dreamscapes") {
            if (!input.dreamscapesUserSourceReady || dreamscapesSource.isEmpty()) {publish(); return;}
            release = {{"id", "dreamscapes"}, {"name", "Dreamscapes"}, {"userSourceDirectory", dreamscapesSource}};
        }
#endif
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
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
    // iiGUI owns the native application lifecycle; this app uses a
    // QCoreApplication and therefore receives no QGuiApplication signal.
    // Queue the state to the network owner instead of accessing it from UI.
    (void)host.set_application_foreground_handler([&, mobileForeground](bool foreground) {
        mobileForeground->store(foreground);
        const auto state=foreground ? Qt::ApplicationActive : Qt::ApplicationSuspended;
        societyRuntime.setApplicationState(state);
        if (!accountWorker || !accountThread.isRunning()) return;
        (void)QMetaObject::invokeMethod(accountWorker,[account,state] {
#if defined(Q_OS_IOS)
            if (account->embeddedBackend) account->embeddedBackend->setApplicationState(state);
#else
            if (account->clientNetwork) account->clientNetwork->setApplicationState(state);
#endif
        },Qt::QueuedConnection);
    });
#endif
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
                }, [] {
                    auto result=ii::gui::read_clipboard();
                    return result ? std::move(result->files) : std::vector<std::string>{};
                }, [&mounted] { toggleStoragePopup(mounted,"photo-gallery-more","photo-gallery-actions"); }));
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
                auto storageSource = ii::gui::compiled_view_source([&](ii::gui::WidgetBuilder &widgets) -> ii::core::Result<void> {
                    auto built = StorageView::build(widgets, {}, [&](StorageView::Scope &value) {
                        auto &model = value.backend_0;
                        model.formatFileDate = [](const std::string &value) {
                            const auto date=QDateTime::fromString(QString::fromStdString(value),Qt::ISODateWithMs);
                            return date.isValid() ? date.toLocalTime().toString(QStringLiteral("dd MMM yyyy, HH:mm")).toStdString()
                                                  : std::string("—");
                        };
                        // The host connects the independent table and grid
                        // controllers through the model's page-scoped keys.
                        model.onRestoreGridSelection = [&navigation = value.backend_1](const std::vector<std::string> &keys) {
                            navigation.configure({.mode=lvui::native::CollectionSelectionMode::multiple});
                            const auto current=keys.empty() ? std::string{} : keys.back();
                            (void)navigation.set_state({.current_key=current,.anchor_key=current,.selected_keys=keys});
                        };
                        model.storageIconSource = *iconSource;
#if defined(Q_OS_MACOS)
                        model.inspectorFileManagerLabel.set("Finder access");
#endif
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
                        model.onPhotoViewportSize=[photo=photoView->model](double width,double height) {
                            photo->viewportWidth.set(width); photo->viewportHeight.set(height);
                        };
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
                        // The popup belongs to the mounted Storage view; keep
                        // widget lookup and presentation in the host rather
                        // than letting the view model own GUI objects.
                        model.onSortMenu = [&] {
                            if (!mounted) return;
                            const auto storage = mounted->find("society-storage-view");
                            if (!storage) return;
                            const auto anchor = storage->content_item("storage-sort");
                            const auto menu = storage->content_item("storage-sort-menu");
                            if (!anchor || !menu) return;
                            const auto state = menu->snapshot();
                            if (!state) return;
                            if (state->opened) (void)menu->close_popup();
                            else (void)menu->open_for(*anchor, 0, 22);
                        };
                        model.onHistoryMenu = [&mounted] {
                            toggleStoragePopup(mounted,"history-gallery-more","history-gallery-actions");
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
                        model.onCopyText = [](const std::string &text)->std::optional<std::string> {
                            auto result=ii::gui::write_clipboard({.text=text});
                            if (!result) return result.error().message;
                            return {};
                        };
                        model.onCopyPaths = [](const std::vector<std::string> &paths)->std::optional<std::string> {
                            std::string text;
                            for (const auto &path:paths) {
                                const auto separator=text.empty() ? std::size_t{0} : std::size_t{1};
                                if (text.size()+separator>ii::gui::maximum_clipboard_text_bytes ||
                                    path.size()>ii::gui::maximum_clipboard_text_bytes-text.size()-separator)
                                    return "The selected file paths exceed the clipboard limit";
                                if (separator) text+='\n';
                                text+=path;
                            }
                            auto result=ii::gui::write_clipboard({.text=std::move(text)});
                            if (!result) return result.error().message;
                            return {};
                        };
                        // Reuse the former Files metadata reader only after the
                        // daemon validates the selected local path. A token
                        // prevents a late inspection from changing a new selection.
                        model.onInspectFile = [&](const std::string &token, const std::string &path) {
                            if (!storageScope) return;
                            const std::weak_ptr<StorageView::Scope> weak = storageScope;
                            QThreadPool::globalInstance()->start([ui, weak, token, path] {
                                if (weak.expired()) return;
                                std::string created, contents;
                                std::vector<NativeFileInformationRow> rows;
                                std::shared_ptr<const ii::gui::RasterImage> preview;
                                try {
                                    const auto absolute=QString::fromStdString(path);
                                    const auto details=DirectoryLocation::inspectDetails(QFileInfo(absolute).absolutePath(),absolute);
                                    const auto date=details.value(QStringLiteral("created")).toDateTime();
                                    if (date.isValid()) created=date.toLocalTime().toString(QStringLiteral("dd MMM yyyy, HH:mm")).toStdString();
                                    contents=details.value(QStringLiteral("contents")).toString().toStdString();
                                    rows=fileInformationRows(details); preview=inspectorRaster(details);
                                } catch (...) {
                                    // An unavailable or changing source leaves the
                                    // already displayed fallback metadata intact.
                                }
                                (void)ui.post([weak, token, created, contents, rows=std::move(rows), preview=std::move(preview)]() mutable {
                                    if (const auto live=weak.lock()) live->backend_0.setInspectorDetails(token,created,contents,std::move(rows),std::move(preview));
                                });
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
#if defined(Q_OS_IOS)
                        auto session = std::make_shared<society::native::NativeEmbeddedFilesSession>(model,
                            [&, account](int descriptor) {
                                auto owned=std::make_shared<PendingEmbeddedDescriptor>(descriptor);
                                if (!accountWorker || !accountThread.isRunning()) return false;
                                return QMetaObject::invokeMethod(accountWorker,[account,owned] {
                                    const int current=owned->release();
                                    if (account->embeddedBackend) (void)account->embeddedBackend->adoptInProcessSocket(current);
                                    else if (current>=0) ::close(current);
                                },Qt::QueuedConnection);
                            });
                        model.retainServices(session);
                        const std::weak_ptr<society::native::NativeEmbeddedFilesSession> weak = session;
                        model.onReconnect = [weak] { if (const auto session = weak.lock()) connectNativeEmbeddedFilesSession(*session); };
                        if (storageRequested) model.onReconnect();
#else
                        auto childLoop = widgets.event_loop();
                        if (!childLoop) { model.backendError("The Storage event loop is unavailable"); return; }
                        auto session = std::make_shared<society::native::NativeFilesSession>(
                            childLoop->get(), model, storageSocketPath());
#if defined(_WIN32)
                        session->startBackend = society::native::startBundledWindowsBackend;
#endif
                        model.retainServices(session);
                        const std::weak_ptr<society::native::NativeFilesSession> weak = session;
                        model.onReconnect = [weak] { if (const auto session = weak.lock()) connectNativeFilesSession(*session); };
                        if (storageRequested) model.onReconnect();
#endif
                    }, &storageScope);
                    if (!built) return built;
                    if (!storageScope) return ii::core::fail(ii::core::ErrorCode::closed, "The Storage view scope is unavailable");
                    // LVUI publishes scope_owner only after configure returns.
                    // Capture the completed scope weakly so work belongs to
                    // this particular view and cannot keep it alive.
                    const std::weak_ptr<StorageView::Scope> thumbnailScope = storageScope;
                    auto &model = storageScope->backend_0;
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
                    // Mobile platforms cannot launch this executable as a
                    // child. Keep their previous cooperative cancellation:
                    // a plugin already decoding may finish on its thread.
                    auto thumbnailEpoch = std::make_shared<std::atomic_uint64_t>(0);
                    model.onThumbnails = [ui, thumbnailScope, thumbnailEpoch](auto items) {
                        const auto current = thumbnailScope.lock(); if (!current) return;
                        std::erase_if(items, [&](const auto &item) { return !current->backend_0.thumbnailVisible(item.first); });
                        const auto generation = thumbnailEpoch->load();
                        QThreadPool::globalInstance()->start([ui, thumbnailScope, thumbnailEpoch, generation, items = std::move(items)] {
                            for (const auto &[id, path] : items) {
                                if (thumbnailScope.expired() || thumbnailEpoch->load() != generation) return;
                                const auto png = society::native::decodeThumbnailPng(QString::fromStdString(path));
                                auto image = QImage::fromData(png, "PNG").convertToFormat(QImage::Format_RGBA8888);
                                auto raster = rasterFromImage(image);
                                if (!raster || thumbnailEpoch->load() != generation) continue;
                                (void)ui.post([thumbnailScope, thumbnailEpoch, generation, id, raster = std::move(raster)] {
                                    if (thumbnailEpoch->load() == generation)
                                        if (const auto live = thumbnailScope.lock()) live->backend_0.setGridThumbnail(id, raster);
                                });
                            }
                        });
                    };
                    model.onCancelThumbnails = [thumbnailEpoch] { ++*thumbnailEpoch; };
#else
                    // A read-only child allows desktop viewport changes to
                    // stop the active image plugin as well as its queue.
                    auto thumbnailWorker = std::make_shared<society::native::ThumbnailWorker>(
                        QCoreApplication::applicationFilePath(), [thumbnailScope](const std::string &id, const QImage &image) {
                            if (const auto live = thumbnailScope.lock())
                                live->backend_0.setGridThumbnail(id, rasterFromImage(image.convertToFormat(QImage::Format_RGBA8888)));
                        });
                    if (!society::native::bindDesktopThumbnails(model, std::move(thumbnailWorker),
                        [thumbnailScope](const std::string &id) {
                            const auto current = thumbnailScope.lock();
                            return current && current->backend_0.thumbnailVisible(id);
                        })) return ii::core::fail(ii::core::ErrorCode::closed, "The Storage thumbnail service is unavailable");
#endif
                    return built;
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
                vm.chooseReleaseSource = [&] { dispatch({.kind = Command::Kind::chooseReleaseSource}); };
                vm.requestUninstall = [&] { dispatch({.kind = Command::Kind::requestUninstall}); };
                vm.cancelUninstall = [&] { dispatch({.kind = Command::Kind::cancelUninstall}); };
                vm.confirmUninstall = [&] { dispatch({.kind = Command::Kind::confirmUninstall}); };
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
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
                ,mobileForeground
#endif
#ifdef SOCIETY_NATIVE_UPDATES
                ,updateTargets,initialUpdateVersions,&updateOffers,&preparedUpdate,&productUpdateInFlight,&dreamscapesUpdateInFlight,&publish,&handoffUpdate
#endif
#ifdef SOCIETY_NATIVE_STORAGE_PHOTOS
                ,storagePresentation,photos
#endif
            ] {
                const char *stage = "society.account.worker.entered";
                traceAccountStartup(stage);
                try {
                    // The default controller uses the same encrypted group
                    // session store and device identity as SocietyDaemon. On a
                    // fresh installation the SDK creates its default logical
                    // store; an existing or invalid selection is never replaced.
                    QString storageError;
                    stage = "society.account.storage.opening";
                    traceAccountStartup(stage);
                    const auto selectedStorage = iiSocietyContainer::ApplicationStorage::openForApplication(
                        QStringLiteral("com.iisacc.society"), &storageError);
                    stage = selectedStorage ? "society.account.storage.ready" : "society.account.storage.unavailable";
                    traceAccountStartup(stage);
                    if (!selectedStorage) traceAccountStorageFailure(storageError);
#if defined(Q_OS_IOS)
                    // Construct the runtime first so the worker destroys it
                    // before the externally owned account. Both stay on this
                    // thread, and no second account session is created.
                    if (selectedStorage) {
                        BackendOptions options;
                        options.container=selectedStorage->drive().rootPath();
                        options.sync=true; options.inProcessApi=true; options.clientOnly=true;
                        account->embeddedBackend=new BackendRuntime(std::move(options));
                        account->embeddedBackend->setParent(accountWorker);
                    }
#endif
                    stage = "society.account.controller.creating";
                    traceAccountStartup(stage);
                    auto *controller = new AccountController(accountWorker);
                    stage = "society.account.controller.ready";
                    traceAccountStartup(stage);
#if defined(Q_OS_IOS)
                    if (account->embeddedBackend) {
                        if (account->embeddedBackend->useClientAccount(controller)) {
                            account->embeddedBackend->setApplicationState(mobileForeground->load()
                                ? Qt::ApplicationActive : Qt::ApplicationSuspended);
                            account->embeddedBackend->start();
                        }
                        else { delete account->embeddedBackend.data(); account->embeddedBackend.clear(); }
                    }
#elif defined(Q_OS_ANDROID)
                    // Mobile has no separate daemon. The account worker owns
                    // the client controller and passes only its selected
                    // package; account discovery supplies the relay and host.
                    if (selectedStorage) {
                        auto *network = new NetworkDriveController(accountWorker);
                        if (!bindClientReplication(*network, *controller, selectedStorage->drive().rootPath()))
                            delete network;
                        else {
                            account->clientNetwork=network;
                            network->setApplicationState(mobileForeground->load()
                                ? Qt::ApplicationActive : Qt::ApplicationSuspended);
                        }
                    }
#else
                    Q_UNUSED(selectedStorage);
#endif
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
                    (void)observeAppsAccountLicenses(controller->manager(), accountWorker);
#ifdef SOCIETY_NATIVE_UPDATES
                    // Reconcile value snapshots on the account thread. A
                    // removed, replaced or upgraded app retires its old feed;
                    // newly observed installations receive their own feed.
                    account->reconcileUpdates = [state = account.get(), controller, accountWorker, accountView, ui,
                        &updateOffers, &preparedUpdate, &productUpdateInFlight, &publish, &handoffUpdate]
                        (std::vector<ProductUpdateTarget> targets, QHash<QString, QString> versions) {
                    std::unordered_map<std::string, std::pair<std::string, std::string>> wanted;
                    for (const auto &target : targets) {
                        if (target.id == "dreamscapes") continue;
                        const auto version = versions.value(QString::fromStdString(target.id));
                        if (!version.isEmpty()) wanted.emplace(target.id, std::pair{target.path, version.toStdString()});
                    }
                    for (auto it = state->updates.begin(); it != state->updates.end();) {
                        const auto desired = wanted.find(it->first);
                        const auto previous = state->updateIdentities.find(it->first);
                        if (desired != wanted.end() && previous != state->updateIdentities.end() && desired->second == previous->second) {
                            ++it; continue;
                        }
                        ++state->updateRetryGeneration[it->first];
                        state->updateIdentities.erase(it->first);
                        auto *retired = it->second;
                        it = state->updates.erase(it);
                        delete retired;
                    }
                    for (const auto &target : targets) {
                        if (target.id == "dreamscapes") continue;
                        const auto initialVersion = versions.value(QString::fromStdString(target.id));
                        if (initialVersion.isEmpty()) continue;
                        if (state->updates.contains(target.id)) continue;
                        const bool productDirectory = target.id == "society";
                        const auto updatePath = productDirectory ? std::filesystem::path(target.path).parent_path()
                                                                 : std::filesystem::path(target.path);
                        auto feed = std::make_unique<SocietyAccountUpdateFeed>(controller->manager(), nullptr, productDirectory);
                        state->updates[target.id] = new ProductUpdateController(std::move(feed), target.id,
                            initialVersion.toStdString(),
                            [accountWorker, state, accountView, ui, &updateOffers, &preparedUpdate, &productUpdateInFlight, &publish, &handoffUpdate]
                            (ProductUpdateSnapshot update) {
                                using Phase = ProductUpdateSnapshot::Phase;
                                if (update.phase == Phase::failed && update.latestVersion.empty() && state->updateAuthenticated) {
                                    const auto generation = ++state->updateRetryGeneration[update.product];
                                    QTimer::singleShot(30000, accountWorker, [state, product = update.product, generation] {
                                        const auto found = state->updates.find(product);
                                        if (state->updateAuthenticated && state->updateChecked && found != state->updates.end() &&
                                            state->updateRetryGeneration[product] == generation)
                                            (void)found->second->execute(ProductUpdateController::Command::check);
                                    });
                                } else if (update.phase != Phase::failed) {
                                    ++state->updateRetryGeneration[update.product];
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
                            }, updatePath, accountWorker, productDirectory);
                        state->updateIdentities[target.id] = {target.path, initialVersion.toStdString()};
                        if (state->updateAuthenticated && state->updateChecked)
                            (void)state->updates[target.id]->execute(ProductUpdateController::Command::check);
                    }
                    };
                    account->reconcileUpdates(updateTargets, initialUpdateVersions);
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
                    stage = "society.account.adapter.creating";
                    traceAccountStartup(stage);
                    account->adapter = new AppsAccountAdapter(controller->manager(),
                        [accountView, accountPresentation, accountStrings, ui
#ifdef SOCIETY_NATIVE_UPDATES
                         ,account,controller,&updateOffers,&preparedUpdate,&productUpdateInFlight,&dreamscapesUpdateInFlight,&publish
#endif
                        ](AppsAccountAdapter::Snapshot snapshot) {
                            traceAccountStartup("society.account.snapshot.published");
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
                                (void)ui.post([accountView, &updateOffers, &preparedUpdate, &productUpdateInFlight, &dreamscapesUpdateInFlight, &publish] {
                                    if (!accountView.lock()) return;
                                    const auto local = updateOffers.take(QStringLiteral("dreamscapes"));
                                    updateOffers.clear();
                                    if (!local.first.isEmpty()) updateOffers.insert(QStringLiteral("dreamscapes"), local);
                                    if (!dreamscapesUpdateInFlight) {preparedUpdate.reset(); productUpdateInFlight = false;}
                                    publish();
                                });
                            }
#endif
                            (void)ui.post([accountView, accountPresentation, accountStrings, snapshot = std::move(snapshot)] {
                                traceAccountStartup("society.account.snapshot.delivered");
                                if (auto model = accountPresentation.lock()) (void)model->update.send(snapshot);
                                if (auto view = accountView.lock())
                                    (void)view->backend_0.execute({.kind = Command::Kind::accountState,
                                        .text = accountStrings->get(snapshot.authenticated ? "account.title" : "account.sign_in"),
                                        .accountReady = true, .accountAuthenticated = snapshot.authenticated});
                            });
                        }, [ui](std::string address) {
                            (void)ui.post([address = std::move(address)] { (void)ii::gui::open_external_url(address); });
                        }, accountWorker);
                    traceAccountStartup("society.account.adapter.ready");
                } catch (...) {
                    traceAccountStartup("society.account.worker.failed");
                    traceAccountStartup(stage);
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
#if defined(SOCIETY_NATIVE_UPDATES) && defined(Q_OS_MACOS)
            refreshUserRelease();
#endif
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
