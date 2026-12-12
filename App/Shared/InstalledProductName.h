#pragma once

#include <string>
#include <string_view>
#include <vector>

// The catalogue's product name remains the executable's stable name. Only the
// installed bundle gains the publisher prefix; old paths remain recognizable.
// These value-only helpers do not inspect or modify the filesystem.
namespace society::products {
[[nodiscard]] inline std::string installedName(std::string_view name) {
    return name.starts_with("iisacc ") ? std::string(name) : "iisacc " + std::string(name);
}

[[nodiscard]] inline std::vector<std::string> bundleNames(std::string_view name) {
    const auto branded = installedName(name) + ".app";
    const auto legacy = std::string(name) + ".app";
    return branded == legacy ? std::vector<std::string>{branded} : std::vector<std::string>{branded, legacy};
}
} // namespace society::products
