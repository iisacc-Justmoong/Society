#include "UninstallApplication.h"
#include "NativeUninstaller.generated.h"
#include "UninstallJob.h"
#include "UninstallPlatform.h"
#include "UninstallProcessPlatform.h"
#if defined(_WIN32)
#include "UninstallWindowsMsi.h"
#endif
#include "Shared/SocietyOwnedLocations.h"
#include "Shared/SocietyPathComparison.h"

#include <iiGUI>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextStream>
#if defined(SOCIETY_UPDATE_WORKER) && defined(Q_OS_MACOS)
#include <iiUpdateManager/ApplicationLifecycle.h>
#endif

#include <algorithm>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
namespace fs = std::filesystem;
using namespace society::uninstall;
using View = lvui_generated::NativeUninstaller;

QString qtPath(const fs::path &path) {
#ifdef _WIN32
    return QString::fromStdWString(path.native());
#else
    return QFile::decodeName(path.native().c_str());
#endif
}
std::string display(const QString &text) { return text.toUtf8().toStdString(); }
QString translated(const char *text) { return QCoreApplication::translate("SocietyUninstaller", text); }

struct Prepared final {
    bool ok = false;
    QString error;
    UninstallJobInputs inputs;
    InventorySnapshot preview;
    bool inventoryMissing = false;
    bool protectedLocations = false;
};

// The process boundary supplies the OS locations and executable identity.
// Product internals receive those values explicitly and do not discover paths.
Prepared prepare() {
    Prepared result;
#if defined(Q_OS_MACOS)
    constexpr auto platform = DesktopPlatform::MacOS;
#elif defined(Q_OS_WIN)
    constexpr auto platform = DesktopPlatform::Windows;
#else
    constexpr auto platform = DesktopPlatform::Linux;
#endif
    auto &runtime = result.inputs.runtime;
    runtime.locations = {platform, nativeInventoryPath(QDir::homePath()),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)),
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))};
    const auto configuredSelection = qEnvironmentVariable("SOCIETY_STORAGE_SETTINGS_PATH");
    const auto selection = configuredSelection.isEmpty()
        ? QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath("iisacc/Society/storage.json")
        : configuredSelection;
    runtime.selectionFile = nativeInventoryPath(selection);
    runtime.environmentDrive = nativeInventoryPath(qEnvironmentVariable("SOCIETY_CONTAINER_PATH"));
    runtime.additionalProtectedPaths = sharedGroupProtection(platform, runtime.locations.home,
        nativeInventoryPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)),
        nativeInventoryPath(qEnvironmentVariable("IISACC_SHARED_STORAGE_ROOT")));
    result.inputs.lifecycleRoot = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation))
        .filePath(QStringLiteral("iisacc/society-lifecycle"));
    std::error_code error;
    const auto executable = fs::canonical(nativeInventoryPath(QCoreApplication::applicationFilePath()), error);
    if (error) { result.error = translated("The uninstaller executable could not be identified."); return result; }
    std::string_view mainBundle = "Society.app";
#if defined(Q_OS_MACOS)
    // Only the installation boundary inspects disk. Do not guess if both
    // variants are present; each could belong to a different installation.
    const auto root = executable.parent_path().parent_path().parent_path().parent_path();
    const QFileInfo legacy(qtPath(root / "Society.app"));
    const QFileInfo branded(qtPath(root / "iisacc Society.app"));
    const bool hasLegacy = legacy.exists() || legacy.isSymLink();
    const bool hasBranded = branded.exists() || branded.isSymLink();
    if (hasLegacy && hasBranded) { result.error = translated("More than one Society application is present in this product directory."); return result; }
    if (hasBranded) mainBundle = "iisacc Society.app";
#endif
    result.inputs.installation = installationLayout(platform, executable, mainBundle);
    const auto installation = validateSocietyInstallation(result.inputs.installation);
    if (!installation.ok) { result.error = QString::fromStdString(installation.error); return result; }
