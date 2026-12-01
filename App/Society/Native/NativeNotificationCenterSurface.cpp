#include "NativeNotificationCenterSurface.h"
#include "NativeNotificationCenter.generated.h"
#include "QtPaintDevice.h"

#include <LVUI/Button.h>
#include <LVUI/Popover.h>
#include <iiGUI>
#include <QAbstractItemModel>
#include <QAccessible>
#include <QAccessibleObject>
#include <QCoreApplication>
#include <QFile>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QWheelEvent>
#include <algorithm>
#include <limits>
#include <mutex>

using NotificationView = lvui_generated::NativeNotificationCenter;
static void initializeNotificationIcons() { Q_INIT_RESOURCE(WorkspaceIcons); }

namespace {
/// Preserve the translation context of the former shell-facing component.
QString notificationText(const char *source) {
    return QCoreApplication::translate("NotificationPopover", source);
}

/// A short-lived accessibility identity; the surface owns its lifetime.
class NotificationNode final : public QObject {
public:
    NotificationNode(NativeNotificationCenterSurface *owner, int position)
        : QObject(owner), surface(owner), index(position) {}
    QPointer<NativeNotificationCenterSurface> surface;
    int index;
};

class NotificationSurfaceAccessible final : public QAccessibleObject {
public:
    explicit NotificationSurfaceAccessible(NativeNotificationCenterSurface *surface)
        : QAccessibleObject(surface), m_surface(surface) {}
    QAccessibleInterface *parent() const override {
        return m_surface && m_surface->parentItem() ? QAccessible::queryAccessibleInterface(m_surface->parentItem()) : nullptr;
    }
    QAccessibleInterface *child(int index) const override {
        auto *node = m_surface ? m_surface->accessibleItem(index) : nullptr;
        return node ? QAccessible::queryAccessibleInterface(node) : nullptr;
    }
    int childCount() const override { return m_surface ? m_surface->accessibleCount() : 0; }
    int indexOfChild(const QAccessibleInterface *item) const override {
        for (int i = 0; i < childCount(); ++i) if (child(i) == item) return i;
        return -1;
    }
    QAccessibleInterface *childAt(int x, int y) const override {
        for (int i = 0; i < childCount(); ++i) if (m_surface->accessibleRect(i).contains(x, y)) return child(i);
        return nullptr;
    }
    QString text(QAccessible::Text type) const override {
        if (type == QAccessible::Name) return notificationText("Notifications");
        if (type == QAccessible::Description && m_surface && m_surface->entryCount() == 0)
            return notificationText("No new notifications.");
        return {};
    }
    QRect rect() const override {
        if (!m_surface || !m_surface->window()) return {};
        const auto bounds = m_surface->controlBounds(QStringLiteral("notification-popover"));
        return {m_surface->window()->mapToGlobal(m_surface->mapToScene(bounds.topLeft()).toPoint()), bounds.size().toSize()};
    }
    QAccessible::Role role() const override { return QAccessible::Pane; }
    QAccessible::State state() const override {
        QAccessible::State state; state.invisible = !m_surface || !m_surface->isVisible(); return state;
    }
private:
    QPointer<NativeNotificationCenterSurface> m_surface;
};

class NotificationNodeAccessible final : public QAccessibleObject, public QAccessibleActionInterface {
public:
    explicit NotificationNodeAccessible(NotificationNode *node) : QAccessibleObject(node), m_node(node) {}
    QAccessibleInterface *parent() const override {
        return m_node && m_node->surface ? QAccessible::queryAccessibleInterface(m_node->surface) : nullptr;
    }
    QAccessibleInterface *child(int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text type) const override {
        return type == QAccessible::Name && m_node && m_node->surface
            ? m_node->surface->accessibleName(m_node->index) : QString();
    }
    QRect rect() const override {
        return m_node && m_node->surface ? m_node->surface->accessibleRect(m_node->index) : QRect();
    }
    QAccessible::Role role() const override { return QAccessible::Button; }
    QAccessible::State state() const override {
        QAccessible::State state;
        state.invisible = !m_node || !m_node->surface || !m_node->surface->isVisible();
        state.offscreen = !state.invisible && rect().isEmpty();
        return state;
    }
    void *interface_cast(QAccessible::InterfaceType type) override {
        return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface *>(this) : nullptr;
    }
    QStringList actionNames() const override { return {pressAction()}; }
    void doAction(const QString &name) override {
        if (name == pressAction() && m_node && m_node->surface) m_node->surface->activateAccessible(m_node->index);
    }
    QStringList keyBindingsForAction(const QString &) const override { return {}; }
private:
    QPointer<NotificationNode> m_node;
};

QAccessibleInterface *notificationFactory(const QString &, QObject *object) {
    if (auto *surface = qobject_cast<NativeNotificationCenterSurface *>(object)) return new NotificationSurfaceAccessible(surface);
    if (auto *node = dynamic_cast<NotificationNode *>(object)) return new NotificationNodeAccessible(node);
    return nullptr;
}

ii::gui::WidgetKey translateKey(int value) {
    using Key = ii::gui::WidgetKey;
    switch (value) {
    case Qt::Key_Tab: return Key::tab;
    case Qt::Key_Return: case Qt::Key_Enter: return Key::enter;
    case Qt::Key_Space: return Key::space;
    case Qt::Key_Up: return Key::up;
    case Qt::Key_Down: return Key::down;
    case Qt::Key_Home: return Key::home;
    case Qt::Key_End: return Key::end;
    case Qt::Key_PageUp: return Key::page_up;
    case Qt::Key_PageDown: return Key::page_down;
    default: return Key::none;
    }
}
}

