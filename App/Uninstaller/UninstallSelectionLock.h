#pragma once

#include <QLockFile>
#include <QString>
#include <memory>

namespace society::uninstall {

/// The caller owns the lease and must retain it until deletion has finished.
/// A failed result carries no lease and authorizes no removal.
struct SelectionLockResult final {
    bool ok = false;
    QString error;
    std::unique_ptr<QLockFile> lease;
};

/// Acquires the exact lock used by SharedStorage::setDefaultContainer. The
/// parent is prepared as a same-user private directory before opening it.
[[nodiscard]] SelectionLockResult lockSharedSelection(const QString &selectionPath, int timeoutMs);

} // namespace society::uninstall