#if defined(Q_OS_WIN)
    const auto product = findSocietyWindowsMsi(result.inputs.installation.productRoot);
    if (!product.ok) { result.error = QString::fromStdString(product.error); return result; }
#endif
    const auto protection = readProtectedSocietyPaths(runtime, {});
    if (!protection.ok) { result.error = QString::fromStdString(protection.error); return result; }
    const auto policy = LocationPolicy{}.execute(runtime.locations);
    if (!policy.ok) { result.error = QString::fromStdString(policy.error); return result; }
    const auto status = fs::symlink_status(policy.ledger, error);
    if (error == std::errc::no_such_file_or_directory || status.type() == fs::file_type::not_found) {
        result.inventoryMissing = true;
        result.preview.protectedPaths = protection.paths;
    } else {
        if (error || !fs::is_regular_file(status) || fs::is_symlink(status)) {
            result.error = translated("The Society inventory is unavailable or redirected."); return result;
        }
        std::vector<fs::path> allowed;
        for (const auto &candidate : policy.candidates) allowed.push_back(candidate.path);
        std::mutex mutex;
        const auto inventory = Inventory(policy.ledger, std::move(allowed), mutex).execute({InventoryCommand::Operation::Read, {}, {}});
        if (!inventory.ok) { result.error = QString::fromStdString(inventory.error); return result; }
        result.preview = inventory.snapshot;
        result.preview.protectedPaths.insert(result.preview.protectedPaths.end(), protection.paths.begin(), protection.paths.end());
        result.protectedLocations = std::erase_if(result.preview.owned, [&](const auto &entry) {
            return std::any_of(result.preview.protectedPaths.begin(), result.preview.protectedPaths.end(),
                [&](const auto &path) { return pathsOverlap(path, entry.path); });
        }) != 0;
    }
    result.ok = true;
    return result;
}

UninstallJobPorts platformPorts(const UninstallJobInputs &inputs) {
    const auto layout = inputs.installation;
    const auto root = inputs.lifecycleRoot;
    UninstallJobPorts ports;
    ports.validateInstallation = [layout] {
        const auto valid = validateSocietyInstallation(layout);
        if (!valid.ok) return valid;
#ifdef Q_OS_WIN
        const auto product = findSocietyWindowsMsi(layout.productRoot);
        return UninstallStepResult{product.ok, product.error};
#else
        return UninstallStepResult{true, {}};
#endif
    };
    ports.disableServices = [layout] { return disableSocietyServices(layout); };
    ports.stopProcesses = [layout, root] { return stopSocietyProcesses(layout, root); };
    ports.verifyServices = [layout] {
        const auto disabled = disableSocietyServices(layout);
        if (!disabled.ok) return disabled;
        const auto observed = observeSocietyProcesses(layout.processExecutables);
        if (!observed.ok) return UninstallStepResult{false, observed.error};
        const auto selected = selectSocietyProcesses(layout.processExecutables, observed.processes,
            static_cast<std::uint64_t>(QCoreApplication::applicationPid()));
        if (!selected.ok) return UninstallStepResult{false, selected.error};
        if (!selected.processes.empty()) return UninstallStepResult{false, "A Society process restarted during removal."};
        return UninstallStepResult{true, {}};
    };
#ifdef Q_OS_WIN
    ports.systemManagedPackages = true;
    ports.removeApplications = [layout](const InventorySnapshot &, const std::vector<fs::path> &) {
        const auto valid = validateSocietyInstallation(layout);
        if (!valid.ok) return valid;
        const auto product = findSocietyWindowsMsi(layout.productRoot);
        if (!product.ok) return UninstallStepResult{false, product.error};
        std::string error;
        if (!scheduleSocietyWindowsMsi(product.productCode, error)) return UninstallStepResult{false, error};
        return UninstallStepResult{true, {}, true};
    };
#else
    ports.removeApplications = [](const InventorySnapshot &snapshot, const std::vector<fs::path> &allowed) {
        const auto removed = Cleaner(allowed).execute({snapshot, true, true});
        return UninstallStepResult{removed.ok, removed.error};
    };
#endif
    return ports;
}