struct NativeNotificationCenterSurface::Impl final {
    std::shared_ptr<QtPaintDevice> device = std::make_shared<QtPaintDevice>();
    std::shared_ptr<ii::gui::PaintView> view;
    std::shared_ptr<NotificationView::Scope> scope;
    QPointer<QAbstractItemModel> model;
    QPointer<QQuickItem> anchor;
    QPointer<QQuickWindow> window;
    std::vector<QMetaObject::Connection> modelConnections;
    std::vector<NotificationNode *> accessible;
    QHash<QString, QString> ids;
    quint64 nextId = 0;
    bool touch = false;
    bool rendering = false;
    QRectF placement;
    QString error;
    QImage image;
    std::mutex imageMutex;
};

NativeNotificationCenterSurface::NativeNotificationCenterSurface(QQuickItem *parent)
    : QQuickPaintedItem(parent), m(std::make_unique<Impl>()) {
    static std::once_flag factory;
    std::call_once(factory, [] { QAccessible::installFactory(notificationFactory); });
    setObjectName(QStringLiteral("notificationPopover"));
    setVisible(false); setClip(true); setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton); setFlag(ItemIsFocusScope, true); setActiveFocusOnTab(true);
    initializeNotificationIcons();
    QFile icon(QStringLiteral(":/society/workspace/generalclose.svg"));
    if (!icon.open(QIODevice::ReadOnly)) { m->error = tr("Could not load the notification close icon."); return; }
    auto icons = lvui::IconCatalog::create({{"generalclose", icon.readAll().toStdString()}});
    if (!icons) { m->error = QString::fromStdString(icons.error().message); return; }
    const QPointer<NativeNotificationCenterSurface> guard(this);
    auto result = ii::gui::PaintView::create(m->device, [&](ii::gui::WidgetBuilder &builder) {
        return NotificationView::build(builder, {}, [&](NotificationView::Scope &scope) {
            auto &vm = scope.backend_0;
            vm.iconSource = *icons;
            vm.title.set(notificationText("Notifications").toStdString());
            vm.clearLabel.set(notificationText("Clear all").toStdString());
            vm.emptyLabel.set(notificationText("No new notifications.").toStdString());
            vm.clear = [guard] { if (guard) guard->requestClear(); };
            vm.dismiss = [guard](const std::string &id) {
                return [guard, id] { if (guard) guard->requestDismiss(id); };
            };
        }, &m->scope);
    }, NotificationView::appearance());
    if (result) m->view = *result; else m->error = QString::fromStdString(result.error().message);
    connect(this, &QQuickItem::windowChanged, this, &NativeNotificationCenterSurface::bindWindow);
    bindWindow(window());
}

void NativeNotificationCenterSurface::bindWindow(QQuickWindow *window) {
    if (m->window == window) return;
    if (m->window) {
        m->window->removeEventFilter(this);
        if (auto *content = m->window->contentItem()) disconnect(content, nullptr, this, nullptr);
        disconnect(m->window, nullptr, this, nullptr);
    }
    m->window = window;
    if (window) {
        connect(window, &QWindow::widthChanged, this, [this] { if (isVisible()) refresh(); });
        connect(window, &QWindow::heightChanged, this, [this] { if (isVisible()) refresh(); });
        connect(window->contentItem(), &QQuickItem::widthChanged, this, [this] { if (isVisible()) refresh(); });
        connect(window->contentItem(), &QQuickItem::heightChanged, this, [this] { if (isVisible()) refresh(); });
        if (isVisible()) window->installEventFilter(this);
    }
}

