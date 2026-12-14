#pragma once
#include "WindowsStoreProvider.h"
#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <functional>

// A GUI adapter for the local application catalogue. No inferred license grants.
class EnvironmentAppsModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)
public:
    // A distribution channel applies only to its matching device platform.
    enum class DistributionPlatform { Other, WindowsStore, MacOSArm64 };

    // Construct the live catalogue using the packaged distribution settings
    // and the current operating system's URL opener.
    explicit EnvironmentAppsModel(QObject *parent = nullptr);
    // Construct a catalogue with an injected distribution and URL opener;
    // this allows callers to verify dispatch without opening an external app.
    EnvironmentAppsModel(const QByteArray &distribution, bool windows,
                         std::function<bool(const QUrl &)> openStore, QObject *parent = nullptr);
    // Inject the platform, URL opener and installed-bundle lookup independently
    // so release routing can be verified without launching applications.
    EnvironmentAppsModel(const QByteArray &windowsDistribution, const QByteArray &macosDistribution,
                         DistributionPlatform platform, std::function<bool(const QUrl &)> openUrl,
                         std::function<QString(const QString &)> installedAppPath, QObject *parent = nullptr);
    // The Store ports are injected for current-user package observations and
    // activation. Their results are snapshots, not install or update grants.
    EnvironmentAppsModel(const QByteArray &windowsDistribution, const QByteArray &macosDistribution,
                         DistributionPlatform platform, std::function<bool(const QUrl &)> openUrl,
                         std::function<QString(const QString &)> installedAppPath,
                         std::function<WindowsStorePackage(const QString &)> observeStore,
                         std::function<bool(const QString &)> activateStore, QObject *parent = nullptr);
    // Return the current device's observed catalogue snapshot.
    QVariantList apps() const { return m_apps; }
    // Refresh installation observations and available distribution actions.
    Q_INVOKABLE void refresh();
    // Open an installed app or its published distribution when available.
    Q_INVOKABLE bool open(const QString &id);
    // Return a validated macOS release only for a currently uninstalled product.
    // The returned values grant no authority to install or update the product.
    Q_INVOKABLE QVariantMap installRelease(const QString &id);
    // Accept a complete, trusted remote snapshot atomically; malformed or
    // older snapshots must leave the previously accepted catalogue untouched.
    [[nodiscard]] bool replaceMacOSDistribution(const QByteArray &distribution);
signals:
    void changed();
    void societyRequested();
private:
    // The optional external package and managed app image are independent
    // distribution channels, neither of which grants a product license.
    struct MacOSRelease {
        QUrl url;
        QString version;
        QString minimumSystemVersion;
        QByteArray sha256;
        qint64 sizeBytes = 0;
        // A separately published full application image is required for the
        // Society-managed first install. The package remains a download only.
        QUrl imageUrl;
        QByteArray imageSha256;
        qint64 imageSizeBytes = 0;
        QString developerTeam;
    };
    static QHash<QString, MacOSRelease> macosReleases(const QByteArray &distribution);

    QVariantList m_apps;
    QHash<QString, QUrl> m_storeLinks;
    QHash<QString, QString> m_storeFamilies;
    QSet<QString> m_storeInstallAccess;
    QHash<QString, MacOSRelease> m_macosReleases;
    QString m_trustedDeveloperTeam;
    DistributionPlatform m_platform = DistributionPlatform::Other;
    std::function<bool(const QUrl &)> m_openUrl;
    std::function<QString(const QString &)> m_installedAppPath;
    std::function<WindowsStorePackage(const QString &)> m_observeStore;
    std::function<bool(const QString &)> m_activateStore;
};
