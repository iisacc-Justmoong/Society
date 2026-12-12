#include "UserReleaseSource.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QVersionNumber>
#include <cmath>
#if defined(Q_OS_UNIX)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
constexpr qint64 maxDescriptorBytes = 1024 * 1024;
constexpr qint64 maxArtifactBytes = 1024ll * 1024 * 1024;
constexpr int maxDescriptorEntries = 64;
constexpr auto bundleName = "Dreamscapes.release.bundle";
constexpr auto bundleIdentifier = "com.iisacc.dreamscapes.release";

bool safeFilename(const QString &name) {
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,127}\\.iiapp$"));
    return pattern.match(name).hasMatch();
}

bool safeVersion(const QString &value) {
    static const QRegularExpression pattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    qsizetype end = 0;
    const auto parsed = QVersionNumber::fromString(value, &end);
    return pattern.match(value).hasMatch() && end == value.size() && parsed.segmentCount() == 3;
}

std::optional<iisacc::updates::native::PackageIdentity> identity(const QJsonValue &sizeValue,
                                                               const QJsonValue &hashValue) {
    static const QRegularExpression hash(QStringLiteral("^[a-f0-9]{64}$"));
    const auto size = sizeValue.toDouble();
    const auto text = hashValue.toString();
    if (!sizeValue.isDouble() || size <= 0 || size > maxArtifactBytes || std::floor(size) != size ||
        !hashValue.isString() || !hash.match(text).hasMatch()) return {};
    return iisacc::updates::native::PackageIdentity{static_cast<std::uint64_t>(size), text.toStdString()};
}

std::optional<UserReleaseArtifact> artifact(const QJsonObject &object) {
    const auto name = object.value("file").toString();
    const auto value = identity(object.value("sizeBytes"), object.value("sha256"));
    if (!safeFilename(name) || !value) return {};
    return UserReleaseArtifact{name, *value};
}

