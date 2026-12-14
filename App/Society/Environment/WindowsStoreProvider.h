#pragma once

#include <QString>

/// A read-only, current-user package observation. An installed package can
/// have no unambiguous application to activate; it must still be reported as
/// installed rather than converted into another installation opportunity.
struct WindowsStorePackage final {
    enum class State { unavailable, absent, installed };
    State state = State::unavailable;
    QString applicationId;
};

/// Query the operating system for the supplied package family. No package is
/// installed, launched or changed. A failure is distinct from absence. The
/// caller owns the family string; no state or handles escape the call.
[[nodiscard]] WindowsStorePackage observeWindowsStorePackage(const QString &family);

/// Reobserve the family and request activation only when Windows reports one
/// unambiguous application belonging to it. Success means the OS accepted the
/// request, not that the application is usable. No callback is retained.
[[nodiscard]] bool activateWindowsStorePackage(const QString &family);
