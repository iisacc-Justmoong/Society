#pragma once

#include <QQuickPaintedItem>
#include <QString>
#include <memory>

/// Immutable, host-supplied presentation data; it owns no external resources.
struct PreferencesUpdatePresentation final {
    QString status;
    bool busy = false, available = false, canPrepare = false, canCancel = false;
    friend bool operator==(const PreferencesUpdatePresentation &, const PreferencesUpdatePresentation &) = default;
};

/// Renders one LVUI preferences section in a Qt host. The external bridge owns
/// execution and supplies data snapshots; all view input runs on the UI thread.
class NativePreferencesUpdateSurface final : public QQuickPaintedItem {
    Q_OBJECT
public:
    explicit NativePreferencesUpdateSurface(QQuickItem *parent);
    ~NativePreferencesUpdateSurface() override;
    /// Replace only this surface's presentation snapshot; no action is run.
    void setPresentation(PreferencesUpdatePresentation value);
    /// Read a visible control's rectangle in local logical coordinates.
    [[nodiscard]] QRectF controlBounds(const QString &id) const;
    /// Activate a named LVUI control, preserving the same action as pointer input.
    bool activateControl(const QString &id);
    /// Report a view construction or rendering error without touching the model.
    [[nodiscard]] QString errorString() const;
    /// Copy the last completed frame to Qt's rendering thread.
    void paint(QPainter *painter) override;
signals:
    /// The host decides whether and when to run the requested actions.
    void checkRequested();
    void prepareRequested();
    void cancelRequested();
protected:
    /// Repaint and recompute preferred height when the layout changes its bounds.
    void geometryChange(const QRectF &next, const QRectF &previous) override;
    /// Deliver a logical-coordinate hover to the retained LVUI widget tree.
    void hoverMoveEvent(QHoverEvent *event) override;
    /// Clear retained hover state when the pointer leaves the section.
    void hoverLeaveEvent(QHoverEvent *event) override;
    /// Start a pointer gesture without executing an update directly.
    void mousePressEvent(QMouseEvent *event) override;
    /// Complete the pointer gesture and queue any requested model action.
    void mouseReleaseEvent(QMouseEvent *event) override;
    /// Cancel an incomplete gesture if the host revokes the mouse grab.
    void mouseUngrabEvent() override;
    /// Translate keyboard navigation and activation to iiGUI input.
    void keyPressEvent(QKeyEvent *event) override;
    /// Complete a translated keyboard gesture on the same UI thread.
    void keyReleaseEvent(QKeyEvent *event) override;
private:
    struct Impl;
    std::unique_ptr<Impl> m;
    /// Refresh localized presentation and calculate the required layout height.
    void refresh();
};
