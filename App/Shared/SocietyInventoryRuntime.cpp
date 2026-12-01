#include "SocietyInventoryRuntime.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <utility>
#include <system_error>

namespace society::uninstall {
namespace {
namespace fs = std::filesystem;

QString qPath(const fs::path &path) {
#ifdef _WIN32
    return QString::fromStdWString(path.native());
#else
    return QFile::decodeName(path.native().c_str());
#endif
}
}

std::filesystem::path nativeInventoryPath(const QString &path) {
#ifdef _WIN32
    return fs::path(path.toStdWString());
#else
    const auto encoded = QFile::encodeName(path);
    return fs::path(encoded.constData());
#endif
}
namespace {
bool validPath(const fs::path &path) {
    return path.is_absolute() && path != path.root_path() && path.lexically_normal() == path &&
        path.native().find(typename fs::path::value_type{}) == fs::path::string_type::npos;
}
}

ProtectionResult readProtectedSocietyPaths(const RuntimeInventoryInputs &inputs, const fs::path &activeDrive) {
    ProtectionResult failure;
    if (!validPath(inputs.selectionFile)) {
        failure.error = "The shared storage selection path is invalid.";
        return failure;
    }
    std::vector<fs::path> protectedPaths;
    const auto protect = [&](const fs::path &path) {
        if (!validPath(path)) { failure.error = "A selected Society path is invalid."; return false; }
        protectedPaths.push_back(path);
        std::error_code error;
        const auto physical = fs::weakly_canonical(path, error);
        if (error || !validPath(physical)) {
            failure.error = "A selected Society path could not be resolved safely."; return false;
        }
        if (physical != path) protectedPaths.push_back(physical);
        return true;
    };
    if (!protect(inputs.selectionFile)) return failure;
    for (const auto &path : {inputs.environmentDrive, activeDrive}) {
        if (path.empty()) continue;
        if (!protect(path)) return failure;
    }
    for (const auto &path : inputs.additionalProtectedPaths) if (!protect(path)) return failure;
    const QFileInfo info(qPath(inputs.selectionFile));
    if (info.isSymLink() || info.isJunction()) { failure.error = "The shared storage selection is redirected."; return failure; }
    if (info.exists()) {
        QFile file(info.filePath());
        if (!info.isFile() || !file.open(QIODevice::ReadOnly) || file.size() < 0 || file.size() > 65536) {
            failure.error = "The shared storage selection cannot be read safely."; return failure;
        }
        const auto bytes = file.read(65537);
        if (bytes.size() > 65536 || file.error() != QFileDevice::NoError) {
            failure.error = "The shared storage selection could not be read completely."; return failure;
        }
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            failure.error = "The shared storage selection is malformed."; return failure;
        }
        const auto selection = document.object();
        bool hasDrive = false;
        for (const auto *key : {"path", "imagePath"}) {
            if (!selection.contains(QLatin1String(key))) continue;
            const auto value = selection.value(QLatin1String(key));
            const auto path = nativeInventoryPath(value.toString());
            if (!value.isString() || !protect(path)) {
                failure.error = "The shared storage selection contains an invalid path."; return failure;
            }
            hasDrive = true;
        }
        if (!hasDrive) { failure.error = "The shared storage selection has no drive path."; return failure; }
    }
    failure.ok = true;
    failure.paths = std::move(protectedPaths);
    return failure;
}

RecorderResult recordRuntimeSocietyInventory(const RuntimeInventoryInputs &inputs,
                                             const fs::path &activeDrive, std::mutex &processMutex) {
    auto protection = readProtectedSocietyPaths(inputs, activeDrive);
    if (!protection.ok) return {false, std::move(protection.error), {}, {}};
    return recordSocietyInventory({inputs.locations, std::move(protection.paths)}, processMutex);
}

} // namespace society::uninstall
