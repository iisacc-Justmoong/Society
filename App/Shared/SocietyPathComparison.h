#pragma once

#include <filesystem>

namespace society::uninstall {

/// Compare complete path components conservatively across case-insensitive
/// filesystems. Linux treats unresolved non-ASCII differences as overlaps.
/// This grants no authority; callers still verify actual file identities.
[[nodiscard]] bool pathPrefix(const std::filesystem::path &parent, const std::filesystem::path &child);
[[nodiscard]] bool pathsOverlap(const std::filesystem::path &a, const std::filesystem::path &b);

} // namespace society::uninstall
