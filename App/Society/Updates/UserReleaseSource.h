#pragma once

#include <iiUpdateManager/ApplicationDelta.h>
#include <QString>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// An artifact's name is relative to the explicitly selected release folder.
/// Its identity comes from a verified publisher-signed descriptor, not from the
/// storage provider. This value owns no filesystem or network authority.
struct UserReleaseArtifact final {
    QString name;
    iisacc::updates::native::PackageIdentity identity;
};

/// A patch binds one installed version and canonical base image to the target
/// image in the enclosing release. A missing patch never implies a full update.
struct UserReleaseDelta final {
    QString baseVersion;
    iisacc::updates::native::PackageIdentity base;
    UserReleaseArtifact patch;
};

/// Immutable metadata authenticated by the publisher independently of the
/// user's selected storage. The caller owns and controls the source directory.
struct UserRelease final {
    QString version, minimumSystemVersion;
    UserReleaseArtifact image;
    std::vector<UserReleaseDelta> deltas;
};

/// The host supplies the platform verifier and pinned team. It must reject any
/// descriptor whose complete bundle, publisher, identifier or version fails
/// platform validation. It is called synchronously with a private copy.
using UserReleaseVerifier = std::function<bool(const std::filesystem::path &, std::string_view,
                                                std::string_view, std::string_view)>;

/// Snapshot a bounded, codeless signed release bundle from the chosen folder,
/// authenticate it, and parse only its authenticated data. `privateParent`
/// must be a caller-owned private directory; temporary descriptor copies are
/// removed before return. No network, installation or process launch occurs.
[[nodiscard]] std::optional<UserRelease> readUserRelease(
    const QString &sourceDirectory, const QString &privateParent, const QString &trustedTeam,
    const UserReleaseVerifier &verify);

/// Copy exactly one authenticated artifact into a new private output file,
/// checking its signed size and SHA-256 while streaming. Reject symlinks,
/// unsafe basenames, unexpected bytes and an already existing destination.
/// The caller owns the private destination directory and serializes access.
[[nodiscard]] bool copyUserReleaseArtifact(
    const QString &sourceDirectory, const UserReleaseArtifact &artifact, const QString &destination,
    const std::function<bool()> &continueCopy = {});
