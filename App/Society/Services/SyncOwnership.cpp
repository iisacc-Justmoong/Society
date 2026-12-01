#include <iiFileProvider>
#include "SyncOwnership.h"
#include "ContainerRuntimePath.h"
#include "Shared/AutoreleasePool.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QPromise>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

// One idle worker per active ownership object replaces a new native thread
// every 250 ms. The worker owns its requests, never accesses SyncOwnership,
// and may outlive it while blocked storage I/O completes. Teardown only sets
// a stop flag and never joins that potentially blocked operation.
class SyncOwnership::ValidationWorker final {
    struct Request final {
        QString directory;
        Validator validator;
        std::shared_ptr<QPromise<bool>> promise;
    };
    struct State final {
        std::mutex mutex;
        std::condition_variable changed;
        std::optional<Request> pending;
        bool stopping = false;
    };
public:
    ValidationWorker() : state_(std::make_shared<State>()) {
        std::thread([state = state_] {
            for (;;) {
                std::optional<Request> request;
                {
                    std::unique_lock lock(state->mutex);
                    state->changed.wait(lock, [&] { return state->stopping || state->pending.has_value(); });
                    if (state->stopping) return;
                    request = std::move(state->pending);
                    state->pending.reset();
                }
                society::withAutoreleasePool([&] {
                    try { request->promise->addResult(request->validator(request->directory)); }
                    catch (...) { request->promise->addResult(false); }
                    request->promise->finish();
                });
            }
        }).detach();
    }
    ~ValidationWorker() {
        std::optional<Request> abandoned;
        {
            std::lock_guard lock(state_->mutex);
            state_->stopping = true;
            abandoned = std::move(state_->pending);
            state_->pending.reset();
        }
        state_->changed.notify_one();
        if (abandoned) {
            try { abandoned->promise->addResult(false); abandoned->promise->finish(); }
            catch (...) { /* Destruction must remain nonblocking and nonthrowing. */ }
        }
    }
    bool submit(QString directory, Validator validator, std::shared_ptr<QPromise<bool>> promise) {
        {
            std::lock_guard lock(state_->mutex);
            if (state_->stopping || state_->pending) return false;
            state_->pending.emplace(Request{std::move(directory), std::move(validator), std::move(promise)});
        }
        state_->changed.notify_one();
        return true;
    }
private:
    std::shared_ptr<State> state_;
};

