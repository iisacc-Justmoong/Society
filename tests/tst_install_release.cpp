#include "Society/Environment/EnvironmentAppsModel.h"
#include "CTestSupport.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QFile file(":/iisacc/distribution/macos-arm64.json");
    CTEST_CHECK(file.open(QIODevice::ReadOnly));
    const auto catalog = file.readAll();
    using Platform = EnvironmentAppsModel::DistributionPlatform;
    auto root = QJsonDocument::fromJson(catalog).object();
    auto products = root.value("products").toArray();
    auto congregation = products.at(0).toObject();
    congregation.remove("applicationImage");
    products.replace(0, congregation); root.insert("products", products);
    EnvironmentAppsModel available({}, QJsonDocument(root).toJson(), Platform::MacOSArm64, {}, [](const QString &) { return QString{}; });
    // A published installer remains a separate download; it is not an app
    // image and must never be admitted to Society's managed install path.
    CTEST_CHECK(available.installRelease("congregation").isEmpty());
    const QJsonObject image{{"format", "iiapp1"}, {"sizeBytes", 500},
        {"sha256", "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"},
        {"url", "https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/Congregation.iiapp"}};
    congregation.insert("applicationImage", image);
    products.replace(0, congregation);
    root.insert("products", products);
    const auto imageCatalog = QJsonDocument(root).toJson();
    QList<QUrl> opened;
    EnvironmentAppsModel imageAvailable({}, imageCatalog, Platform::MacOSArm64,
        [&opened](const QUrl &url) { opened.append(url); return true; }, [](const QString &) { return QString{}; });
    const auto release = imageAvailable.installRelease("congregation");
    CTEST_COMPARE(release.value("format").toString(), QString("iiapp1"));
    CTEST_COMPARE(release.value("version").toString(), QString("0.2.0"));
    CTEST_COMPARE(release.value("sizeBytes").toLongLong(), qint64(500));
    CTEST_COMPARE(release.value("developerTeam").toString(), QString("5U49ST9XZH"));
    CTEST_CHECK(release.value("url").toUrl().path().endsWith(".iiapp"));
    // The managed image action must not accidentally open a package download
    // through the model's separate external-download entry point.
    CTEST_CHECK(!imageAvailable.open("congregation"));
    CTEST_CHECK(opened.isEmpty());
    for (const auto &value : imageAvailable.apps()) {
        const auto row = value.toMap();
        if (row.value("id").toString() != "congregation") continue;
        CTEST_CHECK(row.value("actionEnabled").toBool());
        CTEST_COMPARE(row.value("action").toString(), QStringLiteral("Install"));
    }
    // A managed image must stand on its own: an external installer download
    // is optional and cannot confer or withhold the in-app install capability.
    auto imageOnly = congregation;
    imageOnly.remove("url"); imageOnly.remove("sizeBytes"); imageOnly.remove("sha256");
    products.replace(0, imageOnly); root.insert("products", products);
    EnvironmentAppsModel directOnly({}, QJsonDocument(root).toJson(), Platform::MacOSArm64, {}, [](const QString &) { return QString{}; });
    CTEST_COMPARE(directOnly.installRelease("congregation").value("format").toString(), QString("iiapp1"));
    bool foundDirect = false;
    for (const auto &value : directOnly.apps()) {
        const auto row = value.toMap();
        if (row.value("id").toString() != "congregation") continue;
        foundDirect = true;
        CTEST_CHECK(row.value("managedInstallAvailable").toBool());
        CTEST_CHECK(row.value("actionEnabled").toBool());
        CTEST_COMPARE(row.value("action").toString(), QStringLiteral("Install"));
    }
    CTEST_CHECK(foundDirect);
    auto wrong = image;
    wrong.insert("url", "https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.2.0/Other.iiapp");
    congregation.insert("applicationImage", wrong);
    products.replace(0, congregation); root.insert("products", products);
    EnvironmentAppsModel wrongProduct({}, QJsonDocument(root).toJson(), Platform::MacOSArm64, {}, [](const QString &) { return QString{}; });
    CTEST_CHECK(wrongProduct.installRelease("congregation").isEmpty());
    CTEST_CHECK(available.installRelease("unknown").isEmpty());
    CTEST_CHECK(available.installRelease("congregation.installer").isEmpty());
    EnvironmentAppsModel installed({}, catalog, Platform::MacOSArm64, {}, [](const QString &) { return QStringLiteral("/Applications/Existing.app"); });
    CTEST_CHECK(installed.installRelease("congregation").isEmpty());
    EnvironmentAppsModel other({}, catalog, Platform::Other, {}, [](const QString &) { return QString{}; });
    CTEST_CHECK(other.installRelease("congregation").isEmpty());
    return 0;
}
