#pragma once
#include <filesystem>

namespace society::native {
// Starts the daemon selected from the supplied application directory without
// a console window. The shared resolver admits colocated executables or the
// exact iiSDKBuilder Society/Daemon sibling layout. It neither replaces an
// existing service nor waits for the child to become ready; the connection
// owner retries and verifies the local peer. The caller supplies the directory.
[[nodiscard]] bool startWindowsBackend(const std::filesystem::path &applicationDirectory);
[[nodiscard]] bool startBundledWindowsBackend();
}
