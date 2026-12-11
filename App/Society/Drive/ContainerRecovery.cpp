#include "ContainerRecovery.h"
#include <iiSocietyContainer>
#include <iiFileProviderDevice.h>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace society::drive {
ContainerRecoveryResult ContainerRecovery::execute(const ContainerRecoveryInput &input) const
{
    const auto permitted = [&] { return input.allowed && input.allowed->load(std::memory_order_acquire); };
    const auto fail = [](const char *code) { return ContainerRecoveryResult{false, QString::fromLatin1(code)}; };
    if (!permitted()) return fail("container_recovery_cancelled");
    const QFileInfo package(input.package), settings(input.settings);
    if (!package.isAbsolute() || !settings.isAbsolute() || package.isSymLink() || !package.isDir()
        || !package.fileName().endsWith(".societycontainer", Qt::CaseInsensitive)
        || package.canonicalFilePath() != QDir::cleanPath(input.package)) return fail("invalid_container");
    QString reason;
    const auto storage = iiSocietyContainer::SharedStorage::inspect(package.canonicalFilePath(), &reason);
    if (!storage || !storage->drive().isReady()) return fail("container_unavailable");
    const auto id = storage->drive().identifier();
    if (id.isEmpty() || (!input.userSelected && (input.expectedId.isEmpty() || id != input.expectedId)))
        return fail("container_identity_mismatch");
    if (!QDir().mkpath(settings.absolutePath())) return fail("container_settings_unavailable");
    iiFileProvider::LockFile lock(input.settings + ".lock");
    if (!lock.tryLock(1000)) return fail("container_settings_busy");
    if (!permitted()) return fail("container_recovery_cancelled");
    const QFileInfo current(input.settings);
    if (current.isSymLink() || current.isJunction()) return fail("container_settings_invalid");
    if (current.exists()) {
        iiFileProvider::FileDevice existing(input.settings);
        if (!current.isFile() || current.size() <= 0 || current.size() > 65536 || !existing.open(QIODevice::ReadOnly))
            return fail("container_settings_invalid");
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(existing.readAll(), &error);
        const auto record = document.object();
        const auto previousId = record.value("containerId").toString();
        const auto previousPath = record.value("path").toString();
        if (error.error != QJsonParseError::NoError || !document.isObject() || record.value("schemaVersion") != 1
            || previousId.isEmpty() || previousPath.isEmpty() || record.contains("imagePath"))
            return fail("container_settings_invalid");
        if (!input.userSelected) {
            const auto selected = iiSocietyContainer::SharedStorage::inspect(previousPath, nullptr);
            if (selected && selected->drive().isReady() && selected->drive().identifier() == previousId)
                return {true, QStringLiteral("container_connected")};
            if (previousId != id) return fail("container_selection_changed");
        }
    }
    if (!permitted()) return fail("container_recovery_cancelled");
    const auto rechecked=iiSocietyContainer::SharedStorage::inspect(package.canonicalFilePath(),nullptr);
    if (!rechecked || !rechecked->drive().isReady() || rechecked->drive().identifier()!=id)
        return fail("container_unavailable");
    const auto bytes = QJsonDocument(QJsonObject{{"schemaVersion", 1}, {"containerId", id},
                                                {"path", rechecked->drive().rootPath()}}).toJson();
    iiFileProvider::SaveFile output(input.settings);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !permitted() || !output.commit())
        return fail("container_settings_unavailable");
    return {true, QStringLiteral("container_connected")};
}
}
