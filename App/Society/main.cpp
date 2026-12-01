#include "Society/ApplicationLifetime.h"
#include "Society/ContainerFileOpenHandler.h"
#include "Society/Drive/DriveController.h"
#include "Society/Native/LegacyNavigationBridge.h"
#include "Society/Native/NativeNotificationCenterSurface.h"
#ifdef SOCIETY_NATIVE_UPDATES
#include "Society/Native/LegacyPreferencesUpdateBridge.h"
#endif
#include "Society/Native/LegacyWorkspaceBridge.h"
#include "Society/Semantics/SemanticRepository.h"
#include "Society/Files/CanvasFilePreview.h"
#include "backend/runtime/appentry.h"
#include <iiSocietyHelper>
#include <iiSocietyContainer>
#include <QQuickWindow>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQml/qqml.h>
#ifdef SOCIETY_UNINSTALL_INVENTORY
#include "Shared/SocietyInventoryRuntime.h"
#include "Shared/UninstallLifecycleGate.h"
#include "Shared/SocietyShutdownChannel.h"
#include <QDebug>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <memory>
#include <optional>
#endif
#ifdef SOCIETY_WITH_LOCAL_MCP
#include "Society/Mcp/SocietyMcp.h"
#endif
#if defined(SOCIETY_NATIVE_QUESTION_PRESENTER) || defined(SOCIETY_NATIVE_ACCOUNT_PRESENTER) || defined(SOCIETY_NATIVE_PHOTO_PRESENTER)
#include "Society/Native/OverlayShutdown.h"
#endif
#ifdef SOCIETY_NATIVE_PHOTO_PRESENTER
#include "Society/Native/NativePhotoPresenter.h"
#endif
#ifdef SOCIETY_NATIVE_ACCOUNT_PRESENTER
#include "Society/Native/NativeAccountPresenter.h"
#include <iiAccountManager>
#endif
#include "Society/Services/SocietyRuntime.h"
#include "Society/Services/SyncOwnership.h"
#include "Society/State/GroupSessionStore.h"
#include <QDir>
#include "Society/Account/AccountController.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <QtConcurrent/QtConcurrentRun>
#ifdef SOCIETY_LIFECYCLE_RUNTIME_PROBE
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#endif
#include "Society/Network/NetworkDriveController.h"
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
#include "Society/Network/MobileSyncActivity.h"

#endif
#ifdef SOCIETY_ACCOUNT_RUNTIME_PROBE
void societyAccountRuntimeProbe(QObject *root);
#endif
#ifdef SOCIETY_GROUP_STATE_RUNTIME_PROBE
void societyGroupStateRuntimeProbe(QObject *root);
#endif
#ifdef SOCIETY_DASHBOARD_RUNTIME_PROBE
void societyDashboardRuntimeProbe(QObject *root);
#endif
#ifdef SOCIETY_FILES_RUNTIME_PROBE
void societyFilesRuntimeProbe(QObject *root);
#endif
#ifdef SOCIETY_LIFECYCLE_RUNTIME_PROBE
void societyLifecycleRuntimeProbe(QQmlApplicationEngine &engine);
#endif
#ifdef SOCIETY_IOS_FILES_INTEGRATION_TEST
#include <QTimer>
extern "C" void society_ios_files_integration_test();
#endif
#ifdef Q_OS_MACOS
#include "Daemon/platform/macos/ServiceRegistration.h"
#endif

// Keep Qt's generated type registrar alive under Windows LTO and section GC.
void qml_register_types_Society();

