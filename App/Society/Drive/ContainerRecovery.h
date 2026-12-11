#pragma once

#include <QString>
#include <atomic>
#include <memory>

namespace society::drive {
// Owned input for one background connection attempt. The caller supplies the
// selected package, settings location and cancellation authority; no account
// credentials or UI objects cross the worker boundary.
struct ContainerRecoveryInput final {
    QString package;
    QString settings;
    QString expectedId;
    bool userSelected = false;
    std::shared_ptr<std::atomic_bool> allowed;
};

// A result is an observation of the selection, never a license grant.
struct ContainerRecoveryResult final {
    bool connected = false;
    QString code;
};

// Validates an existing ready package and atomically registers it. Automatic
// account recovery cannot replace a different current local selection. All I/O
// runs on the caller's worker; this object retains no data between executions.
class ContainerRecovery final {
public:
    [[nodiscard]] ContainerRecoveryResult execute(const ContainerRecoveryInput &input) const;
};
}
