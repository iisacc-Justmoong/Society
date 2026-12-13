#pragma once
#include <filesystem>

namespace society::native {
// Starts the daemon beside the supplied application executable without a
// console window. The path is supplied by the running application or tests.
[[nodiscard]] bool startWindowsBackend(const std::filesystem::path &applicationDirectory);
[[nodiscard]] bool startBundledWindowsBackend();
}