int main(int argc, char *argv[])
{
#ifdef SOCIETY_LIFECYCLE_RUNTIME_PROBE
    if (const auto *probe = std::getenv("SOCIETY_LIFECYCLE_PROBE"); probe && std::strcmp(probe, "1") == 0) {
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        std::fprintf(stderr, "SOCIETY_LIFECYCLE main_ms=%lld\n", static_cast<long long>(now));
        std::fflush(stderr);
    }
#endif
#ifdef Q_OS_ANDROID
    qputenv("ANDROID_OPENSSL_SUFFIX", "_3");
#endif
#ifdef Q_OS_MACOS
    if (argc >= 2 && (QString::fromLocal8Bit(argv[1]) == "--daemon-service" ||
                      QString::fromLocal8Bit(argv[1]) == "--container-monitor-service")) {
        QCoreApplication app(argc, argv);
        const auto command = argc > 2 ? QString::fromLocal8Bit(argv[2]) : "status";
#ifdef SOCIETY_LIFECYCLE_GATE
        // Unregistration must remain possible while the remover has the
        // exclusive lease; registration must not bypass that lease.
        std::optional<society::uninstall::GateLease> serviceLease;
        if (command == QStringLiteral("register") && !qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
            using namespace society::uninstall;
            const auto root = nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation))
                / "iisacc" / "society-lifecycle";
            const auto directory = PrivateDirectory{}.execute(root);
            auto gate = directory.ok ? LifecycleGate(root / "active.lock").execute(GateMode::Shared) : GateResult{};
            if (!directory.ok || !gate.ok) {
                QTextStream(stdout) << R"({"ok":false,"error":"Society is being removed or its lifecycle gate is unavailable."})" << Qt::endl;
                return 1;
            }
            serviceLease.emplace(std::move(gate.lease));
        }
#endif
        const auto result = QString::fromLocal8Bit(argv[1]) == "--daemon-service"
            ? societyDaemonRegistration(command) : societyContainerMonitorRegistration(command);
        QTextStream(stdout) << QJsonDocument(QJsonObject::fromVariantMap(result)).toJson(QJsonDocument::Compact) << Qt::endl;
        return result.value("ok").toBool() ? 0 : 1;
    }
#endif
    QCoreApplication::setOrganizationName(QStringLiteral("iisacc"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("iisacc.com"));
    QString lifecycleRoot;
#ifdef SOCIETY_LIFECYCLE_GATE
    // The lease is acquired before constructing the product runtime and stays
    // alive until it exits. Diagnostics and isolated tests never claim it.
    std::optional<society::uninstall::GateLease> lifecycleLease;
    if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
        using namespace society::uninstall;
        lifecycleRoot = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation))
            .filePath(QStringLiteral("iisacc/society-lifecycle"));
        const auto root = nativeInventoryPath(lifecycleRoot);
        const auto directory = PrivateDirectory{}.execute(root);
        if (!directory.ok) { qCritical().noquote() << "Society lifecycle:" << QString::fromStdString(directory.error); return 1; }
        auto gate = LifecycleGate(root / "active.lock").execute(GateMode::Shared);
        if (!gate.ok) { qCritical().noquote() << "Society lifecycle:" << QString::fromStdString(gate.error); return 1; }
        lifecycleLease.emplace(std::move(gate.lease));
    }
