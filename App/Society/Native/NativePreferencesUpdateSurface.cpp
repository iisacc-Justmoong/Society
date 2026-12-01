#include "NativePreferencesUpdateSurface.h"
#include "NativePreferencesUpdate.generated.h"
#include "QtPaintDevice.h"

#include <LVUI/Popover.h>
#include <iiGUI>
#include <QAccessible>
#include <QAccessibleObject>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <algorithm>
#include <mutex>
#include <utility>

namespace {
using View = lvui_generated::NativePreferencesUpdate;
ii::gui::WidgetKey keyFor(int key) {
    using Key = ii::gui::WidgetKey;
    switch (key) {
    case Qt::Key_Tab: return Key::tab;
    case Qt::Key_Return: case Qt::Key_Enter: return Key::enter;
    case Qt::Key_Space: return Key::space;
    default: return Key::none;
    }
}
/// Each identity is owned by the surface and survives individual layout passes.
class UpdateActionNode final : public QObject {
public:
    UpdateActionNode(NativePreferencesUpdateSurface *owner, QString action)
        : QObject(owner), surface(owner), id(std::move(action)) {}
    QPointer<NativePreferencesUpdateSurface> surface;
    QString id;
};
QList<UpdateActionNode *> visibleActions(NativePreferencesUpdateSurface *surface) {
    QList<UpdateActionNode *> result;
    if (surface) for (auto *child : surface->children())
        if (auto *node = dynamic_cast<UpdateActionNode *>(child); node && !surface->controlBounds(node->id).isEmpty())
            result.append(node);
    return result;
}
/// Expose the section and each currently visible action separately.
class UpdateAccessible final : public QAccessibleObject {
public:
    explicit UpdateAccessible(NativePreferencesUpdateSurface *surface) : QAccessibleObject(surface), surface_(surface) {}
    QAccessibleInterface *parent() const override {
        return surface_ && surface_->parentItem() ? QAccessible::queryAccessibleInterface(surface_->parentItem()) : nullptr;
    }
    QAccessibleInterface *child(int index) const override {
        const auto actions = visibleActions(surface_);
        return index >= 0 && index < actions.size() ? QAccessible::queryAccessibleInterface(actions[index]) : nullptr;
    }
    int childCount() const override { return visibleActions(surface_).size(); }
    int indexOfChild(const QAccessibleInterface *item) const override {
        for (int i = 0; i < childCount(); ++i) if (child(i) == item) return i;
        return -1;
    }
    QString text(QAccessible::Text type) const override {
        if (!surface_) return {};
        if (type == QAccessible::Name) return QObject::tr("Software update");
        return type == QAccessible::Description ? surface_->property("updateStatus").toString() : QString();
    }
    QRect rect() const override {
        if (!surface_ || !surface_->window()) return {};
        return {surface_->window()->mapToGlobal(surface_->mapToScene(QPointF()).toPoint()), surface_->size().toSize()};
    }
    QAccessible::Role role() const override { return QAccessible::Grouping; }
    QAccessible::State state() const override {
        QAccessible::State value; value.invisible = !surface_ || !surface_->isVisible(); return value;
    }
private:
    QPointer<NativePreferencesUpdateSurface> surface_;
};
class UpdateActionAccessible final : public QAccessibleObject, public QAccessibleActionInterface {
public:
    explicit UpdateActionAccessible(UpdateActionNode *node) : QAccessibleObject(node), node_(node) {}
    QAccessibleInterface *parent() const override {
        return node_ && node_->surface ? QAccessible::queryAccessibleInterface(node_->surface) : nullptr;
    }
    QAccessibleInterface *child(int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text type) const override {
        if (!node_ || type != QAccessible::Name) return {};
        if (node_->id == QLatin1String("preferences-check-updates")) return QObject::tr("Check for updates");
        if (node_->id == QLatin1String("preferences-install-update")) return QObject::tr("Download update");
        return QObject::tr("Cancel");
    }
    QRect rect() const override {
        if (!node_ || !node_->surface || !node_->surface->window()) return {};
        auto *surface = node_->surface.data(); const auto bounds = surface->controlBounds(node_->id);
        return {surface->window()->mapToGlobal(surface->mapToScene(bounds.topLeft()).toPoint()), bounds.size().toSize()};
    }
    QAccessible::Role role() const override { return QAccessible::Button; }
    QAccessible::State state() const override {
        QAccessible::State value;
        value.invisible = !node_ || !node_->surface || !node_->surface->isVisible() || node_->surface->controlBounds(node_->id).isEmpty();
        if (!value.invisible && node_->id == QLatin1String("preferences-check-updates"))
            value.disabled = node_->surface->property("updateBusy").toBool();
        if (!value.invisible && node_->id == QLatin1String("preferences-install-update"))
            value.disabled = !node_->surface->property("updateCanPrepare").toBool();
        return value;
    }
    void *interface_cast(QAccessible::InterfaceType type) override {
        return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface *>(this) : nullptr;
    }
    QStringList actionNames() const override { return {pressAction()}; }
    void doAction(const QString &action) override {
        if (node_ && node_->surface && action == pressAction() && !state().disabled)
            (void)node_->surface->activateControl(node_->id);
    }
    QStringList keyBindingsForAction(const QString &) const override { return {}; }
private:
    QPointer<UpdateActionNode> node_;
};
QAccessibleInterface *updateAccessibleFactory(const QString &, QObject *object) {
    if (auto *surface = qobject_cast<NativePreferencesUpdateSurface *>(object)) return new UpdateAccessible(surface);
    if (auto *node = dynamic_cast<UpdateActionNode *>(object)) return new UpdateActionAccessible(node);
    return nullptr;
}
}

