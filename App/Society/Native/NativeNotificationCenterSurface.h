#pragma once

#include <QQuickPaintedItem>
#include <QVariant>
#include <memory>
#include <string>

/// Qt shell adapter for the LVUI notification center. The injected model owns
/// the records; this surface owns only a presentation snapshot. All methods
/// and callbacks run on the Qt UI thread. Its lifetime is managed by QML.
class NativeNotificationCenterSurface : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QObject *notifications READ notifications WRITE setNotifications NOTIFY notificationsChanged)
    Q_PROPERTY(bool touchNavigation READ touchNavigation WRITE setTouchNavigation NOTIFY touchNavigationChanged)
public:
    /// Construct on the UI thread; the optional Qt parent owns the surface.
    explicit NativeNotificationCenterSurface(QQuickItem *parent = nullptr);
    /// Revoke callbacks and release the retained LVUI view before Qt detaches it.
    ~NativeNotificationCenterSurface() override;

    /// Return the borrowed source model, or null after the model is destroyed.
    [[nodiscard]] QObject *notifications() const;
    /// Replace the borrowed model; null or a non-list model presents an empty state.
    void setNotifications(QObject *model);
    /// Report whether the host requested the larger touch action target.
    [[nodiscard]] bool touchNavigation() const;
    /// Update touch action geometry without changing the underlying records.
    void setTouchNavigation(bool enabled);

    /// Open at the supplied live Qt anchor; invalid anchors leave the view closed.
    Q_INVOKABLE void openFor(const QVariant &anchor);
    /// Close the presentation and return focus to its still-visible anchor.
    Q_INVOKABLE void close();
    /// Report whether the view and its most recent render are usable.
    [[nodiscard]] bool ready() const;
    /// Return the last view construction or rendering failure, if any.
    [[nodiscard]] QString errorString() const;
    /// Return the number of entries in the current immutable snapshot.
    [[nodiscard]] int entryCount() const;
    /// Return a snapshot message, or an empty string for an invalid index.
    [[nodiscard]] QString entryMessage(int index) const;
    /// Read a visible LVUI control rectangle in this surface's coordinates.
    [[nodiscard]] QRectF controlBounds(const QString &id) const;
    /// Read the rectangle of a mounted entry control; offscreen rows may be absent.
    [[nodiscard]] QRectF entryBounds(int index, const QString &id) const;
    /// Return the current and maximum vertical list offsets as x and y.
    [[nodiscard]] QPointF scrollPosition() const;
    /// Request a bounded list offset; report whether the live widget accepted it.
    bool setScrollOffset(double offset);
    /// Activate a visible named control through LVUI's normal action path.
    bool activateControl(const QString &id);
    /// Reveal an offscreen entry when needed, then request its dismissal.
    bool activateEntry(int index);

    /// Count the accessible actions in the current visible snapshot.
    [[nodiscard]] int accessibleCount() const;
    /// Borrow an accessibility node until the next model snapshot or destruction.
    [[nodiscard]] QObject *accessibleItem(int index) const;
    /// Return the localized action name for a valid accessibility index.
    [[nodiscard]] QString accessibleName(int index) const;
    /// Return the clipped screen rectangle, or empty for an offscreen action.
    [[nodiscard]] QRect accessibleRect(int index) const;
    /// Route an accessibility press through the same LVUI action as a pointer.
    void activateAccessible(int index);
    /// Let pointer events outside the popover pass through the transparent host.
    [[nodiscard]] bool contains(const QPointF &point) const override;
    /// Copy the last completed iiGUI frame; no model data is changed here.
    void paint(QPainter *painter) override;

signals:
    void notificationsChanged();
    void touchNavigationChanged();

protected:
    /// Consume Escape; close on outside presses and forward those presses.
    bool eventFilter(QObject *watched, QEvent *event) override;
    /// Recompute placement when the containing geometry changes.
    void geometryChange(const QRectF &next, const QRectF &previous) override;
    /// Forward hover movement to the retained LVUI widget tree.
    void hoverMoveEvent(QHoverEvent *event) override;
    /// Clear LVUI hover state when the pointer leaves the surface.
    void hoverLeaveEvent(QHoverEvent *event) override;
    /// Begin an LVUI pointer gesture in logical coordinates.
    void mousePressEvent(QMouseEvent *event) override;
    /// Complete an LVUI pointer gesture without reopening the popup.
    void mouseReleaseEvent(QMouseEvent *event) override;
    /// Cancel the retained gesture if Qt revokes its mouse grab.
    void mouseUngrabEvent() override;
    /// Forward wheel movement only when it targets the scrollable list.
    void wheelEvent(QWheelEvent *event) override;
    /// Translate the supported keyboard controls into iiGUI input.
    void keyPressEvent(QKeyEvent *event) override;
    /// Complete a translated keyboard gesture in iiGUI.
    void keyReleaseEvent(QKeyEvent *event) override;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
    /// Track the containing window even when QML supplies an already-attached parent.
    void bindWindow(QQuickWindow *window);
    /// Supply the shell's current translations without granting resources to the view.
    void refreshStrings();
    /// Reconcile an immutable presentation snapshot after committed model changes.
    void synchronize();
    /// Recalculate placement, then paint with the window's current device scale.
    void refresh();
    /// Queue clearing only if the originally targeted model is still current.
    void requestClear();
    /// Queue dismissal by stable id, rejecting stale models and removed entries.
    void requestDismiss(const std::string &id);
};
