#pragma once

#include <iiUpdateManager/ApplicationUpdate.h>
#include <filesystem>
#include <optional>
#include <string>

/// Publisher pinned by the signed, bundled distribution catalogue.
[[nodiscard]] std::string managedApplicationTrustedTeam() noexcept;

/// Read the signed bundle's declared lifecycle capability. The caller must
/// independently validate platform signature before relying on this value.
[[nodiscard]] bool managedApplicationSupportsGate(const std::filesystem::path &bundle) noexcept;

/// Observe only same-user processes belonging to the exact installed bundle.
/// An unknown process identity returns no value instead of authorizing removal.
[[nodiscard]] std::optional<bool> managedApplicationIsRunning(
    const std::filesystem::path &bundle, const std::string &bundleIdentifier) noexcept;

/// Ask the exact installed app to quit normally, then wait a bounded interval
/// for its processes to exit. The caller verifies the bundle before this call.
/// No other installation is signaled and a canceled or uncertain quit fails.
[[nodiscard]] bool requestManagedApplicationStop(
    const std::filesystem::path &bundle, const std::string &bundleIdentifier) noexcept;

/// Resolve the current Society bundle without following a caller-supplied path.
[[nodiscard]] std::filesystem::path currentSocietyBundle() noexcept;

/// Resolve the marked, dedicated product directory containing the current
/// Society application. Shared parents and unmarked legacy layouts are not a
/// product directory and must not be exchanged as one.
[[nodiscard]] std::filesystem::path currentSocietyProductDirectory() noexcept;

/// Construct macOS verification and process-observation ports. The callbacks
/// authenticate the configured publisher and product, require the signed
/// lifecycle capability and compare deterministic app-image identities.
[[nodiscard]] iisacc::updates::native::ApplicationUpdateCallbacks managedApplicationCallbacks();

/// Start Society's independently signed Uninstaller bundle in update-worker
/// mode. This never invokes a package installer or uninstalls a product.
[[nodiscard]] bool launchManagedApplicationWorker(const std::filesystem::path &gate, bool waitForCallerExit = false) noexcept;

/// Check the sibling worker's signed identity and capability without starting
/// it. Scheduling must fail before recording a job if this check fails.
[[nodiscard]] bool managedApplicationWorkerAvailable() noexcept;

/// Process or recover a durable job until it reaches a terminal result, or a
/// bounded wait expires. The supplied gate is validated against the job and
/// the independently registered product and publisher identities.
[[nodiscard]] int runManagedApplicationWorker(const std::filesystem::path &gate, long waitForPid = 0) noexcept;
