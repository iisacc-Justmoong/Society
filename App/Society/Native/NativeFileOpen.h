#pragma once
#include <optional>
#include <string>
#include <vector>

namespace society::native {
// Returns an error if the operating system rejects the open request.
std::optional<std::string> openNativeFile(const std::string &absolutePath);
// Selects the supplied path in the system file manager, or returns an error.
std::optional<std::string> revealNativeFile(const std::string &absolutePath);
// Presents the system share sheet for the supplied paths at the pointer, or returns an error.
std::optional<std::string> shareNativeFiles(const std::vector<std::string> &absolutePaths);
}