#endif
    iiSocietyContainer::FileOperations::setRelocationHandler(
        [](const QString &container, const QString &source, const QString &destination,
           iiSocietyContainer::FileOperations::RelocationPhase phase) {
            SemanticRepository repository(container, QStringLiteral("urn:iisacc:society:file-operation"));
            using Phase = iiSocietyContainer::FileOperations::RelocationPhase;
            if (phase == Phase::Prepare) repository.prepareRelocation(source, destination);
            else if (phase == Phase::Commit) repository.commitRelocation(source, destination);
            else repository.cancelRelocation(source, destination);
        });
    qml_register_types_Society();
    qmlRegisterType<NativeNotificationCenterSurface>("Society", 1, 0, "NotificationPopover");
    lvrs::QmlAppLaunchSpec launchSpec;
    launchSpec.bootstrap.applicationName = QStringLiteral("Society");
    launchSpec.bootstrap.quickStyleName = QStringLiteral("Basic");
    launchSpec.moduleUri = QStringLiteral("Society");
    launchSpec.rootObject = QStringLiteral("Main");
    launchSpec.qmlImportPaths.append(QString::fromUtf8(SOCIETY_LVRS_QML_IMPORT_PATH));
    launchSpec.configureEngine = [lifecycleRoot](QQmlApplicationEngine &engine) {
#ifdef SOCIETY_LIFECYCLE_GATE
        if (!lifecycleRoot.isEmpty()) {
            auto *app = QCoreApplication::instance();
            const auto channel = society::uninstall::installSocietyShutdownChannel(app, lifecycleRoot,
                static_cast<quint64>(QCoreApplication::applicationPid()), [app] { app->quit(); });
            if (!channel.ok) {
                qCritical().noquote() << "Society shutdown channel:" << channel.error;
                QTimer::singleShot(0, app, &QCoreApplication::quit);
            }
        }
#endif
#ifdef SOCIETY_UNINSTALL_INVENTORY
        if (!qEnvironmentVariableIsSet("SOCIETY_TEST_OUTPUT_DIR")) {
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
            auto *inventoryWorker = new QThreadPool(&engine);
            inventoryWorker->setMaxThreadCount(1);
            const auto record = [state, inventoryWorker](const QString &drive) {
                const auto path = nativeInventoryPath(drive);
                inventoryWorker->start([state, path] {
                    const auto result = recordRuntimeSocietyInventory(state->inputs, path, state->mutex);
                    if (!result.ok) qWarning().noquote() << "Society uninstall inventory:" << QString::fromStdString(result.error);
                });
            };
            record({});
            auto *inventoryRefresh = new QTimer(&engine);
            inventoryRefresh->setInterval(30000);
            QObject::connect(inventoryRefresh, &QTimer::timeout, &engine, [record] { record({}); });
            inventoryRefresh->start();
            QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
                [&engine, record](QObject *root, const QUrl &) {
                    auto *drive = root ? root->findChild<DriveController *>() : nullptr;
                    if (!drive) return;
                    const QPointer<DriveController> guarded(drive);
                    QObject::connect(drive, &DriveController::locationChanged, &engine,
                        [guarded, record] { if (guarded) record(guarded->rootPath()); });
                    record(drive->rootPath());
                });
        }
#endif
#if defined(SOCIETY_NATIVE_QUESTION_PRESENTER) || defined(SOCIETY_NATIVE_ACCOUNT_PRESENTER) || defined(SOCIETY_NATIVE_PHOTO_PRESENTER)
        auto* overlayShutdown = new society::native::OverlayShutdown(&engine);
#endif
#ifdef SOCIETY_NATIVE_ACCOUNT_PRESENTER
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
            [&engine, overlayShutdown](QObject* root, const QUrl&) {
                if (!root) return;
                auto* account = root->findChild<AccountController*>(QStringLiteral("societyAccount"));
                auto* legacy = root->findChild<iisacc::accounts::AccountViews*>(QStringLiteral("accountViews"));
                if (account && legacy)
                    (void)society::native::installNativeAccountPresenter(root, account->manager(), legacy, &engine, overlayShutdown);
            });
#endif
#ifdef SOCIETY_NATIVE_PHOTO_PRESENTER
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
            [&engine, overlayShutdown](QObject* root, const QUrl&) {
                if (root) (void)society::native::installNativePhotoPresenter(root, &engine, overlayShutdown);
            });
#endif
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
            [](QObject *root, const QUrl &) {
                if (auto *window = qobject_cast<QQuickWindow *>(root)) {
                    LegacyNavigationBridge::install(window);
                    LegacyWorkspaceBridge::install(window);
#ifdef SOCIETY_NATIVE_UPDATES
                    if (auto *account = root->findChild<AccountController *>(QStringLiteral("societyAccount")))
                        LegacyPreferencesUpdateBridge::install(window, account->manager());
#endif
                }
            });
#ifdef SOCIETY_LIFECYCLE_RUNTIME_PROBE
        societyLifecycleRuntimeProbe(engine);