SyncOwnership::SyncOwnership(QString directory, bool foreground, QObject *parent, Validator validator)
    : QObject(parent), m_directory(std::move(directory)), m_foreground(foreground),
      m_validator(validator ? std::move(validator) : Validator(societyContainerRuntimePath)) {
    m_timer.setInterval(250);
    connect(&m_timer, &QTimer::timeout, this, &SyncOwnership::reconcile);
}
SyncOwnership::~SyncOwnership() { stop(); }
bool SyncOwnership::setDirectory(const QString &directory) {
    if (m_retired) return false;
    if (m_directory == directory && m_timer.isActive()) return true;
    stop(); m_directory = directory;
    return !m_directory.isEmpty() && start();
}
bool SyncOwnership::start() {
    if (m_retired) return false;
    if (m_timer.isActive()) return true;
    if (!societyContainerRuntimePath(m_directory) || m_directory.isEmpty() || !iiFileProvider::Directory::isAbsolutePath(m_directory) || QFileInfo(m_directory).isSymLink()
        || !iiFileProvider::Directory().mkpath(m_directory) || !iiFileProvider::FileDevice::setPermissions(m_directory, iiFileProvider::FileDevice::ReadOwner | iiFileProvider::FileDevice::WriteOwner | iiFileProvider::FileDevice::ExeOwner)) {
        m_error = "sync_runtime_directory_unavailable"; return false;
    }
    m_priority = std::make_unique<iiFileProvider::LockFile>(iiFileProvider::Directory(m_directory).filePath("foreground.lock"));
    m_owner = std::make_unique<iiFileProvider::LockFile>(iiFileProvider::Directory(m_directory).filePath("owner.lock"));
    m_priority->setStaleLockTime(0); m_owner->setStaleLockTime(0);
    m_timer.start(); updateOwnership(); reconcile(); return true;
}
void SyncOwnership::release() {
    if (!m_owned) return;
    m_owned = false;
    // Slots synchronously stop the old transport before another process enters.
    emit ownershipChanged(false); m_owner->unlock();
}
void SyncOwnership::stop() {
    ++m_generation;
    m_timer.stop(); release(); m_owner.reset(); m_priority.reset();
    m_validationWorker.reset();
}
void SyncOwnership::retainUntilProcessExit() {
    if (m_retired) return;
    m_retired = true;
    ++m_generation;
    m_timer.stop();
    m_validationWorker.reset();
    m_owned = false;
    // QLockFile owns a PID-marked on-disk lease. Releasing it while an async
    // sync worker is still draining would admit another writer too early.
    // Keep locked objects alive for the remaining process lifetime; the next
    // process recovers their stale markers once this PID has actually exited.
    if (m_owner && m_owner->isLocked()) (void)m_owner.release();
    else m_owner.reset();
    if (m_priority && m_priority->isLocked()) (void)m_priority.release();
    else m_priority.reset();
}
void SyncOwnership::reconcile() {
    if (m_validating) {
        if (!m_validation.isFinished()) return;
        const bool valid = m_validation.result();
        m_validating = false;
        if (m_validationGeneration == m_generation) {
            if (!valid) { stop(); return; }
            updateOwnership();
        }
    }
    m_validationGeneration = m_generation;
    m_validating = true;
    auto promise = std::make_shared<QPromise<bool>>();
    promise->start();
    m_validation = promise->future();
    if (!m_validationWorker) m_validationWorker = std::make_unique<ValidationWorker>();
    if (!m_validationWorker->submit(m_directory, m_validator, promise)) {
        promise->addResult(false);
        promise->finish();
    }
}
void SyncOwnership::updateOwnership() {
    if (m_foreground) {
        if (!m_priority->isLocked() && !m_priority->tryLock()) return;
    } else if (QFileInfo::exists(iiFileProvider::Directory(m_directory).filePath("foreground.lock"))) {
        // tryLock also recovers a lease left behind by a crashed GUI process.
        if (!m_priority->tryLock()) { release(); return; }
        m_priority->unlock();
    }
    if (!m_owned && m_owner->tryLock()) { m_owned = true; emit ownershipChanged(true); }
}
bool SyncOwnership::rememberContainer(const QString &path) {
    if (!m_foreground || !m_owned || !iiFileProvider::Directory::isAbsolutePath(path)) return false;
    const auto selected = iiSocietyContainer::SharedStorage::open({}, nullptr, true);
    if (!selected || selected->drive().rootPath() != iiFileProvider::Directory::cleanPath(path) || !societyContainerRuntimePath(m_directory)) return false;
    if (storedContainer() == iiFileProvider::Directory::cleanPath(path)) return true;
    iiFileProvider::SaveFile file(iiFileProvider::Directory(m_directory).filePath("container.json"));
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"container", iiFileProvider::Directory::cleanPath(path)}}).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(iiFileProvider::FileDevice::ReadOwner | iiFileProvider::FileDevice::WriteOwner)
        && file.write(bytes) == bytes.size() && file.commit();
}
QString SyncOwnership::storedContainer() const {
    iiFileProvider::FileDevice file(iiFileProvider::Directory(m_directory).filePath("container.json"));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 16384) return {};
    const auto record = QJsonDocument::fromJson(file.readAll()).object();
    const auto path = record.value("container").toString();
    return record.value("version").toInt() == 1 && iiFileProvider::Directory::isAbsolutePath(path) ? path : QString();
}