QJsonArray pathArray(const std::vector<fs::path> &paths) {
    QJsonArray result;
    for (const auto &path : paths) result.append(qtPath(path));
    return result;
}
QJsonObject report(const UninstallJobResult &result) {
    const auto status = result.sequence.cancelled ? QStringLiteral("cancelled") :
        (result.sequence.pending ? QStringLiteral("pending") : !result.sequence.ok ? QStringLiteral("failed") :
         (!result.unrecorded.empty() ? QStringLiteral("partial") : QStringLiteral("removed")));
    return {{"status", status}, {"failedStep", QString::fromStdString(result.sequence.failedStep)},
        {"error", QString::fromStdString(result.sequence.error)}, {"removed", pathArray(result.removed)},
        {"unrecorded", pathArray(result.unrecorded)}, {"protected", pathArray(result.protectedPaths)}};
}

QString reviewText(const Prepared &prepared) {
    QStringList lines{translated("Society and its recorded application data will be removed."),
        translated("Shared Society drives, personal files and models will be preserved.")};
    if (prepared.inventoryMissing) lines << translated("Some older application data may remain because no inventory was found.");
    if (prepared.protectedLocations) lines << translated("Locations overlapping shared data will be preserved.");
    lines << translated("Applications:");
    for (const auto &path : prepared.inputs.installation.packages) lines << qtPath(path);
    if (!prepared.preview.owned.empty()) {
        lines << translated("Recorded application data:");
        for (const auto &entry : prepared.preview.owned) lines << qtPath(entry.path);
    }
    return lines.join('\n');
}

QString resultText(const UninstallJobResult &result) {
    if (result.sequence.pending)
        return translated("Windows Installer has started. Close this window and check its result; it may request administrator approval or a restart. A Society lifecycle cache may remain.");
    if (!result.sequence.ok) return translated("Removal stopped at %1: %2")
        .arg(QString::fromStdString(result.sequence.failedStep), QString::fromStdString(result.sequence.error));
    if (!result.unrecorded.empty()) {
        QStringList paths;
        for (const auto &path : result.unrecorded) paths << qtPath(path);
        return translated("Society was removed. Unverified application locations were preserved:\n%1").arg(paths.join('\n'));
    }
    return translated("Society and its recorded application data were removed. Shared drives and personal files were preserved.");
}

int runWindow(const Prepared &prepared) {
    ii::gui::Host host(View::options());
    const auto ui = host.executor();
    std::shared_ptr<View::Scope> scope;
    std::optional<ii::gui::WidgetMount> mounted;
    std::optional<UninstallJobResult> pendingResult;
    std::thread worker;
    const auto outcome = host.run({.opened = [&] {
        auto view = View::mount(host, [&](View::Scope &value) {
            auto &vm = value.backend_0;
            vm.title.set(display(translated("Remove Society")));
            vm.reviewText.set(display(prepared.ok ? reviewText(prepared) : prepared.error));
            vm.confirmText.set(display(translated("Remove Society and its recorded application data? Shared drives and personal files will be kept.")));
            vm.resultText.set(display(prepared.error));
            vm.continueText.set(display(translated("Continue"))); vm.removeText.set(display(translated("Remove")));
            vm.cancelText.set(display(translated("Cancel"))); vm.closeText.set(display(translated("Close")));
            vm.review.set(prepared.ok); vm.result.set(!prepared.ok);
            vm.continueAction = [&] { auto &state = scope->backend_0; state.review.set(false); state.confirm.set(true); };
            vm.cancelAction = [&] { (void)host.request_close(); };
            vm.closeAction = [&] { (void)host.request_close(); };
            vm.removeAction = [&] {
                auto &state = scope->backend_0;
                state.confirm.set(false); state.busy.set(true);
                state.resultText.set(display(translated("Removing Society…")));
                const auto inputs = prepared.inputs;
                const std::weak_ptr<View::Scope> weak = scope;
                worker = std::thread([inputs, weak, ui, &pendingResult] {
                    const auto finished = runUninstallJob(true, inputs, platformPorts(inputs));
                    (void)ui.post([weak, finished, &pendingResult] {
                        if (const auto owner = weak.lock()) {
                            if (finished.sequence.pending) pendingResult = finished;
                            auto &state = owner->backend_0;
                            state.resultText.set(display(resultText(finished)));
                            state.busy.set(false); state.result.set(true);
                        }
                    });
                });
            };
        }, &scope);
        if (!view) throw std::runtime_error(view.error().message);
        mounted.emplace(std::move(*view));
    }, .close_requested = [&] { return !scope || !scope->backend_0.busy.get(); }});
    if (worker.joinable()) worker.join();
    if (!outcome) { QTextStream(stderr) << QString::fromStdString(outcome.error().message) << Qt::endl; return 1; }
    return 0;
}
}

