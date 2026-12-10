#pragma once

#include <iiFileProvider>
#include <iiSocietyContainer>
#include <QFileInfo>
#include <QString>
#include <chrono>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

namespace society::test {
// Seed an explicitly historical record in a disposable test drive. Production
// intake does not capture new payloads; this fixture exists to verify that
// existing object histories and their classification remain readable.
inline void seedHistoricalResource(iiSocietyContainer::FileRepository &repository,
                                   const QString &root, const std::string &logical,
                                   const std::optional<iiFileProvider::FileMetadata> &metadata = {})
{
    const auto slash = logical.find('/');
    const auto section = logical.substr(0, slash);
    if (slash == std::string::npos || (section != "files" && section != "models") ||
        repository.lookup(logical))
        throw std::runtime_error("Invalid or duplicate historical fixture path");
    const auto relative = QString::fromUtf8(logical.data() + slash + 1, qsizetype(logical.size() - slash - 1));
    const auto nativeRoot = std::filesystem::path(root.toStdU16String());
    const auto folder = section == "files" ? QStringLiteral("Files/") : QStringLiteral("Models/");
    const auto nativeFile = std::filesystem::path((root + '/' + folder + relative).toStdU16String());
    iiFileProvider::FileCatalog catalog(nativeRoot / (section == "files" ? "Files" : "Models"),
        iiFileProvider::FileCatalog::Access::Create,
        iiSocietyContainer::FileRepository::classificationDirectory(nativeRoot, section));
    if (!catalog.registerFile(relative.toUtf8().toStdString(), metadata.value_or(iiFileProvider::FileMetadata{})).metadataWritten ||
        !iiFileProvider::native::Presentation::waitForIdle(std::chrono::seconds(30)))
        throw std::runtime_error("Could not classify the historical fixture");
    (void)repository.objects().importDocument(nativeFile, logical,
        {QFileInfo(relative).fileName().toUtf8().toStdString()}, repository.sessionKey());
    (void)repository.observe(logical, metadata);
}
}