NativeNotificationCenterSurface::~NativeNotificationCenterSurface() {
    if (m->window) {
        m->window->removeEventFilter(this);
        if (auto *content = m->window->contentItem()) disconnect(content, nullptr, this, nullptr);
        disconnect(m->window, nullptr, this, nullptr);
    }
    disconnect(this, nullptr, this, nullptr);
    for (const auto &connection : m->modelConnections) disconnect(connection);
    if (m->view) (void)m->view->close();
}

QObject *NativeNotificationCenterSurface::notifications() const { return m->model; }
void NativeNotificationCenterSurface::setNotifications(QObject *value) {
    auto *model = qobject_cast<QAbstractItemModel *>(value);
    if (m->model == model) return;
    for (const auto &connection : m->modelConnections) disconnect(connection);
    m->modelConnections.clear(); m->model = model; m->ids.clear();
    if (model) {
        const auto update = [this] { synchronize(); };
        m->modelConnections.push_back(connect(model, &QAbstractItemModel::modelReset, this, update));
        m->modelConnections.push_back(connect(model, &QAbstractItemModel::rowsInserted, this, update));
        m->modelConnections.push_back(connect(model, &QAbstractItemModel::rowsRemoved, this, update));
        m->modelConnections.push_back(connect(model, &QAbstractItemModel::dataChanged, this, update));
        m->modelConnections.push_back(connect(model, &QObject::destroyed, this, [this] {
            m->model = nullptr; m->ids.clear(); synchronize(); emit notificationsChanged();
        }));
    }
    synchronize(); emit notificationsChanged();
}
bool NativeNotificationCenterSurface::touchNavigation() const { return m->touch; }
void NativeNotificationCenterSurface::setTouchNavigation(bool enabled) {
    if (m->touch == enabled) return;
    m->touch = enabled;
    if (m->scope) m->scope->backend_0.dismissExtent.set(lvui::icon_button_configuration().height * (enabled ? 2.0 : 1.0));
    if (isVisible()) refresh();
    emit touchNavigationChanged();
}
bool NativeNotificationCenterSurface::ready() const { return m->view && m->scope && m->error.isEmpty(); }
QString NativeNotificationCenterSurface::errorString() const { return m->error; }
void NativeNotificationCenterSurface::refreshStrings() {
    if (!m->scope) return;
    auto &vm = m->scope->backend_0;
    vm.title.set(notificationText("Notifications").toStdString());
    vm.clearLabel.set(notificationText("Clear all").toStdString());
    vm.emptyLabel.set(notificationText("No new notifications.").toStdString());
}
int NativeNotificationCenterSurface::entryCount() const { return m->scope ? int(m->scope->backend_0.entries.get().size()) : 0; }
QString NativeNotificationCenterSurface::entryMessage(int index) const {
    if (!m->scope || index < 0 || index >= entryCount()) return {};
    return QString::fromStdString(m->scope->backend_0.entries.get()[std::size_t(index)].message);
}

void NativeNotificationCenterSurface::synchronize() {
    if (!m->scope) return;
    std::vector<NativeNotificationEntry> entries;
    QHash<QString, QString> ids;
    if (m->model) {
        int sourceRole = -1, messageRole = -1;
        const auto roles = m->model->roleNames();
        for (auto it = roles.cbegin(); it != roles.cend(); ++it) {
            if (it.value() == "source") sourceRole = it.key();
            if (it.value() == "message") messageRole = it.key();
        }
        if (messageRole >= 0) for (int row = 0; row < m->model->rowCount(); ++row) {
            const auto index = m->model->index(row, 0);
            const auto source = sourceRole < 0 ? QString() : m->model->data(index, sourceRole).toString();
            const auto message = m->model->data(index, messageRole).toString();
            const auto identity = QString::number(source.size()) + QLatin1Char(':') + source + message;
            auto id = m->ids.value(identity);
            if (id.isEmpty()) id = QString::number(++m->nextId);
            ids.insert(identity, id);
            entries.push_back({id.toStdString(), source.toStdString(), message.toStdString(),
                               notificationText("Dismiss notification: %1").arg(message).toStdString()});
        }
    }
    m->ids = std::move(ids);
    m->scope->backend_0.entries.set(std::move(entries));
    m->scope->backend_0.hasEntries.set(entryCount() != 0);
    qDeleteAll(m->accessible); m->accessible.clear();
    if (entryCount()) for (int i = 0; i <= entryCount(); ++i) m->accessible.push_back(new NotificationNode(this, i));
    if (isVisible()) refresh();
    if (QAccessible::isActive()) { QAccessibleEvent event(this, QAccessible::ObjectReorder); QAccessible::updateAccessibility(&event); }
}