int runSocietyUninstaller(int argc, char **argv) {
    QCoreApplication app(argc, argv);
#if defined(SOCIETY_UPDATE_WORKER) && defined(Q_OS_MACOS)
    auto productLease = iisacc::updates::native::protect_product_run(
        std::filesystem::path(QCoreApplication::applicationFilePath().toUtf8().constData()), "society");
    if (!productLease) { QTextStream(stderr) << "Society product update is pending or unavailable." << Qt::endl; return 1; }
#endif
    QCoreApplication::setOrganizationName(QStringLiteral("iisacc"));
    QCoreApplication::setApplicationName(QStringLiteral("Society"));
    const auto arguments = app.arguments().mid(1);
    if (arguments == QStringList{QStringLiteral("--help")}) {
        QTextStream(stdout) << "Society Uninstaller: --preview, --uninstall --confirm, --status\n";
        return 0;
    }
    if (arguments == QStringList{QStringLiteral("--status")}) {
#ifdef Q_OS_WIN
        QTextStream(stdout) << R"({"application":"Uninstaller","windowsInstallerHandoff":true})" << Qt::endl;
#else
        QTextStream(stdout) << R"({"application":"Uninstaller","desktopRemoval":true})" << Qt::endl;
#endif
        return 0;
    }
    const bool preview = arguments == QStringList{QStringLiteral("--preview")};
    const bool remove = arguments == QStringList{QStringLiteral("--uninstall"), QStringLiteral("--confirm")};
    if (!arguments.isEmpty() && !preview && !remove) {
        QTextStream(stderr) << "Use --preview or --uninstall --confirm.\n"; return 2;
    }
    const auto prepared = prepare();
    if (preview) {
        QJsonObject value{{"status", prepared.ok ? "ready" : "unavailable"}, {"error", prepared.error},
            {"inventoryMissing", prepared.inventoryMissing}, {"protected", pathArray(prepared.preview.protectedPaths)}};
        QJsonArray owned;
        for (const auto &entry : prepared.preview.owned) owned.append(qtPath(entry.path));
        value.insert("recorded", owned);
        value.insert("applications", pathArray(prepared.inputs.installation.packages));
        QTextStream(stdout) << QJsonDocument(value).toJson(QJsonDocument::Compact) << Qt::endl;
        return prepared.ok ? 0 : 1;
    }
    if (remove) {
        if (!prepared.ok) { QTextStream(stderr) << prepared.error << Qt::endl; return 1; }
        const auto result = runUninstallJob(true, prepared.inputs, platformPorts(prepared.inputs));
        QTextStream(stdout) << QJsonDocument(report(result)).toJson(QJsonDocument::Compact) << Qt::endl;
        if (result.sequence.pending) return 3;
        return result.sequence.ok && result.unrecorded.empty() ? 0 : 1;
    }
    return runWindow(prepared);
}
