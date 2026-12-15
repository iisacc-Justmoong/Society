#include "EnvironmentAppsModel.h"
#include "Shared/InstalledProductName.h"
#include <QDesktopServices>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QVersionNumber>
#include <QDir>
#include <filesystem>
#include <array>
#include <cmath>
#include <utility>

namespace {
// Read the packaged, release-controlled distribution catalogue. Failure is
// closed: an absent or malformed catalogue grants no download action.
QByteArray packagedStoreDistribution()
{
    QFile file(QStringLiteral(":/iisacc/distribution/windows-store.json"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

// An unavailable or malformed packaged catalogue must not enable downloads.
QByteArray packagedMacOSDistribution()
{
    QFile file(QStringLiteral(":/iisacc/distribution/macos-arm64.json"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

// Accept only published product pages on Microsoft's Store domain. Arbitrary
// web URLs, redirects, credentials and unknown catalogue formats are refused.
QHash<QString, QUrl> storeLinks(const QByteArray &data)
{
    const auto root = QJsonDocument::fromJson(data).object();
    if (root.value(QStringLiteral("schema")).toInt() != 1 || !root.value(QStringLiteral("products")).isArray()) return {};
    // The release-controlled gate requires every named product to have one
    // explicitly published entry. A partial publication cannot enable either
    // Store route. Package observation remains independent of this gate.
    const auto required = root.value(QStringLiteral("requiredPublishedProducts"));
    if (!required.isArray() || required.toArray().isEmpty()) return {};
    QSet<QString> gate;
    for (const auto &entry : required.toArray()) {
        const auto id = entry.toString();
        if (id.isEmpty() || gate.contains(id)) return {};
        gate.insert(id);
        int matches = 0;
        for (const auto &value : root.value(QStringLiteral("products")).toArray()) {
            const auto item = value.toObject();
            if (item.value(QStringLiteral("id")).toString() != id) continue;
            ++matches;
            if (!item.value(QStringLiteral("published")).isBool() || !item.value(QStringLiteral("published")).toBool()) return {};
        }
        if (matches != 1) return {};
    }
    const QRegularExpression pathPattern(QStringLiteral("^/detail/[A-Z0-9]{12}$"));
    QHash<QString, QUrl> links;
    for (const auto &value : root.value(QStringLiteral("products")).toArray()) {
        const auto item = value.toObject();
        if (!item.value(QStringLiteral("published")).isBool() || !item.value(QStringLiteral("published")).toBool()) continue;
        const auto id = item.value(QStringLiteral("id")).toString();
        const QUrl url(item.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        if (id.isEmpty() || !url.isValid() || url.scheme() != QStringLiteral("https")
            || url.host() != QStringLiteral("apps.microsoft.com") || url.port() != -1
            || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()
            || !pathPattern.match(url.path()).hasMatch() || links.contains(id)) continue;
        // Launch the native Store product details page, using only the Store
        // ID extracted from the validated, release-controlled HTTPS address.
        links.insert(id, QUrl(QStringLiteral("ms-windows-store://pdp/?productid=") + url.path().section('/', -1)));
    }
    return links;
}

// Package identity is independent of publication: a test or earlier package
// can already be installed even when its Store listing is unavailable.
QHash<QString, QString> storeFamilies(const QByteArray &data)
{
    const auto root = QJsonDocument::fromJson(data).object();
    if (root.value(QStringLiteral("schema")).toInt() != 1 || !root.value(QStringLiteral("products")).isArray()) return {};
    const QRegularExpression idPattern(QStringLiteral("^[a-z][a-z0-9-]{0,63}$"));
    const QRegularExpression familyPattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9.-]{2,49}_[a-z0-9]{13}$"));
    QHash<QString, QString> families;
    QSet<QString> duplicates;
    for (const auto &value : root.value(QStringLiteral("products")).toArray()) {
        const auto item = value.toObject();
        const auto id = item.value(QStringLiteral("id")).toString();
        const auto family = item.value(QStringLiteral("packageFamilyName")).toString();
        if (!idPattern.match(id).hasMatch() || !familyPattern.match(family).hasMatch() || duplicates.contains(id)) continue;
        if (families.contains(id)) { families.remove(id); duplicates.insert(id); continue; }
        families.insert(id, family);
    }
    return families;
}

// Only explicit free or trial acquisition is supported before an
// account-authorized Store acquisition contract exists. Unknown products fail
// closed; a Store link is not evidence of a license or trial entitlement.
QSet<QString> storeInstallAccess(const QByteArray &data)
{
    const auto root = QJsonDocument::fromJson(data).object();
    if (root.value(QStringLiteral("schema")).toInt() != 1 || !root.value(QStringLiteral("products")).isArray()) return {};
    QSet<QString> result, seen, duplicates;
    for (const auto &value : root.value(QStringLiteral("products")).toArray()) {
        const auto item = value.toObject();
        const auto id = item.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || duplicates.contains(id)) continue;
        if (seen.contains(id)) { result.remove(id); duplicates.insert(id); continue; }
        seen.insert(id);
        const auto access = item.value(QStringLiteral("installationAccess")).toString();
        if (access == QLatin1String("free") || access == QLatin1String("trial")) result.insert(id);
    }
    return result;
}

// Detect only unambiguous, locally installed products. Generic product names
// cannot safely be matched to unrelated applications from other publishers.
QString installedAppPath(const QString &name)
{
#if defined(Q_OS_MACOS)
    for (const auto &base : {QStringLiteral("/Applications"), QDir::homePath() + "/Applications",
                             QDir::homePath() + "/Applications/iisacc"}) {
        for (const auto &bundle : society::products::bundleNames(name.toStdString())) {
            const auto candidate = base + '/' + QString::fromStdString(bundle);
            std::error_code ec;
            if (std::filesystem::is_regular_file((candidate + "/Contents/MacOS/" + name).toStdString(), ec))
                return candidate;
        }
    }
#else
    Q_UNUSED(name);
#endif
    return {};
}

// Only a native Apple Silicon build advertises the matching macOS packages.
EnvironmentAppsModel::DistributionPlatform nativePlatform()
{
#if defined(Q_OS_WIN)
    return EnvironmentAppsModel::DistributionPlatform::WindowsStore;
#elif defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
    return EnvironmentAppsModel::DistributionPlatform::MacOSArm64;
#else
    return EnvironmentAppsModel::DistributionPlatform::Other;
#endif
}
}

// Validate the shared release identity first, then accept its external package
// and managed application image independently. Each address is confined to the
// official host and the recorded product, platform and version directory.
QHash<QString, EnvironmentAppsModel::MacOSRelease> EnvironmentAppsModel::macosReleases(const QByteArray &data)
{
    const auto root = QJsonDocument::fromJson(data).object();
    if (root.value(QStringLiteral("schema")).toInt() != 1
        || root.value(QStringLiteral("platform")).toString() != QStringLiteral("macos-arm64")
        || !root.value(QStringLiteral("products")).isArray()) return {};

    const QRegularExpression idPattern(QStringLiteral("^[a-z][a-z0-9-]{0,63}$"));
    const QRegularExpression versionPattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    const QRegularExpression systemPattern(QStringLiteral("^[0-9]+\\.[0-9]+(\\.[0-9]+)?$"));
    const QRegularExpression hashPattern(QStringLiteral("^[a-f0-9]{64}$"));
    const QRegularExpression teamPattern(QStringLiteral("^[A-Z0-9]{10}$"));
    const auto developerTeam = root.value(QStringLiteral("developerTeam")).toString();
    QHash<QString, MacOSRelease> releases;
    for (const auto &value : root.value(QStringLiteral("products")).toArray()) {
        const auto item = value.toObject();
        if (!item.value(QStringLiteral("published")).isBool() || !item.value(QStringLiteral("published")).toBool()) continue;
        const auto id = item.value(QStringLiteral("id")).toString();
        const auto version = item.value(QStringLiteral("version")).toString();
        const auto minimum = item.value(QStringLiteral("minimumSystemVersion")).toString();
        const auto hash = item.value(QStringLiteral("sha256")).toString();
        const auto sizeValue = item.value(QStringLiteral("sizeBytes"));
        const auto size = sizeValue.toDouble();
        const QUrl url(item.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        if (!idPattern.match(id).hasMatch() || !versionPattern.match(version).hasMatch()
            || !systemPattern.match(minimum).hasMatch() || releases.contains(id)) continue;
        MacOSRelease release;
        release.version = version;
        release.minimumSystemVersion = minimum;
        const QRegularExpression pathPattern(QStringLiteral("^/archive/%1/macos-arm64/%2/[A-Za-z0-9][A-Za-z0-9._-]*\\.pkg$")
            .arg(QRegularExpression::escape(id), QRegularExpression::escape(version)));
        if (hashPattern.match(hash).hasMatch() && sizeValue.isDouble() && size > 0 &&
            size <= 9007199254740991.0 && std::floor(size) == size && url.isValid() &&
            url.scheme() == QStringLiteral("https") && url.host() == QStringLiteral("downloads.iisacc.com") &&
            url.port() == -1 && url.userInfo().isEmpty() && !url.hasQuery() && !url.hasFragment() &&
            pathPattern.match(url.path(QUrl::FullyEncoded)).hasMatch()) {
            release.url = url;
            release.sha256 = hash.toLatin1();
            release.sizeBytes = static_cast<qint64>(size);
        }
        const auto image = item.value(QStringLiteral("applicationImage")).toObject();
        const auto imageHash = image.value(QStringLiteral("sha256")).toString();
        const auto imageSizeValue = image.value(QStringLiteral("sizeBytes"));
        const auto imageSize = imageSizeValue.toDouble();
        const QUrl imageUrl(image.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        const QRegularExpression imagePath(QStringLiteral("^/archive/%1/macos-arm64/%2/[A-Za-z0-9][A-Za-z0-9._-]*\\.iiapp$")
            .arg(QRegularExpression::escape(id), QRegularExpression::escape(version)));
        if (image.value(QStringLiteral("format")).toString() == QStringLiteral("iiapp1") &&
            teamPattern.match(developerTeam).hasMatch() && hashPattern.match(imageHash).hasMatch() &&
            imageSizeValue.isDouble() && imageSize > 0 && imageSize <= 1024.0 * 1024 * 1024 &&
            std::floor(imageSize) == imageSize && imageUrl.isValid() && imageUrl.scheme() == QStringLiteral("https") &&
            imageUrl.host() == QStringLiteral("downloads.iisacc.com") && imageUrl.port() == -1 &&
            imageUrl.userInfo().isEmpty() && !imageUrl.hasQuery() && !imageUrl.hasFragment() &&
            imagePath.match(imageUrl.path(QUrl::FullyEncoded)).hasMatch()) {
            release.imageUrl = imageUrl;
            release.imageSha256 = imageHash.toLatin1();
            release.imageSizeBytes = static_cast<qint64>(imageSize);
            release.developerTeam = developerTeam;
        }
        if (!release.url.isEmpty() || !release.imageUrl.isEmpty()) releases.insert(id, std::move(release));
    }
    return releases;
}

EnvironmentAppsModel::EnvironmentAppsModel(QObject *parent)
    : EnvironmentAppsModel(packagedStoreDistribution(), packagedMacOSDistribution(), nativePlatform(),
                           [](const QUrl &url) { return QDesktopServices::openUrl(url); }, installedAppPath, parent) {}

EnvironmentAppsModel::EnvironmentAppsModel(const QByteArray &distribution, bool windows,
                                           std::function<bool(const QUrl &)> openStore, QObject *parent)
    : EnvironmentAppsModel(distribution, {}, windows ? DistributionPlatform::WindowsStore : DistributionPlatform::Other,
                           std::move(openStore), installedAppPath, parent) {}

EnvironmentAppsModel::EnvironmentAppsModel(const QByteArray &windowsDistribution, const QByteArray &macosDistribution,
                                           DistributionPlatform platform, std::function<bool(const QUrl &)> openUrl,
                                           std::function<QString(const QString &)> appPath, QObject *parent)
    : EnvironmentAppsModel(windowsDistribution, macosDistribution, platform, std::move(openUrl), std::move(appPath),
                           observeWindowsStorePackage, activateWindowsStorePackage, parent) {}

EnvironmentAppsModel::EnvironmentAppsModel(const QByteArray &windowsDistribution, const QByteArray &macosDistribution,
                                           DistributionPlatform platform, std::function<bool(const QUrl &)> openUrl,
                                           std::function<QString(const QString &)> appPath,
                                           std::function<WindowsStorePackage(const QString &)> observeStore,
                                           std::function<bool(const QString &)> activateStore, QObject *parent)
    : QObject(parent), m_storeLinks(storeLinks(windowsDistribution)), m_storeFamilies(storeFamilies(windowsDistribution)),
      m_storeInstallAccess(storeInstallAccess(windowsDistribution)),
      m_macosReleases(macosReleases(macosDistribution)),
      m_trustedDeveloperTeam(QJsonDocument::fromJson(macosDistribution).object().value(QStringLiteral("developerTeam")).toString()),
      m_platform(platform), m_openUrl(std::move(openUrl)), m_installedAppPath(std::move(appPath)),
      m_observeStore(std::move(observeStore)), m_activateStore(std::move(activateStore))
{
    refresh();
}

void EnvironmentAppsModel::refresh()
{
    struct App { const char *id, *name, *symbol, *description; };
    constexpr std::array catalogue {
        App{"society", "Society", "So", "Keep your files and devices together."},
        App{"dreamscapes", "Dreamscapes", "Dr", "Create images and explore visual ideas."},
        App{"congregation", "Congregation", "Co", "Paint and animate on your native canvas."},
        App{"canvas", "Canvas", "Ca", "Arrange layouts, boards and design assets."},
        App{"motion", "Motion", "Mo", "Edit short videos and motion studies."},
        App{"notes", "Notes", "No", "Capture notes and keep project references."},
        App{"studio", "Studio", "St", "A shared workspace for creative projects."},
        App{"render", "Render", "Re", "Prepare and process media on your devices."},
        App{"library", "Library", "Li", "Collect and organize reusable assets."}
    };
    QVariantList next;
    for (size_t i = 0; i < catalogue.size(); ++i) {
        const auto &app = catalogue[i];
        const auto id = QString::fromLatin1(app.id);
        const auto name = QString::fromLatin1(app.name);
        QString path;
        if (m_platform != DistributionPlatform::WindowsStore && m_installedAppPath
            && (id == QStringLiteral("dreamscapes") || id == QStringLiteral("congregation")))
            path = m_installedAppPath(name);
        const bool windows = m_platform == DistributionPlatform::WindowsStore;
        const auto family = windows ? m_storeFamilies.value(id) : QString{};
        const auto observation = !family.isEmpty() && m_observeStore ? m_observeStore(family) : WindowsStorePackage{};
        const bool storeInstalled = observation.state == WindowsStorePackage::State::installed;
        const bool installed = i == 0 || !path.isEmpty() || storeInstalled;
        const bool storeAvailable = windows && m_storeLinks.contains(id) && !family.isEmpty() &&
            m_storeInstallAccess.contains(id) && observation.state == WindowsStorePackage::State::absent;
        const bool storeLaunchable = storeInstalled && !observation.applicationId.isEmpty();
        const bool releaseAvailable = m_platform == DistributionPlatform::MacOSArm64 && m_macosReleases.contains(id);
        const auto release = m_macosReleases.value(id);
        const bool downloadAvailable = id != QStringLiteral("dreamscapes") && releaseAvailable && !release.url.isEmpty();
        const bool imageAvailable = releaseAvailable && !release.imageUrl.isEmpty();
        const auto status = storeInstalled && !storeLaunchable ? tr("Installed · Open unavailable") : installed ? tr("Installed · This device")
            : windows && !family.isEmpty() && observation.state == WindowsStorePackage::State::unavailable ? tr("Installation status unavailable") : releaseAvailable
            ? tr("Not installed · %1 · macOS %2+").arg(release.version, release.minimumSystemVersion) : tr("Not installed");
        next.append(QVariantMap{{"id", app.id}, {"name", app.name}, {"symbol", app.symbol},
            {"description", app.description}, {"publisher", "iisacc"}, {"palette", int(i % 6)},
            {"installed", installed}, {"path", path},
            // This validated public metadata is a display hint only. The
            // account service must still authorize the actual update.
            {"publishedVersion", releaseAvailable ? release.version : QString{}},
            {"minimumSystemVersion", releaseAvailable ? release.minimumSystemVersion : QString{}},
            {"status", status},
            {"license", i == 0 ? tr("Included with your account") : tr("License not verified")},
            {"action", installed ? tr("Open") : imageAvailable ? tr("Install") : downloadAvailable ? tr("Download") : tr("Install")},
            {"actionEnabled", (storeInstalled ? storeLaunchable : installed) || storeAvailable || imageAvailable || downloadAvailable},
            // An external installer/store listing is not a managed installation.
            {"managedInstallAvailable", (!storeInstalled && installed) || imageAvailable},
            {"storeInstalled", storeInstalled},
            {"storeInstallAvailable", storeAvailable}});
        // Keep the installed application's Open action, while exposing its
        // independently downloadable package as a clearly identified entry.
        if (installed && downloadAvailable) {
            next.append(QVariantMap{{"id", id + QStringLiteral(".installer")}, {"distributionId", id},
                {"name", tr("%1 installer").arg(name)}, {"symbol", app.symbol}, {"publisher", "iisacc"},
                {"description", tr("Download the %1 installer for Apple silicon.").arg(name)},
                {"palette", int(i % 6)}, {"installed", false}, {"path", QString{}},
                {"status", tr("%1 · macOS %2+ · Apple silicon").arg(release.version, release.minimumSystemVersion)},
                {"license", tr("License not verified")}, {"action", tr("Download")}, {"actionEnabled", true}});
        }
    }
    if (next != m_apps) { m_apps = next; emit changed(); }
}

bool EnvironmentAppsModel::open(const QString &id)
{
    refresh();
    for (const auto &value : m_apps) {
        const auto app = value.toMap();
        if (app.value("id").toString() != id) continue;
        if (app.value("installed").toBool()) {
            if (id == "society") { emit societyRequested(); return true; }
            if (app.value("storeInstalled").toBool()) {
                const auto family = m_storeFamilies.value(id);
                return app.value("actionEnabled").toBool() && !family.isEmpty() && m_activateStore && m_activateStore(family);
            }
            return m_openUrl && m_openUrl(QUrl::fromLocalFile(app.value("path").toString()));
        }
        const auto productId = app.value("distributionId", id).toString();
        // Dreamscapes is distributed through a user-selected release folder;
        // the old public package URL must not remain a hidden network fallback.
        if (productId == QStringLiteral("dreamscapes") && m_platform != DistributionPlatform::WindowsStore) return false;
        // An image-backed product is installed by Society's managed install
        // controller. Opening its optional package URL here would silently
        // turn the product's Install action into an external download.
        if (m_platform == DistributionPlatform::MacOSArm64 && !app.contains("distributionId") &&
            !m_macosReleases.value(productId).imageUrl.isEmpty()) return false;
        const auto link = m_platform == DistributionPlatform::WindowsStore ? m_storeLinks.value(productId)
            : m_platform == DistributionPlatform::MacOSArm64 ? m_macosReleases.value(productId).url : QUrl{};
        return app.value("actionEnabled").toBool() && !link.isEmpty() && m_openUrl && m_openUrl(link);
    }
    return false;
}

QVariantMap EnvironmentAppsModel::installRelease(const QString &id)
{
    if (m_platform != DistributionPlatform::MacOSArm64 || !m_macosReleases.contains(id) ||
        m_macosReleases.value(id).imageUrl.isEmpty()) return {};
    refresh();
    for (const auto &value : m_apps) {
        const auto app = value.toMap();
        if (app.value("id").toString() != id || app.value("installed").toBool()) continue;
        const auto release = m_macosReleases.value(id);
        return {{"id", id}, {"name", app.value("name")}, {"url", release.imageUrl}, {"version", release.version},
                {"format", QStringLiteral("iiapp1")}, {"developerTeam", release.developerTeam},
                {"minimumSystemVersion", release.minimumSystemVersion}, {"sha256", release.imageSha256},
                {"sizeBytes", release.imageSizeBytes}};
    }
    return {};
}

bool EnvironmentAppsModel::replaceMacOSDistribution(const QByteArray &distribution)
{
    // The network supplies only bytes. It cannot select the signing team,
    // introduce a product or roll a previously accepted release backwards.
    // Validate the complete snapshot before changing any visible state.
    constexpr qsizetype maximumBytes = 256 * 1024;
    if (m_platform != DistributionPlatform::MacOSArm64 || distribution.isEmpty() ||
        distribution.size() > maximumBytes || m_macosReleases.isEmpty()) return false;
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(distribution, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return false;
    const auto root = document.object();
    if (root.value(QStringLiteral("schema")).toInt() != 1 ||
        root.value(QStringLiteral("platform")).toString() != QStringLiteral("macos-arm64") ||
        root.value(QStringLiteral("developerTeam")).toString() != m_trustedDeveloperTeam ||
        !QRegularExpression(QStringLiteral("^[A-Z0-9]{10}$")).match(m_trustedDeveloperTeam).hasMatch() ||
        !root.value(QStringLiteral("products")).isArray()) return false;

    const auto values = root.value(QStringLiteral("products")).toArray();
    const auto candidate = macosReleases(distribution);
    if (values.size() != m_macosReleases.size() || candidate.size() != m_macosReleases.size()) return false;
    QSet<QString> seen;
    for (const auto &value : values) {
        if (!value.isObject()) return false;
        const auto item = value.toObject();
        const auto id = item.value(QStringLiteral("id")).toString();
        if (!item.value(QStringLiteral("published")).isBool() || !item.value(QStringLiteral("published")).toBool() ||
            seen.contains(id) || !m_macosReleases.contains(id) || !candidate.contains(id)) return false;
        seen.insert(id);
        const auto current = m_macosReleases.value(id);
        const auto next = candidate.value(id);
        if (next.imageUrl.isEmpty() || (item.contains(QStringLiteral("url")) && next.url.isEmpty())) return false;
        const auto currentVersion = QVersionNumber::fromString(current.version);
        const auto nextVersion = QVersionNumber::fromString(next.version);
        if (currentVersion.isNull() || nextVersion.isNull() || currentVersion.toString() != current.version ||
            nextVersion.toString() != next.version) return false;
        const auto order = QVersionNumber::compare(nextVersion, currentVersion);
        if (order < 0 || (order == 0 && !current.imageUrl.isEmpty() &&
            (next.imageUrl != current.imageUrl || next.imageSha256 != current.imageSha256 ||
             next.imageSizeBytes != current.imageSizeBytes))) return false;
    }
    m_macosReleases = candidate;
    refresh();
    return true;
}