struct NativePreferencesUpdateSurface::Impl final {
    PreferencesUpdatePresentation presentation;
    std::shared_ptr<QtPaintDevice> device = std::make_shared<QtPaintDevice>();
    std::shared_ptr<ii::gui::PaintView> view;
    std::shared_ptr<View::Scope> scope;
    QImage image;
    std::mutex mutex;
    QString error;
    bool rendering = false;
};

NativePreferencesUpdateSurface::NativePreferencesUpdateSurface(QQuickItem *parent)
    : QQuickPaintedItem(parent), m(std::make_unique<Impl>()) {
    static std::once_flag accessible;
    std::call_once(accessible, [] { QAccessible::installFactory(updateAccessibleFactory); });
    setObjectName(QStringLiteral("preferencesUpdateSection"));
    setClip(true); setAcceptHoverEvents(true); setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemIsFocusScope, true); setActiveFocusOnTab(true);
    for (const auto *id : {"preferences-check-updates", "preferences-install-update", "preferences-cancel-update"})
        (void)new UpdateActionNode(this, QString::fromLatin1(id));
    const QPointer<NativePreferencesUpdateSurface> guard(this);
    auto result = ii::gui::PaintView::create(m->device, [&](auto &builder) {
        return View::build(builder, {}, [&](View::Scope &scope) {
            auto &vm = scope.backend_0;
            vm.title.set(tr("Software update").toStdString());
            vm.checkText.set(tr("Check for updates").toStdString());
            vm.updateText.set(tr("Download update").toStdString());
            vm.cancelText.set(tr("Cancel").toStdString());
            vm.check = [guard] {
                if (guard) emit guard->checkRequested();
            };
            vm.prepare = [guard] {
                if (guard) emit guard->prepareRequested();
            };
            vm.cancel = [guard] {
                if (guard) emit guard->cancelRequested();
            };
        }, &m->scope);
    }, View::appearance());
    if (result) m->view = *result; else m->error = QString::fromStdString(result.error().message);
    connect(parent, &QQuickItem::widthChanged, this, [this, parent] { setImplicitWidth(parent->width()); });
    setImplicitWidth(parent->width());
    // The first measured frame grows this initial extent to fit wrapped text.
    setImplicitHeight(lvui::PopoverConfiguration{}.padding * 8);
}

