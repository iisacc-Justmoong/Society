#include "AccountRecordWatcher.h"
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QTimer>
#include <utility>

AccountRecordWatcher::AccountRecordWatcher(QString directory, Revision revision, QObject *parent, OwnRevision ownRevision)
    : QObject(parent), directory_(QDir::cleanPath(std::move(directory))), revision_(std::move(revision)),
      ownRevision_(std::move(ownRevision)) {
    current_ = revision_ ? revision_() : QByteArray{};
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { reconcile(); });
    reconcile();
}

void AccountRecordWatcher::reconcile() {
    // The state folder may not exist before the first login. Watching its
    // nearest existing ancestor lets us attach to the final folder after it is
    // created without polling or manufacturing a session directory.
    QStringList wanted;
    auto candidate = directory_;
    while (QDir::isAbsolutePath(candidate)) {
        if (QFileInfo(candidate).isDir()) { wanted.append(candidate); break; }
        const auto parent = QFileInfo(candidate).absolutePath();
        if (parent == candidate) break;
        candidate = parent;
    }
    if (candidate == directory_) {
        const auto parent = QFileInfo(directory_).absolutePath();
        if (parent != directory_ && QFileInfo(parent).isDir()) wanted.append(parent);
    }
    const auto existing = watcher_.directories();
    for (const auto &path : existing) if (!wanted.contains(path)) watcher_.removePath(path);
    for (const auto &path : wanted) if (!existing.contains(path)) watcher_.addPath(path);
    const auto next = revision_ ? revision_() : QByteArray{};
    if (next == current_) return;
    current_ = next;
    // A write by this account object is already reflected in memory. Do not
    // rebuild it; any different external revision or revocation still reloads.
    if (ownRevision_ && ownRevision_(next)) return;
    emit revisionChanged();
}

bool scheduleAccountRecordReload(QObject *context, AccountRecordWatcher *watcher,
                                 std::function<AccountRecordWatcher *()> current,
                                 std::function<void()> reload) {
    if (!context || !watcher || !current || !reload) return false;
    const QPointer<AccountRecordWatcher> origin(watcher);
    QTimer::singleShot(0, context, [origin, current = std::move(current), reload = std::move(reload)] {
        if (origin && current() == origin.data()) reload();
    });
    return true;
}