void NativeNotificationCenterSurface::requestClear() {
    const QPointer<NativeNotificationCenterSurface> guard(this);
    const QPointer<QAbstractItemModel> model(m->model);
    QMetaObject::invokeMethod(this, [guard, model] {
        if (guard && model && guard->m->model == model) QMetaObject::invokeMethod(model, "clear");
    }, Qt::QueuedConnection);
}
void NativeNotificationCenterSurface::requestDismiss(const std::string &id) {
    const QPointer<NativeNotificationCenterSurface> guard(this);
    const QPointer<QAbstractItemModel> model(m->model);
    QMetaObject::invokeMethod(this, [guard, model, id] {
        if (!guard || !model || guard->m->model != model || !guard->m->scope) return;
        const auto &entries = guard->m->scope->backend_0.entries.get();
        const auto found = std::find_if(entries.begin(), entries.end(), [&](const auto &entry) { return entry.id == id; });
        if (found != entries.end()) QMetaObject::invokeMethod(model, "dismiss", Q_ARG(int, int(found - entries.begin())));
    }, Qt::QueuedConnection);
}

void NativeNotificationCenterSurface::openFor(const QVariant &value) {
    auto *anchor = value.value<QQuickItem *>();
    if (!anchor) anchor = qobject_cast<QQuickItem *>(value.value<QObject *>());
    if (!anchor || !anchor->window() || !ready()) return;
    refreshStrings();
    synchronize();
    m->anchor = anchor;
    auto *target = anchor->window();
    if (parentItem() != target->contentItem()) setParentItem(target->contentItem());
    bindWindow(target);
    setPosition({0, 0}); setZ((std::numeric_limits<qreal>::max)());
    setSize(target->contentItem()->size());
    setVisible(true); target->installEventFilter(this); forceActiveFocus(); refresh();
}
void NativeNotificationCenterSurface::close() {
    if (!isVisible()) return;
    if (m->view) if (auto popup = m->view->find("notification-popover")) (void)popup->close_popup();
    setVisible(false);
    if (m->window) m->window->removeEventFilter(this);
    if (m->anchor && m->anchor->isVisible()) m->anchor->forceActiveFocus();
}

void NativeNotificationCenterSurface::refresh() {
    if (!m->view || !m->scope || !m->anchor || !m->window || !isVisible() || m->rendering) return;
    QScopedValueRollback<bool> rendering(m->rendering, true);
    auto size = m->window->contentItem()->size();
    if (size.width() <= 0 || size.height() <= 0) size = m->window->size();
    if (size.width() <= 0 || size.height() <= 0) return;
    if (this->size() != size) setSize(size);
    const auto options = lvui::PopoverConfiguration{};
    // These are the existing Society popover dimensions, preserved in the Figma states.
    const auto popupWidth = std::max(1.0, std::min(420.0, size.width() - 2 * options.margins));
    const auto popupHeight = std::max(1.0, std::min(480.0, size.height() - 2 * options.margins));
    auto &vm = m->scope->backend_0;
    vm.popupWidth.set(popupWidth); vm.popupHeight.set(popupHeight);
    vm.contentWidth.set(std::max(0.0, popupWidth - 2 * options.padding));
    vm.contentHeight.set(std::max(0.0, popupHeight - 2 * options.padding));
    const auto point = m->anchor->mapToItem(m->window->contentItem(), {0, m->anchor->height()});
    const auto x = std::max(options.margins, std::min(size.width() - popupWidth - options.margins,
                                                      point.x() + m->anchor->width() - popupWidth));
    const auto y = std::max(options.margins, std::min(size.height() - popupHeight - options.margins,
                                                      point.y() + options.margins));
    const auto popup = m->view->find("notification-popover");
    if (!popup) return;
    const QRectF placement(x, y, popupWidth, popupHeight);
    const auto snapshot = popup->snapshot();
    // Reopening on every frame interrupts an in-progress pointer press.
    if (!snapshot || !snapshot->opened || placement != m->placement) {
        if (auto opened = popup->open_at(x, y); !opened) { m->error = QString::fromStdString(opened.error().message); return; }
        m->placement = placement;
    }
    const auto result = m->view->paint({size.width(), size.height()}, m->window->effectiveDevicePixelRatio());
    if (!result) { m->error = QString::fromStdString(result.error().message); return; }
    { std::lock_guard lock(m->imageMutex); m->image = m->device->image(); }
    m->error.clear(); update();
}

