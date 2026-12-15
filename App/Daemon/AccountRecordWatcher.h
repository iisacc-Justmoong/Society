#pragma once

#include <QByteArray>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <functional>

// Watches an encrypted account record by a caller-provided non-secret revision.
// Directory events for other records do not change the session. Missing or
// unsafe records have an empty revision and therefore revoke the old session.
// The revision callback and this watcher live on the owning event-loop thread.
class AccountRecordWatcher final : public QObject {
    Q_OBJECT
public:
    // Returns a stable, non-secret revision, or empty on missing/unsafe state.
    using Revision = std::function<QByteArray()>;
    // A positive result identifies an exact revision committed by this owner.
    using OwnRevision = std::function<bool(const QByteArray &)>;
    // Begins watching the supplied directory or its nearest existing ancestor.
    // The callback and its captured data must outlive the watcher.
    AccountRecordWatcher(QString directory, Revision revision, QObject *parent = nullptr,
                         OwnRevision ownRevision = {});

signals:
    // Emitted only when the selected record's revision actually changes.
    void revisionChanged();

private:
    // Reattach after directory creation/removal and compare a fresh revision.
    void reconcile();
    QString directory_;
    Revision revision_;
    OwnRevision ownRevision_;
    QByteArray current_;
    QFileSystemWatcher watcher_;
};

// Queue a session reload on the runtime thread. The current lookup is borrowed
// through the supplied context; both callbacks run only while it exists.
// The watcher identifies the particular session that requested the reload.
[[nodiscard]] bool scheduleAccountRecordReload(
    QObject *context, AccountRecordWatcher *watcher,
    std::function<AccountRecordWatcher *()> current, std::function<void()> reload);