#endif
        auto *fileOpen = new ContainerFileOpenHandler(&engine);
        qGuiApp->installEventFilter(fileOpen);
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, fileOpen,
            [fileOpen](QObject *root, const QUrl &) {
                if (!root) return;
                const QPointer<QObject> guardedRoot(root);
                fileOpen->setAccountOpener([guardedRoot] {
                    if (!guardedRoot) return;
                    QMetaObject::invokeMethod(guardedRoot, "openAccount");
                    if (auto *window = qobject_cast<QQuickWindow *>(guardedRoot.data())) {
                        if (window->visibility() == QWindow::Minimized) window->showNormal();
                        window->raise(); window->requestActivate();
                    }
                });
                auto *drive = root->findChild<DriveController *>();
                if (!drive) return;
                const QPointer<DriveController> guarded(drive);
                fileOpen->setOpener([guarded](const QUrl &url) {
                    if (!guarded || guarded->busy()) return false;
                    guarded->openContainerImage(url); return true;
                });
                QObject::connect(drive, &DriveController::systemChanged, fileOpen, [fileOpen] { fileOpen->flush(); });
            });

        configureApplicationLifetime(engine);
        registerSocietyCanvasFilePreview();
        engine.addImageProvider(QStringLiteral("society-preview"), new iiSocietyContainer::PreviewProvider);
#ifdef Q_OS_MACOS
        const auto bundledQml = QDir(QCoreApplication::applicationDirPath()).filePath("../Resources/qml");
        if (QDir(bundledQml).exists())
            engine.addImportPath(bundledQml);
#endif
        auto *applicationLinks = new iiSocietyContainer::SocietyApplication(&engine);
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, applicationLinks,
            [applicationLinks](QObject *root, const QUrl &) {
                if (!root) return;
                QObject::connect(applicationLinks, &iiSocietyContainer::SocietyApplication::generationHistoryRequested,
                    root, [root] {
                        QMetaObject::invokeMethod(root, "showStorage", Q_ARG(QVariant, QStringLiteral("generation-history")));
                        if (auto *window = qobject_cast<QQuickWindow *>(root)) {
                            if (window->visibility() == QWindow::Minimized) window->showNormal();
                            window->raise();
                            window->requestActivate();
                        }
                    });
                applicationLinks->listen();
            });
#ifdef SOCIETY_WITH_LOCAL_MCP
#ifdef SOCIETY_NATIVE_QUESTION_PRESENTER
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
            [&engine, overlayShutdown](QObject* root, const QUrl&) { if (root) installSocietyMcp(root, &engine, overlayShutdown); });
#else
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &engine,
            [&engine](QObject* root, const QUrl&) { if (root) installSocietyMcp(root, &engine, nullptr); });
#endif
#endif
        QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/branding/Society.png")));
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
        QGuiApplication::setDesktopFileName(QStringLiteral("com.iisacc.society"));
#endif
#ifdef SOCIETY_IOS_FILES_INTEGRATION_TEST
        QTimer::singleShot(2000, &engine, society_ios_files_integration_test);
