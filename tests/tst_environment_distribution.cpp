#include "Society/Environment/EnvironmentAppsModel.h"
#include "CTestSupport.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

// The Apps catalogue must expose the exact published macOS packages while
// preserving launch actions for applications already present on the device.
class EnvironmentDistributionTests final {
    using Platform = EnvironmentAppsModel::DistributionPlatform;

    static QVariantMap entry(const EnvironmentAppsModel &model, const QString &id)
    {
        for (const auto &value : model.apps()) {
            const auto app = value.toMap();
            if (app.value("id").toString() == id) return app;
        }
        return {};
    }

    static QByteArray packagedCatalog()
    {
        QFile file(":/iisacc/distribution/macos-arm64.json");
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    }

    // Preserve coverage of the distinct package-only channel after the
    // production catalogue gains direct-install images.
    static QByteArray packageOnlyCatalog()
    {
        auto root = QJsonDocument::fromJson(packagedCatalog()).object();
        auto products = root.value("products").toArray();
        for (qsizetype i = 0; i < products.size(); ++i) {
            auto product = products.at(i).toObject();
            product.remove("applicationImage");
            products.replace(i, product);
        }
        root.insert("products", products);
        return QJsonDocument(root).toJson();
    }

public:
    void uninstalledProductsOpenTheirPublishedDownloads()
    {
        QList<QUrl> opened;
        EnvironmentAppsModel model({}, packageOnlyCatalog(), Platform::MacOSArm64,
            [&opened](const QUrl &url) { opened.append(url); return true; },
            [](const QString &) { return QString{}; });
        for (const auto &id : {QStringLiteral("congregation")}) {
            const auto app = entry(model, id);
            CTEST_CHECK(!app.value("installed").toBool());
            CTEST_CHECK(app.value("actionEnabled").toBool());
            CTEST_COMPARE(app.value("action").toString(), QString("Download"));
            CTEST_COMPARE(app.value("license").toString(), QString("License not verified"));
            CTEST_CHECK(model.open(id));
        }
        CTEST_CHECK(!model.open(QStringLiteral("dreamscapes")));
        CTEST_CHECK(!entry(model, "dreamscapes").value("actionEnabled").toBool());
        CTEST_COMPARE(opened, (QList<QUrl>{
            QUrl("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/Congregation.pkg")}));
    }

    void installedProductsRetainOpenAndOfferSeparateDownloads()
    {
        QList<QUrl> opened;
        EnvironmentAppsModel model({}, packagedCatalog(), Platform::MacOSArm64,
            [&opened](const QUrl &url) { opened.append(url); return true; },
            [](const QString &name) { return QStringLiteral("/Applications/") + name + QStringLiteral(".app"); });
        for (const auto &id : {QStringLiteral("congregation"), QStringLiteral("dreamscapes")}) {
            CTEST_CHECK(entry(model, id).value("installed").toBool());
            CTEST_COMPARE(entry(model, id).value("action").toString(), QString("Open"));
            const auto installer = entry(model, id + QStringLiteral(".installer"));
            if (id == QStringLiteral("dreamscapes")) CTEST_CHECK(installer.isEmpty());
            else {
                CTEST_CHECK(!installer.isEmpty());
                CTEST_CHECK(!installer.value("installed").toBool());
                CTEST_CHECK(installer.value("actionEnabled").toBool());
                CTEST_COMPARE(installer.value("action").toString(), QString("Download"));
            }
            const auto version = id == QStringLiteral("congregation") ? QStringLiteral("0.2.0") : QStringLiteral("0.2.1");
            CTEST_COMPARE(entry(model, id).value("publishedVersion").toString(), version);
            CTEST_CHECK(!entry(model, id).value("minimumSystemVersion").toString().isEmpty());
            if (!installer.isEmpty()) CTEST_CHECK(installer.value("status").toString().contains(version));
            CTEST_CHECK(model.open(id)); // The injected opener records the path; no app is launched.
            CTEST_CHECK(model.open(id + QStringLiteral(".installer")) == (id != QStringLiteral("dreamscapes")));
        }
        CTEST_COMPARE(opened.size(), 3);
        CTEST_COMPARE(opened[0], QUrl::fromLocalFile("/Applications/Congregation.app"));
        CTEST_CHECK(opened[1].toString().contains(QStringLiteral("/congregation/")));
        CTEST_COMPARE(opened[2], QUrl::fromLocalFile("/Applications/Dreamscapes.app"));
    }

