#include "Society/Environment/EnvironmentAppsModel.h"
#include "CTestSupport.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

// Contract: only published, configured Windows Store products can be opened;
// opening a Store page does not assert that the application is installed.
class EnvironmentStoreTests final {
private:
    using Platform = EnvironmentAppsModel::DistributionPlatform;
    static WindowsStorePackage absent(const QString &) { return {WindowsStorePackage::State::absent, {}}; }
    static QVariantMap entry(const EnvironmentAppsModel &model, const QString &id)
    {
        for (const auto &value : model.apps()) {
            const auto app = value.toMap();
            if (app.value("id").toString() == id) return app;
        }
        return {};
    }

public:
    void opensOnlyPublishedStoreLinks()
    {
        const QByteArray config = R"({"schema":1,"requiredPublishedProducts":["dreamscapes"],"products":[
            {"id":"dreamscapes","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5","packageFamilyName":"iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8","installationAccess":"trial","published":true},
            {"id":"congregation","url":"https://apps.microsoft.com/detail/9N5QVRW92QQT","packageFamilyName":"iisacc.com.Congregation_y6p2zgw9ndvp8","installationAccess":"free","published":false}
        ]})";
        QList<QUrl> opened;
        EnvironmentAppsModel model(config, {}, Platform::WindowsStore, [&opened](const QUrl &url) { opened.append(url); return true; },
                                   {}, absent, {});
        const auto dreamscapes = entry(model, "dreamscapes");
        CTEST_CHECK(!dreamscapes.value("installed").toBool());
        CTEST_CHECK(dreamscapes.value("actionEnabled").toBool());
        CTEST_COMPARE(dreamscapes.value("license").toString(), QString("License not verified"));
        CTEST_CHECK(model.open("dreamscapes"));
        CTEST_COMPARE(opened, QList<QUrl>{QUrl("ms-windows-store://pdp/?productid=9NXV9RQDVLQ5")});
        CTEST_CHECK(!entry(model, "congregation").value("actionEnabled").toBool());
        CTEST_CHECK(!model.open("congregation"));
        CTEST_CHECK(!model.open("unknown"));
        CTEST_COMPARE(opened.size(), 1);
    }

    void rejectsUntrustedOrUnavailableLinks()
    {
        const QByteArray config = R"({"schema":1,"requiredPublishedProducts":["canvas","motion","notes"],"products":[
            {"id":"canvas","url":"https://example.com/detail/9NXV9RQDVLQ5","packageFamilyName":"iisacc.com.Canvas_y6p2zgw9ndvp8","installationAccess":"free","published":true},
            {"id":"motion","url":"http://apps.microsoft.com/detail/9NXV9RQDVLQ5","packageFamilyName":"iisacc.com.Motion_y6p2zgw9ndvp8","installationAccess":"free","published":true},
            {"id":"notes","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5?redirect=other","packageFamilyName":"iisacc.com.Notes_y6p2zgw9ndvp8","installationAccess":"free","published":true}
        ]})";
        int opened = 0;
        EnvironmentAppsModel model(config, {}, Platform::WindowsStore, [&opened](const QUrl &) { ++opened; return true; }, {}, absent, {});
        for (const auto id : {"canvas", "motion", "notes"}) {
            CTEST_CHECK(!entry(model, id).value("actionEnabled").toBool());
            CTEST_CHECK(!model.open(id));
        }
        CTEST_COMPARE(opened, 0);
        const QByteArray valid = R"({"schema":1,"products":[
            {"id":"canvas","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5","published":true}
        ]})";
        EnvironmentAppsModel unsupported(valid, false, [&opened](const QUrl &) { ++opened; return true; });
        CTEST_CHECK(!unsupported.open("canvas"));
        const QByteArray unknownSchema = R"({"schema":2,"products":[
            {"id":"canvas","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5","published":true}
        ]})";
        EnvironmentAppsModel unknown(unknownSchema, true, [&opened](const QUrl &) { ++opened; return true; });
        CTEST_CHECK(!unknown.open("canvas"));
        CTEST_COMPARE(opened, 0);
    }

    void packagedLinksStayDisabledBeforePublication()
    {
        QFile file(":/iisacc/distribution/windows-store.json");
        CTEST_CHECK(file.open(QIODevice::ReadOnly));
        const auto config = file.readAll();
        const auto root = QJsonDocument::fromJson(config).object();
        CTEST_COMPARE(root.value("schema").toInt(), 1);
        CTEST_COMPARE(root.value("requiredPublishedProducts").toArray().size(), 2);
        CTEST_CHECK(root.value("requiredPublishedProducts").toArray().contains(QStringLiteral("dreamscapes")));
        CTEST_CHECK(root.value("requiredPublishedProducts").toArray().contains(QStringLiteral("congregation")));
        QHash<QString, QString> configured;
        for (const auto &value : root.value("products").toArray()) {
            const auto product = value.toObject();
            CTEST_CHECK(product.value("published").isBool());
            CTEST_CHECK(!product.value("published").toBool());
            configured.insert(product.value("id").toString(), product.value("url").toString());
        }
        CTEST_COMPARE(configured.size(), 2);
        CTEST_COMPARE(configured.value("dreamscapes"), QString("https://apps.microsoft.com/detail/9NXV9RQDVLQ5"));
        CTEST_COMPARE(configured.value("congregation"), QString("https://apps.microsoft.com/detail/9N5QVRW92QQT"));
        int opened = 0;
        EnvironmentAppsModel model(config, true, [&opened](const QUrl &) { ++opened; return true; });
        for (const auto id : {"dreamscapes", "congregation"}) {
            CTEST_CHECK(!entry(model, id).value("actionEnabled").toBool());
            CTEST_CHECK(!model.open(id));
        }
        CTEST_COMPARE(opened, 0);
    }

    void reportsFailureToOpenTheStore()
    {
        const QByteArray config = R"({"schema":1,"requiredPublishedProducts":["dreamscapes"],"products":[
            {"id":"dreamscapes","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5","packageFamilyName":"iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8","installationAccess":"trial","published":true}
        ]})";
        EnvironmentAppsModel model(config, {}, Platform::WindowsStore, [](const QUrl &) { return false; }, {}, absent, {});
        CTEST_CHECK(!model.open("dreamscapes"));
    }

    void observesAndActivatesOnlyTheExpectedPackage()
    {
        const QByteArray config = R"({"schema":1,"requiredPublishedProducts":["congregation"],"products":[
            {"id":"congregation","url":"https://apps.microsoft.com/detail/9N5QVRW92QQT","packageFamilyName":"iisacc.com.Congregation_y6p2zgw9ndvp8","installationAccess":"free","published":true}
        ]})";
        auto state = WindowsStorePackage::State::absent;
        bool launchable = true;
        int opened = 0, activated = 0;
        QString requestedFamily;
        EnvironmentAppsModel model(config, {}, Platform::WindowsStore,
            [&](const QUrl &) { ++opened; return true; }, {},
            [&](const QString &family) {
                requestedFamily = family;
                return WindowsStorePackage{state, state == WindowsStorePackage::State::installed && launchable
                    ? family + QStringLiteral("!Congregation") : QString{}};
            },
            [&](const QString &family) { ++activated; return family == requestedFamily; });
        CTEST_CHECK(entry(model, "congregation").value("storeInstallAvailable").toBool());
        CTEST_CHECK(model.open("congregation"));
        CTEST_CHECK(!entry(model, "congregation").value("installed").toBool());
        CTEST_COMPARE(opened, 1);
        state = WindowsStorePackage::State::installed;
        model.refresh();
        CTEST_CHECK(entry(model, "congregation").value("installed").toBool());
        CTEST_CHECK(entry(model, "congregation").value("storeInstalled").toBool());
        CTEST_CHECK(!entry(model, "congregation").value("managedInstallAvailable").toBool());
        CTEST_CHECK(model.open("congregation"));
        CTEST_COMPARE(requestedFamily, QString("iisacc.com.Congregation_y6p2zgw9ndvp8"));
        CTEST_COMPARE(activated, 1);
        CTEST_COMPARE(opened, 1);
        launchable = false;
        model.refresh();
        CTEST_CHECK(entry(model, "congregation").value("installed").toBool());
        CTEST_CHECK(!entry(model, "congregation").value("actionEnabled").toBool());
        CTEST_CHECK(!model.open("congregation"));
        state = WindowsStorePackage::State::unavailable;
        model.refresh();
        CTEST_CHECK(!entry(model, "congregation").value("installed").toBool());
        CTEST_CHECK(!entry(model, "congregation").value("actionEnabled").toBool());
        CTEST_CHECK(!model.open("congregation"));
        CTEST_COMPARE(opened, 1);
    }

    void unknownOrUnpublishedProductsCannotStartAcquisition()
    {
        const QByteArray config = R"({"schema":1,"requiredPublishedProducts":["dreamscapes","congregation"],"products":[
            {"id":"dreamscapes","url":"https://apps.microsoft.com/detail/9NXV9RQDVLQ5","packageFamilyName":"iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8","installationAccess":"account","published":true},
            {"id":"congregation","url":"https://apps.microsoft.com/detail/9N5QVRW92QQT","packageFamilyName":"iisacc.com.Congregation_y6p2zgw9ndvp8","installationAccess":"free","published":false}
        ]})";
        int opened = 0;
        auto state = WindowsStorePackage::State::absent;
        EnvironmentAppsModel model(config, {}, Platform::WindowsStore, [&](const QUrl &) { ++opened; return true; }, {},
            [&](const QString &family) { return WindowsStorePackage{state, state == WindowsStorePackage::State::installed ? family + "!App" : QString{}}; },
            [](const QString &) { return true; });
        CTEST_CHECK(!model.open("dreamscapes"));
        CTEST_CHECK(!model.open("congregation"));
        state = WindowsStorePackage::State::installed;
        model.refresh();
        CTEST_CHECK(entry(model, "congregation").value("installed").toBool());
        CTEST_CHECK(model.open("congregation"));
        CTEST_COMPARE(opened, 0);
    }

    void bothPublishedProductsAreRequiredBeforeStoreAcquisition()
    {
        QFile file(":/iisacc/distribution/windows-store.json");
        CTEST_CHECK(file.open(QIODevice::ReadOnly));
        auto root = QJsonDocument::fromJson(file.readAll()).object();
        auto products = root.value("products").toArray();
        auto first = products.at(0).toObject();
        first.insert("published", true);
        products.replace(0, first);
        root.insert("products", products);
        int opened = 0;
        auto bytes = QJsonDocument(root).toJson();
        EnvironmentAppsModel partial(bytes, {}, Platform::WindowsStore, [&](const QUrl &) { ++opened; return true; }, {}, absent, {});
        CTEST_CHECK(!partial.open("dreamscapes"));
        CTEST_CHECK(!partial.open("congregation"));
        auto second = products.at(1).toObject();
        second.insert("published", true);
        products.replace(1, second);
        root.insert("products", products);
        bytes = QJsonDocument(root).toJson();
        EnvironmentAppsModel complete(bytes, {}, Platform::WindowsStore, [&](const QUrl &) { ++opened; return true; }, {}, absent, {});
        CTEST_CHECK(complete.open("dreamscapes"));
        CTEST_CHECK(complete.open("congregation"));
        CTEST_COMPARE(opened, 2);
    }
};

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    EnvironmentStoreTests tests;
    society_ctest::Runner runner;
    runner.run("opensOnlyPublishedStoreLinks", [&] { tests.opensOnlyPublishedStoreLinks(); });
    runner.run("rejectsUntrustedOrUnavailableLinks", [&] { tests.rejectsUntrustedOrUnavailableLinks(); });
    runner.run("packagedLinksStayDisabledBeforePublication", [&] { tests.packagedLinksStayDisabledBeforePublication(); });
    runner.run("reportsFailureToOpenTheStore", [&] { tests.reportsFailureToOpenTheStore(); });
    runner.run("observesAndActivatesOnlyTheExpectedPackage", [&] { tests.observesAndActivatesOnlyTheExpectedPackage(); });
    runner.run("unknownOrUnpublishedProductsCannotStartAcquisition", [&] { tests.unknownOrUnpublishedProductsCannotStartAcquisition(); });
    runner.run("bothPublishedProductsAreRequiredBeforeStoreAcquisition", [&] { tests.bothPublishedProductsAreRequiredBeforeStoreAcquisition(); });
    return runner.result();
}
