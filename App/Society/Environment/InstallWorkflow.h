#pragma once

#include <QString>
#include <functional>

/// The host supplies all effects. Empty error strings indicate success; no
/// callback is retained after runFirstInstall returns. The host serializes the
/// callbacks and owns package storage, platform verification and installation.
/// The legacy handoff port may synchronously perform a managed installation;
/// when confirmInstalled is supplied, success additionally requires observation.
struct FirstInstallPorts final {
    std::function<bool()> targetPresent;
    std::function<QString()> downloadAndCheck;
    std::function<QString()> verifyIdentity;
    std::function<QString()> handoff;
    std::function<bool()> confirmInstalled;
};
/// A legacy handoff alone is not installation. installed is true only when the
/// supplied completion observation confirms the expected target after success.
struct FirstInstallResult final { bool handedOff = false; QString error; bool installed = false; };

/// Order the first-install gates and stop immediately on failure or if a target
/// appears. Updating an existing app requires a separate lifecycle coordinator.
[[nodiscard]] FirstInstallResult runFirstInstall(const FirstInstallPorts &ports);
