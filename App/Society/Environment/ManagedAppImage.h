#pragma once

#include <iiUpdateManager/ApplicationImage.h>
#include <filesystem>
#include <functional>

/// Explicit inputs for a first install. The caller owns the image, a private
/// staging parent and the destination parent for the duration of the call.
/// No existing application or data directory may be replaced.
struct ManagedAppImageRequest final {
    std::filesystem::path image;
    iisacc::updates::native::PackageIdentity identity;
    std::filesystem::path stagedApplication;
    std::filesystem::path destination;
};

enum class ManagedAppImageResult { installed, cancelled, invalid, imageRejected, untrusted, targetExists, publishFailed, recoveryRequired };

/// Create a missing application parent with private access or validate an
/// existing one without changing its permissions. Symlinks, noncanonical
/// paths, other owners and directories accessible by other users are rejected.
/// The caller owns the surrounding directory and controls concurrent writes.
[[nodiscard]] bool ensurePrivateApplicationDirectory(const std::filesystem::path &directory) noexcept;

/// Validate or create the user's ordinary Applications directory, then create
/// or validate its private iisacc child. Existing permissions are never changed.
[[nodiscard]] bool ensureManagedApplicationDirectory(const std::filesystem::path &applications) noexcept;

/// Restore and verify an authenticated app image and publish it exactly once.
/// The injected verifier must check platform signing, publisher, bundle identity
/// and version, and must not mutate the application. The caller must protect
/// both parent directories from concurrent writers. The destination is never
/// overwritten. A failed post-publication check attempts to move the new tree
/// back to staging; an uncertain recovery is reported explicitly. No installer
/// or application is started. This synchronous operation is not thread-safe.
[[nodiscard]] ManagedAppImageResult installManagedAppImage(
    const ManagedAppImageRequest &request,
    const std::function<bool(const std::filesystem::path &)> &verify,
    const std::function<bool()> &beginPublication);