// Open only an ordinary file, rejecting a symlink or FIFO substituted after a
// directory listing. The returned QFile owns the descriptor until destruction.
bool openRegular(QFile &file, const QString &path) {
#if defined(Q_OS_UNIX)
    const auto encoded = QFile::encodeName(path);
    const int descriptor = ::open(encoded.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (descriptor < 0) return false;
    struct stat info{};
    if (::fstat(descriptor, &info) != 0 || !S_ISREG(info.st_mode) ||
        !file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(descriptor);
        return false;
    }
    return true;
#else
    const QFileInfo info(path);
    file.setFileName(path);
    return info.isFile() && !info.isSymLink() && file.open(QIODevice::ReadOnly);
#endif
}

// Copy only bounded ordinary files into a private parent. Verification runs on
// this snapshot, so changing an untrusted cloud-synchronised folder while it is
// being read cannot change metadata after the signature has been checked.
bool copyDescriptor(const QString &from, const QString &to) {
    const QFileInfo root(from);
    if (!root.isDir() || root.isSymLink() || !QDir().mkpath(to)) return false;
    QDirIterator iterator(from, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                          QDirIterator::Subdirectories);
    const QDir source(from);
    int count = 0;
    qint64 total = 0;
    while (iterator.hasNext()) {
        iterator.next();
        const auto info = iterator.fileInfo();
        if (++count > maxDescriptorEntries || info.isSymLink()) return false;
        const auto relative = source.relativeFilePath(info.filePath());
        if (relative.isEmpty() || relative.startsWith('/') || relative == ".." || relative.startsWith("../")) return false;
        const auto destination = QDir(to).filePath(relative);
        if (info.isDir()) {
            if (!QDir().mkpath(destination)) return false;
        } else {
            if (!info.isFile() || info.size() < 0 || info.size() > maxDescriptorBytes - total) return false;
            QFile input, output(destination);
            if (!QDir().mkpath(QFileInfo(destination).path()) || !openRegular(input, info.filePath()) ||
                !output.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
            while (!input.atEnd()) {
                const auto chunk = input.read(64 * 1024);
                if (chunk.isEmpty() || chunk.size() > maxDescriptorBytes - total || output.write(chunk) != chunk.size()) return false;
                total += chunk.size();
            }
            if (input.error() != QFileDevice::NoError || !output.flush()) return false;
        }
    }
    return true;
}
}

std::optional<UserRelease> readUserRelease(const QString &sourceDirectory, const QString &privateParent,
                                           const QString &trustedTeam, const UserReleaseVerifier &verify) {
    if (!verify || !QDir::isAbsolutePath(sourceDirectory) || !QDir::isAbsolutePath(privateParent) ||
        trustedTeam.size() != 10) return {};
    const QFileInfo source(sourceDirectory), parent(privateParent);
    if (!source.isDir() || source.isSymLink() || !parent.isDir() || parent.isSymLink()) return {};
    QTemporaryDir temporary(QDir(privateParent).filePath(QStringLiteral("society-release-XXXXXX")));
    if (!temporary.isValid() || !QFile::setPermissions(temporary.path(), QFileDevice::ReadOwner |
        QFileDevice::WriteOwner | QFileDevice::ExeOwner)) return {};
    const auto bundle = QDir(temporary.path()).filePath(QString::fromLatin1(bundleName));
    if (!copyDescriptor(QDir(sourceDirectory).filePath(QString::fromLatin1(bundleName)), bundle)) return {};
    QFile metadata(QDir(bundle).filePath(QStringLiteral("Contents/Resources/release.json")));
    if (!metadata.open(QIODevice::ReadOnly) || metadata.size() <= 0 || metadata.size() > 65536) return {};
    const auto bytes = metadata.readAll();
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return {};
    const auto object = document.object();
    const auto version = object.value("version").toString();
    if (!safeVersion(version) || !verify(std::filesystem::path(bundle.toUtf8().constData()), bundleIdentifier,
                                         version.toStdString(), trustedTeam.toStdString())) return {};
    const auto minimum = object.value("minimumSystemVersion").toString();
    qsizetype end = 0;
    const auto parsedMinimum = QVersionNumber::fromString(minimum, &end);
    const auto image = artifact(object.value("applicationImage").toObject());
    if (object.value("schema").toInt() != 1 || object.value("product").toString() != "dreamscapes" ||
        object.value("platform").toString() != "macos-arm64" || parsedMinimum.isNull() || end != minimum.size() ||
        parsedMinimum.segmentCount() < 2 || parsedMinimum.segmentCount() > 3 || !image ||
        !object.value("deltas").isArray() || object.value("deltas").toArray().size() > 128) return {};
    UserRelease result{version, minimum, *image, {}};
    QSet<QString> baseVersions, names{image->name};
    for (const auto &value : object.value("deltas").toArray()) {
        if (!value.isObject()) return {};
        const auto delta = value.toObject();
        const auto baseVersion = delta.value("baseVersion").toString();
        const auto base = identity(delta.value("baseSizeBytes"), delta.value("baseSha256"));
        const auto patch = artifact(delta);
        if (!safeVersion(baseVersion) || QVersionNumber::compare(QVersionNumber::fromString(baseVersion),
            QVersionNumber::fromString(version)) >= 0 || !base || !patch || baseVersions.contains(baseVersion) ||
            names.contains(patch->name)) return {};
        baseVersions.insert(baseVersion); names.insert(patch->name);
        result.deltas.push_back({baseVersion, *base, *patch});
    }
    return result;
}

bool copyUserReleaseArtifact(const QString &sourceDirectory, const UserReleaseArtifact &artifact,
                             const QString &destination, const std::function<bool()> &continueCopy) {
    if (!QDir::isAbsolutePath(sourceDirectory) || !QDir::isAbsolutePath(destination) ||
        !safeFilename(artifact.name) || artifact.identity.size == 0 || artifact.identity.size > maxArtifactBytes ||
        artifact.identity.sha256.size() != 64) return false;
    const auto inputPath = QDir(sourceDirectory).filePath(artifact.name);
    const QFileInfo source(inputPath), parent(QFileInfo(destination).path());
    if (!source.isFile() || source.isSymLink() || source.size() != static_cast<qint64>(artifact.identity.size) ||
        !parent.isDir() || parent.isSymLink()) return false;
    QFile input, output(destination);
    if (!openRegular(input, inputPath) || !output.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
        !output.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (!input.atEnd()) {
        if (continueCopy && !continueCopy()) {output.close(); output.remove(); return false;}
        const auto chunk = input.read(256 * 1024);
        if (chunk.isEmpty() || total > static_cast<qint64>(artifact.identity.size) - chunk.size() ||
            output.write(chunk) != chunk.size()) {output.close(); output.remove(); return false;}
        hash.addData(chunk); total += chunk.size();
    }
    const bool okay = input.error() == QFileDevice::NoError && output.flush() &&
        total == static_cast<qint64>(artifact.identity.size) && hash.result().toHex().toStdString() == artifact.identity.sha256;
    output.close();
    if (!okay) output.remove();
    return okay;
}
