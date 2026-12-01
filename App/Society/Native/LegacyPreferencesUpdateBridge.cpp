#include "LegacyPreferencesUpdateBridge.h"
#include "NativePreferencesUpdateSurface.h"
#include "Society/Updates/SocietyAccountUpdateFeed.h"
#include "Society/Updates/SocietyUpdateController.h"

#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>

struct LegacyPreferencesUpdateBridge::Impl final {
    QPointer<QQuickWindow> root;
    ii::runtime::EventLoop loop;
    SocietyAccountUpdateFeed feed;
    SocietyUpdateController controller;
    QTimer pump;
    Impl(QQuickWindow *window, iisacc::accounts::AccountManager *account)
        : root(window), feed(account), controller(loop, feed, nullptr, QStringLiteral(SOCIETY_APP_VERSION)) {}
};

LegacyPreferencesUpdateBridge *LegacyPreferencesUpdateBridge::install(QQuickWindow *root,
        iisacc::accounts::AccountManager *account) {
    if (!root || !account) return nullptr;
    if (auto *existing = root->findChild<LegacyPreferencesUpdateBridge *>()) return existing;
    return new LegacyPreferencesUpdateBridge(root, account);
}

LegacyPreferencesUpdateBridge::LegacyPreferencesUpdateBridge(QQuickWindow *root,
        iisacc::accounts::AccountManager *account)
    : QObject(root), m(std::make_unique<Impl>(root, account)) {
    connect(root, SIGNAL(preferencesWindowChanged()), this, SLOT(attach()));
    m->pump.setInterval(16);
    connect(&m->pump, &QTimer::timeout, this, [this] { (void)m->loop.poll(); });
    connect(&m->controller, &SocietyUpdateController::changed, this, [this] {
        if (m->controller.busy() && !m->pump.isActive()) m->pump.start();
        else if (!m->controller.busy()) m->pump.stop();
    });
    attach();
}
LegacyPreferencesUpdateBridge::~LegacyPreferencesUpdateBridge() = default;

void LegacyPreferencesUpdateBridge::attach() {
    if (!m->root) return;
    auto *window = m->root->findChild<QQuickWindow *>(QStringLiteral("preferencesWindow"));
    if (!window || window->findChild<NativePreferencesUpdateSurface *>()) return;
    auto *current = window->findChild<QQuickItem *>(QStringLiteral("preferencesCurrentDrive"));
    if (!current || !current->parentItem()) return;
    // The current drive label is a child of the existing scroll content. Add a
    // sibling LVUI section so the host's layout and scrolling own its geometry.
    auto *surface = new NativePreferencesUpdateSurface(current->parentItem());
    using Command = SocietyUpdateController::Command;
    connect(surface, &NativePreferencesUpdateSurface::checkRequested, this,
        [this] { (void)m->controller.execute(Command::Check); }, Qt::QueuedConnection);
    connect(surface, &NativePreferencesUpdateSurface::prepareRequested, this,
        [this] { (void)m->controller.execute(Command::Prepare); }, Qt::QueuedConnection);
    connect(surface, &NativePreferencesUpdateSurface::cancelRequested, this,
        [this] { (void)m->controller.execute(Command::Cancel); }, Qt::QueuedConnection);
    const auto publish = [this, surface] {
        surface->setPresentation({m->controller.statusText(), m->controller.busy(), m->controller.available(),
                                  m->controller.canPrepare(), m->controller.canCancel()});
    };
    connect(&m->controller, &SocietyUpdateController::changed, surface, publish);
    publish();
}