    void refreshTracksRemovalAtTheUserApplicationPath()
    {
        QString path = QStringLiteral("/Users/me/Applications/iisacc/iisacc Dreamscapes.app");
        EnvironmentAppsModel model({}, packagedCatalog(), Platform::MacOSArm64,
            [](const QUrl &) { return true; }, [&path](const QString &name) {
                return name == QStringLiteral("Dreamscapes") ? path : QString{};
            });
        CTEST_CHECK(entry(model, "dreamscapes").value("installed").toBool());
        CTEST_COMPARE(entry(model, "dreamscapes").value("path").toString(), path);
        path.clear(); // Simulates a successfully removed bundle; no user file is touched.
        model.refresh();
        CTEST_CHECK(!entry(model, "dreamscapes").value("installed").toBool());
        CTEST_CHECK(entry(model, "dreamscapes").value("path").toString().isEmpty());
    }

    void rejectsUnpublishedInvalidAndCrossPlatformPackages()
    {
        const auto valid = QJsonDocument::fromJson(packageOnlyCatalog()).object();
        CTEST_CHECK(!valid.isEmpty());
        const auto original = valid.value("products").toArray().at(0).toObject();
        QList<QJsonObject> invalid;
        for (const QString &url : {
                 QStringLiteral("http://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/a.pkg"),
                 QStringLiteral("https://example.com/archive/congregation/macos-arm64/0.2.0/a.pkg"),
                 QStringLiteral("https://user@downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/a.pkg"),
                 QStringLiteral("https://downloads.iisacc.com:443/archive/congregation/macos-arm64/0.2.0/a.pkg"),
                 QStringLiteral("https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.2.0/a.pkg"),
                 QStringLiteral("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.1.2/a.pkg"),
                 QStringLiteral("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/a.pkg?redirect=elsewhere"),
                 QStringLiteral("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/a.pkg#fragment"),
                 QStringLiteral("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0%2Fa.pkg"),
                 QStringLiteral("https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.0/a.zip")}) {
            auto item = original; item.insert("url", url); invalid.append(item);
        }
        auto unpublished = original; unpublished.insert("published", false); invalid.append(unpublished);
        auto badHash = original; badHash.insert("sha256", "bad"); invalid.append(badHash);
        auto badSize = original; badSize.insert("sizeBytes", 0); invalid.append(badSize);
        int calls = 0;
        for (const auto &item : invalid) {
            auto root = valid; root.insert("products", QJsonArray{item});
            EnvironmentAppsModel model({}, QJsonDocument(root).toJson(), Platform::MacOSArm64,
                [&calls](const QUrl &) { ++calls; return true; }, [](const QString &) { return QString{}; });
            CTEST_CHECK(!entry(model, "congregation").value("actionEnabled").toBool());
            CTEST_CHECK(!model.open("congregation"));
        }
        EnvironmentAppsModel unsupported({}, packagedCatalog(), Platform::Other,
            [&calls](const QUrl &) { ++calls; return true; }, [](const QString &) { return QString{}; });
        CTEST_CHECK(!unsupported.open("congregation"));
        EnvironmentAppsModel windows({}, packagedCatalog(), Platform::WindowsStore,
            [&calls](const QUrl &) { ++calls; return true; }, [](const QString &) { return QString{}; });
        CTEST_CHECK(!windows.open("congregation"));
        CTEST_COMPARE(calls, 0);
    }