NativePreferencesUpdateSurface::~NativePreferencesUpdateSurface() {
    disconnect(this, nullptr, this, nullptr);
    if (m->view) (void)m->view->close();
}
QString NativePreferencesUpdateSurface::errorString() const { return m->error; }
void NativePreferencesUpdateSurface::setPresentation(PreferencesUpdatePresentation value) {
    if (m->presentation == value) return;
    m->presentation = std::move(value); refresh();
    if (QAccessible::isActive()) { QAccessibleEvent event(this, QAccessible::ObjectReorder); QAccessible::updateAccessibility(&event); }
}
void NativePreferencesUpdateSurface::refresh() {
    if (!m->view || !m->scope || width() <= 0 || m->rendering) return;
    QScopedValueRollback<bool> rendering(m->rendering, true);
    auto &vm = m->scope->backend_0;
    const auto &presentation = m->presentation;
    vm.width.set(width()); vm.status.set(presentation.status.toStdString());
    vm.checking.set(presentation.busy); vm.available.set(presentation.available);
    vm.canPrepare.set(presentation.canPrepare); vm.canCancel.set(presentation.canCancel);
    setProperty("updateStatus", presentation.status);
    setProperty("updateBusy", presentation.busy);
    setProperty("updateCanPrepare", presentation.canPrepare);
    const auto availableHeight = window() ? std::max(height(), qreal(window()->height())) : height();
    if (availableHeight <= 0) return;
    const auto frame = m->view->paint({width(), availableHeight}, window() ? window()->effectiveDevicePixelRatio() : 1.0);
    if (!frame) { m->error = QString::fromStdString(frame.error().message); return; }
    qreal bottom = 0;
    for (const auto *id : {"preferences-check-updates", "preferences-install-update", "preferences-cancel-update"})
        if (const auto button = m->view->find(id))
            if (const auto snap = button->snapshot(); snap && snap->visible)
                bottom = std::max(bottom, qreal(snap->bounds.y + snap->bounds.height));
    if (bottom > 0) {
        const auto required = bottom + lvui::PopoverConfiguration{}.padding;
        if (!qFuzzyCompare(implicitHeight(), required)) setImplicitHeight(required);
    }
    { std::lock_guard lock(m->mutex); m->image = m->device->image(); }
    m->error.clear(); update();
}
QRectF NativePreferencesUpdateSurface::controlBounds(const QString &id) const {
    if (!m->view) return {};
    const auto node = m->view->find(id.toStdString());
    if (!node) return {};
    const auto snap = node->snapshot();
    if (!snap || !snap->visible) return {};
    return {snap->bounds.x, snap->bounds.y, snap->bounds.width, snap->bounds.height};
}
bool NativePreferencesUpdateSurface::activateControl(const QString &id) {
    if (!m->view) return false;
    const auto node = m->view->find(id.toStdString());
    return node && bool(node->activate());
}
void NativePreferencesUpdateSurface::paint(QPainter *painter) {
    std::lock_guard lock(m->mutex); if (!m->image.isNull()) painter->drawImage(QPointF(), m->image);
}
void NativePreferencesUpdateSurface::geometryChange(const QRectF &next, const QRectF &previous) {
    QQuickPaintedItem::geometryChange(next, previous); if (next.size() != previous.size()) refresh();
}
void NativePreferencesUpdateSurface::hoverMoveEvent(QHoverEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_move,.x=event->position().x(),.y=event->position().y()});
    refresh(); event->accept();
}
void NativePreferencesUpdateSurface::hoverLeaveEvent(QHoverEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_leave}); refresh(); event->accept();
}
void NativePreferencesUpdateSurface::mousePressEvent(QMouseEvent *event) {
    forceActiveFocus(Qt::MouseFocusReason);
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=event->position().x(),.y=event->position().y(),.buttons=1});
    refresh(); event->accept();
}
void NativePreferencesUpdateSurface::mouseReleaseEvent(QMouseEvent *event) {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=event->position().x(),.y=event->position().y()});
    refresh(); event->accept();
}
void NativePreferencesUpdateSurface::mouseUngrabEvent() {
    if (m->view) (void)m->view->input({.kind=ii::gui::WidgetInputKind::pointer_cancel}); refresh();
}
void NativePreferencesUpdateSurface::keyPressEvent(QKeyEvent *event) {
    const auto key = keyFor(event->key());
    if (!m->view || key == ii::gui::WidgetKey::none) { event->ignore(); return; }
    (void)m->view->input({.kind=ii::gui::WidgetInputKind::key_down,.key=key,.shift=bool(event->modifiers() & Qt::ShiftModifier)});
    refresh(); event->accept();
}
void NativePreferencesUpdateSurface::keyReleaseEvent(QKeyEvent *event) {
    const auto key = keyFor(event->key());
    if (!m->view || key == ii::gui::WidgetKey::none) { event->ignore(); return; }
    (void)m->view->input({.kind=ii::gui::WidgetInputKind::key_up,.key=key,.shift=bool(event->modifiers() & Qt::ShiftModifier)});
    refresh(); event->accept();
}
