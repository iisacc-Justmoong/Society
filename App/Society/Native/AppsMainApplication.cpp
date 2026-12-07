#include "AppsMainApplication.h"
#include "AppsCatalogueProjection.h"
#include "AppsMainAgentCatalog.h"
#include "AppsMain.generated.h"
#include "Society/Environment/AppInstallController.h"
#include "Society/Environment/EnvironmentAppsModel.h"

#include <iiGUI>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcess>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>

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
#endif

// The resource is linked from the existing catalogue adapter library. Referencing
// it explicitly prevents static linkers from discarding the bundled artwork.
static void initializeAppsResources() { Q_INIT_RESOURCE(NativeAppsAssets); }

namespace {
using View = lvui_generated::AppsMain;
using Command = AppsMainCommand;
using Effect = AppsMainEffect;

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

/// Inspect only the two user-accessible application locations accepted by the
/// existing catalogue. No directory or application is created or launched.
QString installedPath(const QString &name) {
#if defined(Q_OS_MACOS)
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + QStringLiteral("/Applications")}) {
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

/// Copy a bundled image into iiGUI-owned storage. The returned raster does not
/// borrow QImage memory and can outlive this call.
std::shared_ptr<const ii::gui::RasterImage> readIcon(const QString &name) {
    auto image = QImage(QStringLiteral(":/society/apps/") + name + QStringLiteral(".png"))
        .convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull()) return {};
    const auto width = std::uint32_t(image.width()), height = std::uint32_t(image.height());
    std::vector<std::uint8_t> bytes(std::size_t(width) * height * 4);
    for (std::uint32_t y = 0; y < height; ++y)
        std::copy_n(image.constScanLine(int(y)), std::size_t(width) * 4, bytes.data() + std::size_t(y) * width * 4);
    auto raster = ii::gui::rgba_image(width, height, std::move(bytes));
    return raster ? std::move(*raster) : std::shared_ptr<const ii::gui::RasterImage>{};
}

/// This state is accessed only by the dedicated Qt event thread. The iiGUI UI
/// thread communicates with it through queued value copies.
struct InstallerThreadState final {
    AppInstallController *controller = nullptr;
    QString productId;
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
        QTextStream(stdout) << "Society 0.1.0 opens the Apps window.\n"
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
    for (const auto &name : {QStringLiteral("search"), QStringLiteral("application-alt")}) {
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

    ii::gui::Host host(View::options());
    const auto ui = host.executor();
    std::shared_ptr<View::Scope> scope;
    std::optional<ii::gui::WidgetMount> mounted;
    QThread installerThread;
    QObject *worker = nullptr;
    auto installer = std::make_shared<InstallerThreadState>();
    std::atomic<bool> initializationFailed{false};

    // The catalogue remains on the host thread. Projection and the state
    // transition are pure value operations; neither can open or install a file.
    const auto publish = [&] {
        if (!scope) return;
        observeCatalogue(catalogue, input);
        Command command{.kind = Command::Kind::catalogue};
        command.products = AppsCatalogueProjection{}.execute(input);
        (void)scope->backend_0.execute(command);
        if (known.isEmpty()) (void)scope->backend_0.execute({.kind = Command::Kind::unavailable});
    };
    const auto refresh = [&] { catalogue.refresh(); publish(); };
    QObject::connect(&catalogue, &EnvironmentAppsModel::changed, &application, publish, Qt::DirectConnection);

    std::function<void(const Command &)> dispatch;
    dispatch = [&](const Command &command) {
        if (!scope) return;
        const auto effect = scope->backend_0.execute(command);
        const auto id = QString::fromStdString(effect.productId);
        if (effect.kind == Effect::Kind::refresh) { refresh(); return; }
        if (effect.kind == Effect::Kind::cancel && worker) {
            QMetaObject::invokeMethod(worker, [installer] {
                if (installer->controller) (void)installer->controller->execute({.kind = AppsInstallCommand::Kind::cancel});
            }, Qt::QueuedConnection);
            return;
        }
        if (effect.kind != Effect::Kind::install && effect.kind != Effect::Kind::open) return;
        catalogue.refresh();
        QVariantMap current;
        for (const auto &entry : catalogue.apps()) {
            const auto value = entry.toMap();
            if (value.value("id").toString() == id) { current = value; break; }
        }
        if (effect.kind == Effect::Kind::open) {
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
        (void)scope->backend_0.execute({.kind = Command::Kind::operation, .text = "Preparing installer…",
                                       .id = effect.productId, .phase = AppsInstallPhase::downloading});
        const std::weak_ptr<View::Scope> weak = scope;
        QMetaObject::invokeMethod(worker, [installer, release, id, weak, ui] {
            installer->productId = id;
            if (!installer->controller || !installer->controller->execute({.kind = AppsInstallCommand::Kind::start, .release = release}))
                (void)ui.post([weak, id] {
                    if (const auto live = weak.lock())
                        (void)live->backend_0.execute({.kind = Command::Kind::operation, .text = "The installer could not be started.",
                                                      .id = id.toStdString(), .phase = AppsInstallPhase::failed});
                });
        }, Qt::QueuedConnection);
    };

    (void)host.set_application_activity_handler([&](bool active) { if (active) refresh(); });
    const auto result = host.run({
        .opened = [&] {
            auto view = View::mount(host, [&](View::Scope &value) {
                auto &vm = value.backend_0;
                vm.iconSource = *iconSource;
                vm.version.set(std::string("Society ") + SOCIETY_APP_VERSION);
                vm.showAll = [&] { dispatch({.kind = Command::Kind::all}); };
                vm.showInstalled = [&] { dispatch({.kind = Command::Kind::installed}); };
                vm.searchChanged = [&](const std::string &text) { dispatch({.kind = Command::Kind::search, .text = text}); };
                vm.selectProduct = [&](const std::string &id) {
                    return [&, id] { dispatch({.kind = Command::Kind::select, .text = id}); };
                };
                vm.primaryAction = [&] { dispatch({.kind = Command::Kind::primaryAction}); };
                vm.retryCatalogue = [&] { dispatch({.kind = Command::Kind::refresh}); };
            }, &scope);
            if (!view) throw std::runtime_error(view.error().message);
            mounted.emplace(std::move(*view));
            publish();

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
        }
    });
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
