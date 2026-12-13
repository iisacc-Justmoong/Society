#include "AccountRecordWatcher.h"
#include <QDir>
#include <QFileInfo>
#include <utility>

AccountRecordWatcher::AccountRecordWatcher(QString directory, Revision revision, QObject *parent)
    : QObject(parent), directory_(QDir::cleanPath(std::move(directory))), revision_(std::move(revision)) {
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
    emit revisionChanged();
}
