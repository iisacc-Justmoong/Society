#pragma once

// SOC-4 local license broker wire protocol, shared by the Unix-socket and the
// Windows named-pipe transports. Header-only and free of Qt so the Windows
// pieces can be cross-compiled and tested without a Qt for Windows toolchain.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace society::license {

// Windows pipe allowlist: the single Store package family allowed to connect.
// CMake derives the production value from the reviewed Windows Store catalogue.
// The fallback permits standalone consumers of this Qt-free protocol header;
// it must remain equal to the Dreamscapes entry in that catalogue.
#ifndef SOCIETY_DREAMSCAPES_STORE_PACKAGE_FAMILY
#define SOCIETY_DREAMSCAPES_STORE_PACKAGE_FAMILY "iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8"
#endif
inline constexpr const char *WindowsStorePackageFamilyName = SOCIETY_DREAMSCAPES_STORE_PACKAGE_FAMILY;

namespace broker {

inline constexpr std::uint32_t MaxFrameBytes = 4096;
inline constexpr int FallbackMilliseconds = 750;
inline constexpr int AbortMilliseconds = 10000;
inline constexpr int MaxConnections = 16;
inline constexpr std::string_view DirectoryName = ".iisacc-society-ipc-v1";
inline constexpr std::string_view WindowsDirectoryName = "iisacc-society-ipc-v1";
inline constexpr std::string_view WindowsPipePrefix = "iisacc-society-ipc-v1-";

enum class FrameState { Incomplete, Ready, Invalid };

// Frame: 4-byte big-endian length followed by that many bytes of JSON. A frame
// that is empty, larger than MaxFrameBytes, or followed by extra bytes is invalid.
[[nodiscard]] inline FrameState inspectFrame(const unsigned char *bytes, std::size_t size, std::uint32_t &length) {
    length = 0;
    if (size < 4) return FrameState::Incomplete;
    length = (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) | (std::uint32_t(bytes[2]) << 8) | std::uint32_t(bytes[3]);
    if (length == 0 || length > MaxFrameBytes || size > std::size_t(length) + 4) return FrameState::Invalid;
    return size < std::size_t(length) + 4 ? FrameState::Incomplete : FrameState::Ready;
}

[[nodiscard]] inline std::string frameHeader(std::uint32_t length) {
    return {char(length >> 24), char(length >> 16), char(length >> 8), char(length)};
}

// An empty operation is the legacy license request.
[[nodiscard]] inline bool knownOperation(std::string_view operation) {
    return operation.empty() || operation == "local-license-v2" || operation == "update"
        || operation == "license-reverify" || operation == "license-subscribe"
        || operation == "container-recover-v1" || operation == "container-select-v1" || operation == "container-local-v1";
}

// Requests answered by the daemon's signed verification state rather than the legacy path.
[[nodiscard]] inline bool usesVerification(std::string_view operation, bool reportsClientInfo) {
    return operation == "license-reverify" || operation == "license-subscribe"
        || (operation == "local-license-v2" && reportsClientInfo);
}

// Per-user pipe name; QLocalServer adds the \\.\pipe\ prefix. Only a string SID
// ("S-1-5-21-...") is accepted so another user's name cannot be formed by accident.
[[nodiscard]] inline std::wstring windowsPipeName(std::wstring_view userSid) {
    if (userSid.size() < 4 || userSid.size() > 184 || userSid.substr(0, 2) != L"S-") return {};
    for (const auto c : userSid.substr(2))
        if (!((c >= L'0' && c <= L'9') || c == L'-')) return {};
    std::wstring name(WindowsPipePrefix.begin(), WindowsPipePrefix.end());
    return name.append(userSid).append(L"-broker");
}

[[nodiscard]] inline std::wstring widen(std::string_view ascii) { return {ascii.begin(), ascii.end()}; }

} // namespace broker
} // namespace society::license
