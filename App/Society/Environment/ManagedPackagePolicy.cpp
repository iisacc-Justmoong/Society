#include "ManagedPackagePolicy.h"

#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QXmlStreamReader>

namespace {
constexpr qint64 metadataLimit = 1024 * 1024;

QByteArray readMetadata(const QFileInfo &info) {
    if (!info.isFile() || info.isSymLink() || info.size() < 0 || info.size() > metadataLimit) return {};
    QFile file(info.filePath());
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto bytes = file.read(metadataLimit + 1);
    return bytes.size() <= metadataLimit ? bytes : QByteArray{};
}

bool distributionAllowsManagedInstall(const QByteArray &bytes) {
    if (bytes.isEmpty()) return false;
    QXmlStreamReader xml(bytes);
    int options = 0, domains = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        const auto name = xml.name();
        const auto attributes = xml.attributes();
        if (name.compare(QLatin1String("license"), Qt::CaseInsensitive) == 0 ||
            name.compare(QLatin1String("script"), Qt::CaseInsensitive) == 0 ||
            name == QLatin1String("installation-check") || name == QLatin1String("must-close")) return false;
        if (name == QLatin1String("volume-check") && attributes.hasAttribute(QLatin1String("script"))) return false;
        if (name == QLatin1String("options")) {
            ++options;
            if (attributes.value(QLatin1String("customize")) != QLatin1String("never") ||
                attributes.value(QLatin1String("require-scripts")) != QLatin1String("false")) return false;
        }
        if (name == QLatin1String("domains")) {
            ++domains;
            if (attributes.value(QLatin1String("enable_localSystem")) != QLatin1String("true") ||
                attributes.value(QLatin1String("enable_currentUserHome")) != QLatin1String("false") ||
                attributes.value(QLatin1String("enable_anywhere")) != QLatin1String("false")) return false;
        }
        if (name == QLatin1String("pkg-ref")) {
            const auto conclusion = attributes.value(QLatin1String("onConclusion"));
            if (!conclusion.isEmpty() && conclusion != QLatin1String("none")) return false;
        }
    }
    return !xml.hasError() && options == 1 && domains == 1;
}

bool componentAllowsManagedInstall(const QByteArray &bytes) {
    if (bytes.isEmpty()) return false;
    QXmlStreamReader xml(bytes);
    int packages = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        const auto name = xml.name();
        if (name.compare(QLatin1String("scripts"), Qt::CaseInsensitive) == 0) return false;
        if (name == QLatin1String("pkg-info")) {
            ++packages;
            const auto attributes = xml.attributes();
            if (attributes.value(QLatin1String("auth")) != QLatin1String("root") ||
                attributes.value(QLatin1String("install-location")) != QLatin1String("/Applications") ||
                attributes.value(QLatin1String("relocatable")) != QLatin1String("false") ||
                attributes.value(QLatin1String("postinstall-action")) != QLatin1String("none")) return false;
        }
    }
    return !xml.hasError() && packages == 1;
}
}

QString validateManagedPackageLayout(const QString &expandedRoot) {
    const QString error = QObject::tr("This release requires an interactive or unsupported installer.");
    const QFileInfo root(expandedRoot);
    if (!root.isAbsolute() || !root.isDir() || root.isSymLink()) return error;
    QDirIterator files(expandedRoot, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDirIterator::Subdirectories);
    int distributions = 0, components = 0;
    while (files.hasNext()) {
        files.next();
        const auto info = files.fileInfo();
        if (info.isSymLink()) return error;
        const auto name = info.fileName();
        if (name.compare(QLatin1String("Scripts"), Qt::CaseInsensitive) == 0 ||
            name.startsWith(QLatin1String("license"), Qt::CaseInsensitive) ||
            name.startsWith(QLatin1String("eula"), Qt::CaseInsensitive)) return error;
        if (!info.isFile()) continue;
        if (name == QLatin1String("Distribution")) {
            ++distributions;
            if (!distributionAllowsManagedInstall(readMetadata(info))) return error;
        } else if (name == QLatin1String("PackageInfo")) {
            ++components;
            if (!componentAllowsManagedInstall(readMetadata(info))) return error;
        }
    }
    return distributions == 1 && components == 1 ? QString{} : error;
}

bool validateManagedPayloadListing(const QByteArray &listing, const QString &productName) {
    if (listing.isEmpty() || listing.size() > 8 * 1024 * 1024 || listing.contains('\0') || productName.isEmpty() ||
        productName.size() > 128 || productName.contains(QLatin1Char('/')) || productName.contains(QLatin1Char('\0'))) return false;
    const auto text = QString::fromUtf8(listing);
    if (text.toUtf8() != listing) return false;
    const auto bundle = productName + QStringLiteral(".app");
    const auto metadata = QStringLiteral("._") + bundle;
    bool foundBundle = false;
    const auto lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.size() > 100000) return false;
    for (auto line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (line == QLatin1String(".") || line == QLatin1String("./")) continue;
        if (line.startsWith(QLatin1String("./"))) line.remove(0, 2);
        if (line.endsWith(QLatin1Char('/'))) line.chop(1);
        if (line.isEmpty() || line.startsWith(QLatin1Char('/')) || line.contains(QLatin1Char('\r'))) return false;
        const auto parts = line.split(QLatin1Char('/'), Qt::KeepEmptyParts);
        for (const auto &part : parts)
            if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..")) return false;
        if (parts.first() == bundle) foundBundle = true;
        else if (parts.first() != metadata || parts.size() != 1) return false;
    }
    return foundBundle;
}
