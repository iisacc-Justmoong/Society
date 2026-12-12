#include "Society/Updates/UserReleaseSource.h"
#include "CTestSupport.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <filesystem>
#include <fstream>

namespace {
void write(const QString &path, const QByteArray &data) {
    QFile file(path);
    CTEST_CHECK(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    CTEST_CHECK(file.write(data) == data.size());
}
}

int main(int argc, char **argv) {
    namespace fs = std::filesystem;
    using namespace iisacc::updates::native;
    CTEST_CHECK(argc == 2);
    QTemporaryDir temporary(QString::fromLocal8Bit(argv[1]) + "/user-release-test-XXXXXX");
    CTEST_CHECK(temporary.isValid());
    const auto root = fs::canonical(temporary.path().toStdString());
    const auto source = root / "source";
    const auto cache = root / "cache";
    const auto oldApp = root / "old.app";
    const auto newApp = root / "new.app";
    fs::create_directories(source / "Dreamscapes.release.bundle/Contents/Resources");
    fs::create_directories(cache);
    fs::create_directories(oldApp);
    fs::create_directories(newApp);
    std::ofstream(oldApp / "content") << "existing application content";
    std::ofstream(newApp / "content") << "updated application content";
    const auto imagePath = source / "Dreamscapes-0.3.3.iiapp";
    const auto patchPath = source / "Dreamscapes-0.3.2-to-0.3.3.iiapp";
    const auto delta = create_application_delta(oldApp, newApp, patchPath, root / "old-image", root / "new-image");
    CTEST_CHECK(delta.has_value());
    const auto image = snapshot_application(newApp, imagePath);
    CTEST_CHECK(image && image->size == delta->target.size && image->sha256 == delta->target.sha256);
    const auto artifact = [](QString name, const PackageIdentity &id) {
        return QJsonObject{{"file", name}, {"sizeBytes", static_cast<qint64>(id.size)}, {"sha256", QString::fromStdString(id.sha256)}};
    };
    auto patch = artifact("Dreamscapes-0.3.2-to-0.3.3.iiapp", delta->patch);
    patch.insert("baseVersion", "0.3.2");
    patch.insert("baseSizeBytes", static_cast<qint64>(delta->base.size));
    patch.insert("baseSha256", QString::fromStdString(delta->base.sha256));
    QJsonObject manifest{{"schema", 1}, {"product", "dreamscapes"}, {"platform", "macos-arm64"},
        {"version", "0.3.3"}, {"minimumSystemVersion", "12.0"},
        {"applicationImage", artifact("Dreamscapes-0.3.3.iiapp", *image)}, {"deltas", QJsonArray{patch}}};
    const auto manifestPath = QString::fromStdString((source / "Dreamscapes.release.bundle/Contents/Resources/release.json").string());
    const auto persist = [&] { write(manifestPath, QJsonDocument(manifest).toJson(QJsonDocument::Compact)); };
    persist();
    int checks = 0;
    const auto verify = [&](const fs::path &path, std::string_view id, std::string_view version, std::string_view team) {
        ++checks;
        CTEST_CHECK(path.parent_path() != source);
        return id == "com.iisacc.dreamscapes.release" && version == "0.3.3" && team == "5U49ST9XZH" &&
            fs::is_regular_file(path / "Contents/Resources/release.json");
    };
    const auto sourceName = QString::fromStdString(source.string()), cacheName = QString::fromStdString(cache.string());
    const auto release = readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify);
    CTEST_CHECK(release && checks == 1 && release->deltas.size() == 1 && release->version == "0.3.3");
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", [](const auto &, auto, auto, auto) {return false;}));
    const auto copiedPatch = QString::fromStdString((cache / "patch.iiapp").string());
    CTEST_CHECK(copyUserReleaseArtifact(sourceName, release->deltas.front().patch, copiedPatch));
    CTEST_CHECK(!copyUserReleaseArtifact(sourceName, release->deltas.front().patch, copiedPatch));
    const ApplicationDeltaIdentity authenticated{release->deltas.front().base, release->image.identity,
                                                  release->deltas.front().patch.identity, {}};
    CTEST_CHECK(prepare_application_delta(oldApp, fs::path(copiedPatch.toStdString()), cache / "prepared.app",
                                          cache / "base.iiapp", cache / "target.iiapp", authenticated));
    CTEST_CHECK(fs::is_regular_file(cache / "prepared.app/content"));
    std::ofstream(patchPath, std::ios::app) << "tampered";
    CTEST_CHECK(!copyUserReleaseArtifact(sourceName, release->deltas.front().patch,
                                         QString::fromStdString((cache / "tampered.iiapp").string())));
    CTEST_CHECK(!copyUserReleaseArtifact(sourceName, release->image,
        QString::fromStdString((cache / "cancelled.iiapp").string()), [] {return false;}));
    CTEST_CHECK(!fs::exists(cache / "cancelled.iiapp"));

    auto invalid = manifest;
    auto unsafe = manifest.value("applicationImage").toObject();
    unsafe.insert("file", "../escape.iiapp");
    manifest.insert("applicationImage", unsafe); persist();
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    manifest = invalid; manifest.insert("product", "congregation"); persist();
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    manifest = invalid; manifest.insert("deltas", QJsonArray{patch, patch}); persist();
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    manifest = invalid; patch.insert("baseVersion", "0.3.3"); manifest.insert("deltas", QJsonArray{patch}); persist();
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    manifest = invalid; persist();
    const auto link = source / "Dreamscapes.release.bundle/Contents/Resources/link";
    fs::create_symlink(root / "outside", link);
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    fs::remove(link);
    write(QString::fromStdString((source / "Dreamscapes.release.bundle/Contents/Resources/oversized").string()),
          QByteArray(1024 * 1024 + 1, 'x'));
    CTEST_CHECK(!readUserRelease(sourceName, cacheName, "5U49ST9XZH", verify));
    return 0;
}
