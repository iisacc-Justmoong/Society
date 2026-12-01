#include "UninstallSelectionLock.h"
#include "Shared/SocietyInventoryRuntime.h"

#include <QDir>
#include <QFileInfo>

namespace society::uninstall {

SelectionLockResult lockSharedSelection(const QString &path, int timeoutMs) {
    SelectionLockResult result;
    if (timeoutMs < 0 || !QDir::isAbsolutePath(path) || QDir::cleanPath(path) != path || path.contains(QChar::Null)) {
        result.error = QStringLiteral("The shared selection lock path is invalid."); return result;
    }
    const auto directory = PrivateDirectory{}.execute(nativeInventoryPath(QFileInfo(path).absolutePath()));
    if (!directory.ok) { result.error = QString::fromStdString(directory.error); return result; }
    auto lock = std::make_unique<QLockFile>(path + QStringLiteral(".lock"));
    lock->setStaleLockTime(0);
    if (!lock->tryLock(timeoutMs)) {
        result.error = QStringLiteral("Another application is changing the shared Society drive."); return result;
    }
    result.ok = true;
    result.lease = std::move(lock);
    return result;
}

} // namespace society::uninstall
