#include "ManagedApplicationUpdate.h"

#include <QUuid>
#include <system_error>

using namespace iisacc::updates::native;

ManagedApplicationUpdateResult scheduleManagedApplicationUpdate(
    const ManagedApplicationUpdateRequest &request, const ManagedApplicationUpdateServices &services) noexcept {
#if defined(__APPLE__) && !defined(Q_OS_IOS)
    namespace fs = std::filesystem;
    fs::path staged;
    bool durable = false;
    try {
        if (!services.callbacks.verify || !services.callbacks.applicationsStopped || !services.launchWorker ||
            !services.workerAvailable || !services.workerAvailable() ||
            request.prepared.platform != "macos-arm64" || !request.prepared.stagedPath.is_absolute() ||
            !request.installed.is_absolute()) return ManagedApplicationUpdateResult::rejected;
        const auto gate = prepare_application_gate(request.installed, request.prepared.product);
        if (!gate) return ManagedApplicationUpdateResult::rejected;
        std::error_code error;
        const auto source = fs::symlink_status(request.prepared.stagedPath, error);
        if (error || !fs::is_directory(source) || fs::is_symlink(source)) return ManagedApplicationUpdateResult::rejected;
        const auto sourcePath = fs::canonical(request.prepared.stagedPath, error);
        if (error || sourcePath != request.prepared.stagedPath) return ManagedApplicationUpdateResult::rejected;
        const auto parent = fs::canonical(request.installed.parent_path(), error);
        if (error || parent != request.installed.parent_path()) return ManagedApplicationUpdateResult::rejected;
        const auto insideSource = parent.lexically_relative(sourcePath);
        if (parent == sourcePath || (!insideSource.empty() && *insideSource.begin() != ".."))
            return ManagedApplicationUpdateResult::rejected;
        const auto suffix = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        staged = request.installed.parent_path() / (".society-update-" + suffix);
        if (!fs::create_directory(staged, error) || error) return ManagedApplicationUpdateResult::rejected;
        // The target parent is private and the newly created name is unique.
        // Copy links themselves, never their targets, and preserve root mode so
        // the independent image identity remains identical after the copy.
        for (const auto &entry : fs::directory_iterator(request.prepared.stagedPath))
            fs::copy(entry.path(), staged / entry.path().filename(),
                     fs::copy_options::recursive | fs::copy_options::copy_symlinks);
        fs::permissions(staged, source.permissions(), fs::perm_options::replace);
        ApplicationUpdateJob job{*gate, request.installed, staged, request.prepared.product,
            request.bundleIdentifier, request.developerTeam, request.prepared.baseVersion, request.prepared.version,
            {request.prepared.baseImageSize, request.prepared.baseImageSha256},
            {request.prepared.imageSize, request.prepared.imageSha256}};
        const auto scheduled = schedule_application_update(job, services.callbacks);
        if (scheduled == ApplicationUpdateOutcome::recovery_required) {
            durable = true;
            return ManagedApplicationUpdateResult::recoveryRequired;
        }
        if (scheduled != ApplicationUpdateOutcome::scheduled) {
            fs::remove_all(staged, error);
            return scheduled == ApplicationUpdateOutcome::busy ? ManagedApplicationUpdateResult::busy
                                                               : ManagedApplicationUpdateResult::rejected;
        }
        durable = true;
        return services.launchWorker(*gate) ? ManagedApplicationUpdateResult::scheduled
                                            : ManagedApplicationUpdateResult::recoveryRequired;
    } catch (...) {
        if (!durable && !staged.empty()) { std::error_code error; fs::remove_all(staged, error); }
        return durable ? ManagedApplicationUpdateResult::recoveryRequired : ManagedApplicationUpdateResult::rejected;
    }
#else
    (void)request; (void)services;
    return ManagedApplicationUpdateResult::unsupported;
#endif
}
