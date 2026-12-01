#pragma once

#include <QCoreApplication>

#if defined(Q_OS_MACOS) && !defined(Q_OS_IOS)
/// Owns the desktop daemon's Qt event-dispatch boundary. Events may arrive on
/// any Qt 6 event-loop thread; callers must stop application-owned threads
/// before destroying the application. No event or receiver is retained.
class DaemonApplication final : public QCoreApplication {
public:
    using QCoreApplication::QCoreApplication;
    /// Delivers exactly one event and returns Qt's result to the caller.
    bool notify(QObject *receiver, QEvent *event) override;
};
#else
using DaemonApplication = QCoreApplication;
#endif
