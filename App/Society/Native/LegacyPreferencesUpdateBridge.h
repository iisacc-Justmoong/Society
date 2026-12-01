#pragma once

#include <QObject>
#include <memory>

class QQuickWindow;
namespace iisacc::accounts { class AccountManager; }

/// Connects an LVUI update section to the existing desktop preferences host.
/// The root and account are borrowed; the bridge owns the model, feed and loop
/// and installs at most one surface for the lifetime of the preferences window.
class LegacyPreferencesUpdateBridge final : public QObject {
    Q_OBJECT
public:
    /// Attach once to the supplied root; both borrowed objects must remain valid.
    static LegacyPreferencesUpdateBridge *install(QQuickWindow *root, iisacc::accounts::AccountManager *account);
    /// Stop loop pumping and revoke feed callbacks before the host is destroyed.
    ~LegacyPreferencesUpdateBridge() override;
private slots:
    /// Attach after the lazy preferences component has finished construction.
    void attach();
private:
    LegacyPreferencesUpdateBridge(QQuickWindow *root, iisacc::accounts::AccountManager *account);
    struct Impl;
    std::unique_ptr<Impl> m;
};