    void packagedMetadataMatchesVerifiedReleases()
    {
        const auto root = QJsonDocument::fromJson(packagedCatalog()).object();
        QHash<QString, QJsonObject> products;
        for (const auto &value : root.value("products").toArray()) {
            const auto product = value.toObject();
            products.insert(product.value("id").toString(), product);
        }
        CTEST_COMPARE(products.size(), 2);
        CTEST_COMPARE(products.value("congregation").value("sizeBytes").toInteger(), qint64(141459694));
        CTEST_COMPARE(products.value("congregation").value("sha256").toString(), QString("cc6eae963d6c6e7c21100a8553cf0aa77e758dab3666b5e1ab7a950da16f5415"));
        CTEST_COMPARE(products.value("dreamscapes").value("sizeBytes").toInteger(), qint64(64786186));
        CTEST_COMPARE(products.value("dreamscapes").value("sha256").toString(), QString("ad45258f0e20edaf6e5caa02a017d31581fcbcc818d501426bdd8d43e3923edd"));
        const auto congregationImage = products.value("congregation").value("applicationImage").toObject();
        const auto dreamscapesImage = products.value("dreamscapes").value("applicationImage").toObject();
        CTEST_COMPARE(congregationImage.value("sha256").toString(), QString("e2fb034bcaa225bad8dbdeaa3becd354d93231f05d0cf65451dbda94a1b157a7"));
        CTEST_COMPARE(congregationImage.value("sizeBytes").toInteger(), qint64(325212864));
        CTEST_COMPARE(dreamscapesImage.value("sha256").toString(), QString("bf786608f102a7b2f159a15b94361a2d42f3e193e71e98fe7098427787f1d2c5"));
        CTEST_COMPARE(dreamscapesImage.value("sizeBytes").toInteger(), qint64(228046200));
    }

    void nativeModelIncludesDownloadRegardlessOfInstallation()
    {
#if defined(Q_OS_MACOS) && defined(Q_PROCESSOR_ARM_64)
        EnvironmentAppsModel model;
        for (const auto &id : {QStringLiteral("congregation"), QStringLiteral("dreamscapes")}) {
            const auto app = entry(model, id);
            if (app.value("installed").toBool()) {
                const auto download = entry(model, id + QStringLiteral(".installer"));
                if (id == QStringLiteral("dreamscapes")) CTEST_CHECK(download.isEmpty());
                else {
                    CTEST_COMPARE(download.value("action").toString(), QString("Download"));
                    CTEST_CHECK(download.value("actionEnabled").toBool());
                }
            } else {
                CTEST_COMPARE(app.value("action").toString(), QString("Install"));
                CTEST_CHECK(app.value("managedInstallAvailable").toBool());
                CTEST_CHECK(!model.installRelease(id).isEmpty());
            }
        }
#endif
    }

    void reportsBrowserOpenFailure()
    {
        EnvironmentAppsModel model({}, packageOnlyCatalog(), Platform::MacOSArm64,
            [](const QUrl &) { return false; }, [](const QString &) { return QString{}; });
        CTEST_CHECK(!model.open("congregation"));
    }

