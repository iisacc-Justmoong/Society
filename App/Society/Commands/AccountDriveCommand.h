#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>

// Replace only the currently selected local container on its existing account
// host. The result distinguishes an acknowledged update from a timeout whose
// server outcome is unknown. No source container is moved or deleted.
[[nodiscard]] QJsonObject societyReplaceAccountContainer(const QString &path, int timeoutMs = 30000);

// Inspect only the non-secret drive binding inside an SDK session snapshot.
// Invalid or unrelated saved data never confirms the account update.
[[nodiscard]] bool societySavedAccountContainerMatches(const QByteArray &snapshot, const QString &path,
                                                       const QString &identifier, const QString &host);