QRectF NativeNotificationCenterSurface::controlBounds(const QString &id) const {
    if (!m->view || !isVisible()) return {};
    const auto popup = m->view->find("notification-popover"); if (!popup) return {};
    const auto control = id == QLatin1String("notification-popover") ? popup
        : popup->popup_content(id == QLatin1String("notification-list") ? "notification-rows/viewport" : id.toStdString());
    if (!control) return {};
    const auto snapshot = control->snapshot(); if (!snapshot || !snapshot->visible) return {};
    const auto &b = snapshot->bounds; return {b.x, b.y, b.width, b.height};
}
QRectF NativeNotificationCenterSurface::entryBounds(int index, const QString &id) const {
    if (!m->view || !m->scope || index < 0 || index >= entryCount() || !isVisible()) return {};
    const auto popup = m->view->find("notification-popover"); if (!popup) return {};
    const auto rows = popup->popup_content("notification-rows"); if (!rows) return {};
    const auto control = rows->keyed_content_item(m->scope->backend_0.entries.get()[std::size_t(index)].id, id.toStdString());
    if (!control) return {};
    const auto snapshot = control->snapshot(); if (!snapshot || !snapshot->visible) return {};
    const auto &b = snapshot->bounds; return {b.x, b.y, b.width, b.height};
}
QPointF NativeNotificationCenterSurface::scrollPosition() const {
    if (!m->view || !isVisible()) return {};
    const auto popup = m->view->find("notification-popover"); if (!popup) return {};
    const auto list = popup->popup_content("notification-rows/viewport"); if (!list) return {};
    const auto snapshot = list->snapshot(); if (!snapshot) return {};
    return {snapshot->scroll_offset, std::max(0.0, snapshot->content_height - snapshot->bounds.height)};
}
bool NativeNotificationCenterSurface::setScrollOffset(double value) {
    if (!m->view || !isVisible()) return false;
    const auto popup = m->view->find("notification-popover"); if (!popup) return false;
    const auto list = popup->popup_content("notification-rows/viewport"); if (!list) return false;
    const bool result = bool(list->set_scroll_offset(value)); refresh(); return result;
}
bool NativeNotificationCenterSurface::activateControl(const QString &id) {
    if (!m->view || !isVisible()) return false;
    const auto popup = m->view->find("notification-popover"); if (!popup) return false;
    const auto control = popup->popup_content(id.toStdString());
    return control && bool(control->activate());
}
bool NativeNotificationCenterSurface::activateEntry(int index) {
    if (!m->view || !m->scope || index < 0 || index >= entryCount() || !isVisible()) return false;
    const auto popup = m->view->find("notification-popover"); if (!popup) return false;
    const auto rows = popup->popup_content("notification-rows"); if (!rows) return false;
    auto &vm = m->scope->backend_0;
    const auto id = vm.entries.get()[std::size_t(index)].id;
    auto button = rows->keyed_content_item(id, "notification-dismiss");
    const auto bounds = entryBounds(index, QStringLiteral("notification-dismiss"));
    if (!button || !controlBounds(QStringLiteral("notification-list")).intersects(bounds)) {
        vm.revealKey.set(id);
        const auto revision = vm.revealRevision.get();
        vm.revealRevision.set(revision == (std::numeric_limits<int>::max)() ? 0 : revision + 1);
        refresh();
        button = rows->keyed_content_item(id, "notification-dismiss");
    }
    return button && bool(button->activate());
}
int NativeNotificationCenterSurface::accessibleCount() const { return isVisible() ? int(m->accessible.size()) : 0; }
QObject *NativeNotificationCenterSurface::accessibleItem(int index) const {
    return index >= 0 && index < accessibleCount() ? m->accessible[std::size_t(index)] : nullptr;
}
QString NativeNotificationCenterSurface::accessibleName(int index) const {
    if (index == 0 && entryCount()) return notificationText("Clear all");
    return index > 0 && index <= entryCount()
        ? notificationText("Dismiss notification: %1").arg(entryMessage(index - 1)) : QString();
}
QRect NativeNotificationCenterSurface::accessibleRect(int index) const {
    if (!window()) return {};
    auto bounds = index == 0 ? controlBounds(QStringLiteral("notification-clear"))
                             : entryBounds(index - 1, QStringLiteral("notification-dismiss"));
    if (index > 0) bounds = bounds.intersected(controlBounds(QStringLiteral("notification-list")));
    if (bounds.isEmpty()) return {};
    return {window()->mapToGlobal(mapToScene(bounds.topLeft()).toPoint()), bounds.size().toSize()};
}
void NativeNotificationCenterSurface::activateAccessible(int index) {
    if (index == 0) (void)activateControl(QStringLiteral("notification-clear"));
    else (void)activateEntry(index - 1);
}
bool NativeNotificationCenterSurface::contains(const QPointF &point) const {
    return isVisible() && controlBounds(QStringLiteral("notification-popover")).contains(point);
}
void NativeNotificationCenterSurface::paint(QPainter *painter) {
    std::lock_guard lock(m->imageMutex); if (!m->image.isNull()) painter->drawImage(QPointF(), m->image);
}
bool NativeNotificationCenterSurface::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m->window && isVisible()) {
        if (event->type() == QEvent::LanguageChange) { refreshStrings(); synchronize(); }
        if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            close(); event->accept(); return true;
        }
        if (event->type() == QEvent::MouseButtonPress) {
            const auto point = static_cast<QMouseEvent *>(event)->position();
            const bool onAnchor = m->anchor && m->anchor->contains(m->anchor->mapFromScene(point));
            if (!onAnchor && !contains(point)) close();
        }
    }
    return QQuickPaintedItem::eventFilter(watched, event);
}
void NativeNotificationCenterSurface::geometryChange(const QRectF &next, const QRectF &previous) {
    QQuickPaintedItem::geometryChange(next, previous); if (next.size() != previous.size() && isVisible()) refresh();
}
void NativeNotificationCenterSurface::hoverMoveEvent(QHoverEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_move,.x=event->position().x(),.y=event->position().y()});
    refresh(); event->accept();
}
void NativeNotificationCenterSurface::hoverLeaveEvent(QHoverEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_leave}); refresh(); event->accept();
}
void NativeNotificationCenterSurface::mousePressEvent(QMouseEvent *event) {
    forceActiveFocus(Qt::MouseFocusReason);
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=event->position().x(),.y=event->position().y(),.buttons=1});
    refresh(); event->accept();
}
void NativeNotificationCenterSurface::mouseReleaseEvent(QMouseEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=event->position().x(),.y=event->position().y()});
    refresh(); event->accept();
}
void NativeNotificationCenterSurface::mouseUngrabEvent() {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_cancel}); refresh();
}
void NativeNotificationCenterSurface::wheelEvent(QWheelEvent *event) {
    if (!m->view || !controlBounds(QStringLiteral("notification-list")).contains(event->position())) { event->ignore(); return; }
    const bool precise = !event->pixelDelta().isNull();
    const auto delta = precise ? event->pixelDelta() : event->angleDelta();
    const auto scale = precise ? 1.0 : 1.0 / 8.0;
    const auto result = m->view->input({.kind=ii::gui::WidgetInputKind::scroll,.x=event->position().x(),.y=event->position().y(),
        .scroll_y=-double(delta.y()) * scale,.scroll_x=-double(delta.x()) * scale,.precise_scroll=precise});
    refresh(); if (result) event->accept(); else event->ignore();
}
void NativeNotificationCenterSurface::keyPressEvent(QKeyEvent *event) {
    const auto key = translateKey(event->key());
    if (!m->view || key == ii::gui::WidgetKey::none) { event->ignore(); return; }
    (void)m->view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=key,.shift=bool(event->modifiers() & Qt::ShiftModifier)});
    refresh(); event->accept();
}
void NativeNotificationCenterSurface::keyReleaseEvent(QKeyEvent *event) {
    const auto key = translateKey(event->key());
    if (!m->view || key == ii::gui::WidgetKey::none) { event->ignore(); return; }
    (void)m->view->input({.kind=ii::gui::WidgetInputKind::key_up,.key=key,.shift=bool(event->modifiers() & Qt::ShiftModifier)});
    refresh(); event->accept();
}