    void replacesOnlyCompleteTrustedRemoteCatalogues()
    {
        const auto baseline = packageOnlyCatalog();
        auto root = QJsonDocument::fromJson(baseline).object();
        auto products = root.value("products").toArray();
        for (qsizetype i = 0; i < products.size(); ++i) {
            auto item = products.at(i).toObject();
            const auto id = item.value("id").toString();
            const auto version = item.value("version").toString();
            item.insert("applicationImage", QJsonObject{
                {"format", "iiapp1"}, {"sizeBytes", 500},
                {"sha256", "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"},
                {"url", QString("https://downloads.iisacc.com/archive/%1/macos-arm64/%2/App.iiapp").arg(id, version)}});
            products.replace(i, item);
        }
        root.insert("products", products);
        EnvironmentAppsModel model({}, baseline, Platform::MacOSArm64, {}, [](const QString &) { return QString{}; });
        CTEST_CHECK(model.replaceMacOSDistribution(QJsonDocument(root).toJson()));
        const auto accepted = model.installRelease("congregation");
        CTEST_COMPARE(accepted.value("format").toString(), QString("iiapp1"));
        CTEST_COMPARE(model.installRelease("dreamscapes").value("sizeBytes").toLongLong(), qint64(500));

        QList<QByteArray> invalid{QByteArray("{"), QByteArray(256 * 1024 + 1, 'x')};
        auto wrongTeam = root; wrongTeam.insert("developerTeam", "AAAAAAAAAA");
        invalid.append(QJsonDocument(wrongTeam).toJson());
        auto unknown = root; auto unknownProducts = products; auto extra = products.at(0).toObject();
        extra.insert("id", "unknown"); unknownProducts.append(extra); unknown.insert("products", unknownProducts);
        invalid.append(QJsonDocument(unknown).toJson());
        auto duplicate = root; auto duplicateProducts = products; duplicateProducts.append(products.at(0));
        duplicate.insert("products", duplicateProducts); invalid.append(QJsonDocument(duplicate).toJson());
        auto missing = root; auto missingProducts = products; missingProducts.removeAt(0);
        missing.insert("products", missingProducts); invalid.append(QJsonDocument(missing).toJson());
        for (const auto &key : {QStringLiteral("sha256"), QStringLiteral("url")}) {
            auto altered = root; auto alteredProducts = products; auto item = alteredProducts.at(0).toObject();
            auto image = item.value("applicationImage").toObject();
            image.insert(key, key == "sha256" ? QStringLiteral("invalid") : QStringLiteral("https://evil.example/App.iiapp"));
            item.insert("applicationImage", image); alteredProducts.replace(0, item); altered.insert("products", alteredProducts);
            invalid.append(QJsonDocument(altered).toJson());
        }
        auto changedBytes = root; auto changedProducts = products; auto changed = changedProducts.at(0).toObject();
        auto changedImage = changed.value("applicationImage").toObject();
        changedImage.insert("sha256", "1123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
        changed.insert("applicationImage", changedImage); changedProducts.replace(0, changed); changedBytes.insert("products", changedProducts);
        invalid.append(QJsonDocument(changedBytes).toJson());
        auto downgraded = root; auto downgradedProducts = products; auto old = downgradedProducts.at(0).toObject();
        old.insert("version", "0.1.0"); old.remove("url"); old.remove("sha256"); old.remove("sizeBytes");
        auto oldImage = old.value("applicationImage").toObject();
        oldImage.insert("url", "https://downloads.iisacc.com/archive/congregation/macos-arm64/0.1.0/App.iiapp");
        old.insert("applicationImage", oldImage); downgradedProducts.replace(0, old); downgraded.insert("products", downgradedProducts);
        invalid.append(QJsonDocument(downgraded).toJson());
        for (const auto &data : invalid) {
            CTEST_CHECK(!model.replaceMacOSDistribution(data));
            CTEST_COMPARE(model.installRelease("congregation"), accepted);
        }
        auto newer = root; auto newerProducts = products; auto next = newerProducts.at(0).toObject();
        next.insert("version", "0.2.1"); next.remove("url"); next.remove("sha256"); next.remove("sizeBytes");
        auto nextImage = next.value("applicationImage").toObject();
        nextImage.insert("url", "https://downloads.iisacc.com/archive/congregation/macos-arm64/0.2.1/App.iiapp");
        next.insert("applicationImage", nextImage); newerProducts.replace(0, next); newer.insert("products", newerProducts);
        CTEST_CHECK(model.replaceMacOSDistribution(QJsonDocument(newer).toJson()));
        CTEST_COMPARE(model.installRelease("congregation").value("version").toString(), QString("0.2.1"));
        CTEST_CHECK(!model.replaceMacOSDistribution(QJsonDocument(root).toJson()));
        CTEST_COMPARE(model.installRelease("congregation").value("version").toString(), QString("0.2.1"));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    EnvironmentDistributionTests tests;
    society_ctest::Runner runner;
    runner.run("uninstalledProductsOpenTheirPublishedDownloads", [&] { tests.uninstalledProductsOpenTheirPublishedDownloads(); });
    runner.run("installedProductsRetainOpenAndOfferSeparateDownloads", [&] { tests.installedProductsRetainOpenAndOfferSeparateDownloads(); });
    runner.run("refreshTracksRemovalAtTheUserApplicationPath", [&] { tests.refreshTracksRemovalAtTheUserApplicationPath(); });
    runner.run("rejectsUnpublishedInvalidAndCrossPlatformPackages", [&] { tests.rejectsUnpublishedInvalidAndCrossPlatformPackages(); });
    runner.run("packagedMetadataMatchesVerifiedReleases", [&] { tests.packagedMetadataMatchesVerifiedReleases(); });
    runner.run("nativeModelIncludesDownloadRegardlessOfInstallation", [&] { tests.nativeModelIncludesDownloadRegardlessOfInstallation(); });
    runner.run("reportsBrowserOpenFailure", [&] { tests.reportsBrowserOpenFailure(); });
    runner.run("replacesOnlyCompleteTrustedRemoteCatalogues", [&] { tests.replacesOnlyCompleteTrustedRemoteCatalogues(); });
    return runner.result();
}