#endif
        auto *runtime = new SocietyRuntime(
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
            true,
#else
            false,
#endif
            {}, &engine);
        auto *helper = runtime->helper();
        helper->setObjectName(QStringLiteral("societyHelper"));
        engine.rootContext()->setContextProperty(QStringLiteral("societyHelper"), helper);
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, runtime,
            [helper](QObject *root, const QUrl &) {
                if (root) {
                    if (auto *drive = root->findChild<DriveController *>()) {
                        auto *files = helper->fileSystem();
                        const auto select = [drive, files] {
                            if (drive->hasDrive() && (files->rootPath() != drive->rootPath() || files->containerId() != drive->identifier()))
                                files->open(drive->rootPath());
                        };
                        QObject::connect(drive, &DriveController::locationChanged, files, select);
                        QObject::connect(files, &iiSocietyHelper::FileSystem::containerStateChanged, drive, [drive, files] {
                            const auto state = files->containerState();
                            if (drive->hasDrive() && state.value("rootPath").toString() == drive->rootPath()
                                && state.value("containerId").toString() == drive->identifier()) drive->refreshFromDisk();
                        });
                        select();
                    }
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID)
                    {
                        if (auto *network = root->findChild<NetworkDriveController *>("networkDriveController")) {
                            network->setRuntimeEnabled(false);
                            auto *ownership = new SyncOwnership({}, true, network);
                            QObject::connect(ownership, &SyncOwnership::ownershipChanged, network, [ownership, network](bool owned) {
                                network->setRuntimeEnabled(owned);
                                if (owned && !network->containerPath().isEmpty()) ownership->rememberContainer(network->containerPath());
                            });
                            const auto selectRuntime = [ownership, network] {
                                const auto storage = network->containerPath().isEmpty() ? std::optional<iiSocietyContainer::SharedStorage>{}
                                    : iiSocietyContainer::SharedStorage::open(network->containerPath(), nullptr, true);
                                ownership->setDirectory(storage ? storage->runtimePath(QStringLiteral("sync")) : QString());
                                if (ownership->owned() && !network->containerPath().isEmpty()) ownership->rememberContainer(network->containerPath());
                            };
                            QObject::connect(network, &NetworkDriveController::configurationChanged, ownership, selectRuntime);
                            QObject::connect(qGuiApp, &QCoreApplication::aboutToQuit, ownership, [ownership, network] {
                                ownership->retainUntilProcessExit();
                                network->shutdownForProcessExit();
                            });
                            selectRuntime();
                        }
                    }
#endif
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
                    if (auto *network = root->findChild<NetworkDriveController *>("networkDriveController")) {
                        const auto updateScreen = [network] {
                            societySetSyncScreenActive(societySyncNeedsScreen(network->synchronizing(),
                                network->connected(), QGuiApplication::applicationState()));
                        };
                        QObject::connect(network, &NetworkDriveController::synchronizationChanged, network, updateScreen);
                        QObject::connect(network, &NetworkDriveController::stateChanged, network, updateScreen);
                        QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, network, updateScreen);
                        QObject::connect(network, &QObject::destroyed, qGuiApp, [] { societySetSyncScreenActive(false); });
                        updateScreen();
                    }
#endif
                    if (auto *account = root->findChild<AccountController *>(QStringLiteral("societyAccount"))) {
                        helper->setAccountManager(account->manager());
                        if (!account->startLocalHelperBroker()) qWarning() << "Society local helper service is unavailable.";
                    }
#ifdef SOCIETY_ACCOUNT_RUNTIME_PROBE
                    societyAccountRuntimeProbe(root);
#endif
#ifdef SOCIETY_GROUP_STATE_RUNTIME_PROBE
                    societyGroupStateRuntimeProbe(root);
#endif
#ifdef SOCIETY_DASHBOARD_RUNTIME_PROBE
                    societyDashboardRuntimeProbe(root);
#endif
#ifdef SOCIETY_FILES_RUNTIME_PROBE
                    societyFilesRuntimeProbe(root);
#endif
                }
            });
        auto *inbox = runtime->inbox();
        inbox->setObjectName(QStringLiteral("societyInbox"));
        engine.rootContext()->setContextProperty(QStringLiteral("societyInbox"), inbox);
        QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, runtime, &SocietyRuntime::setApplicationState);
        runtime->setApplicationState(QGuiApplication::applicationState());
#ifdef Q_OS_MACOS
        // Isolated SDK/app tests must not change the user's login services.
        if (!qEnvironmentVariableIsSet("SOCIETY_HELPER_DIRECTORY")) {
            // ServiceManagement may contact launchd or wait for a system
            // response. It must not delay QML creation on the GUI thread.
            (void)QtConcurrent::run([] {
                const auto result = societyDaemonRegistration("register");
                if (!result.value("ok").toBool()) qWarning() << "Society daemon service" << result;
                const auto monitor = societyContainerMonitorRegistration("register");
                if (!monitor.value("ok").toBool()) qWarning() << "Society container monitor service" << monitor;
            });
        }
#endif
    };
    for (int index = 1; index < argc; ++index) {
        if (QString::fromLocal8Bit(argv[index]) == QStringLiteral("--container") && index + 1 < argc) {
            launchSpec.initialProperties.insert(QStringLiteral("initialContainerPath"), QString::fromLocal8Bit(argv[++index]));
        }
    }

    return lvrs::runBootstrappedQmlApp(argc, argv, launchSpec);
}
