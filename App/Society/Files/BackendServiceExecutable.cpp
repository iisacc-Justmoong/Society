#include "BackendServiceExecutable.h"

#include <QDir>
#include <QFileInfo>

namespace society::backend {
QString serviceExecutable(const QString &applicationDirectory, bool windows) {
    if (!QDir::isAbsolutePath(applicationDirectory)) return {};
    const QDir directory(applicationDirectory);
    const auto suffix = windows ? QStringLiteral(".exe") : QString();
    for (const auto &name : {QStringLiteral("SocietyDaemon") + suffix, QStringLiteral("Daemon") + suffix}) {
        const auto candidate = directory.filePath(name);
        const QFileInfo file(candidate);
        if (file.isFile() && file.isExecutable()) return QDir::cleanPath(candidate);
    }
    // iiSDKBuilder packages each plain executable as its own product member:
    // Society[.exe]/bin/Society[.exe] and Daemon[.exe]/bin/Daemon[.exe].
    // Restrict the sibling lookup to that exact layout, so an arbitrary app
    // directory cannot cause an unrelated neighboring executable to start.
    const auto sensitivity = windows ? Qt::CaseInsensitive : Qt::CaseSensitive;
    auto product = directory;
    if (product.dirName().compare(QStringLiteral("bin"), sensitivity) != 0 || !product.cdUp()
        || product.dirName().compare(QStringLiteral("Society") + suffix, sensitivity) != 0 || !product.cdUp()) return {};
    const auto daemon = QStringLiteral("Daemon") + suffix;
    const auto candidate = product.filePath(daemon + QStringLiteral("/bin/") + daemon);
    const QFileInfo file(candidate);
    if (file.isFile() && file.isExecutable()) return QDir::cleanPath(candidate);
    return {};
}
}
