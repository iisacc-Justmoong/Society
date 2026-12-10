#pragma once

// SOC-4 Windows named-pipe transport helpers for the local license broker.
// Free of Qt so they can be cross-compiled and tested with mingw.
#ifdef _WIN32
#include "../../Shared/WindowsPipePeer.h"
#include "LicenseBrokerProtocol.h"
#include <sddl.h>
#include <memory>
#include <string>

namespace society::license::broker {

// String SID of the user that owns this process ("S-1-5-21-..."); empty on failure.
[[nodiscard]] inline std::wstring currentUserSid() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return {};
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::wstring result;
    if (size > 0 && size <= 1024) {
        auto buffer = std::make_unique<unsigned char[]>(size);
        LPWSTR text = nullptr;
        if (GetTokenInformation(token, TokenUser, buffer.get(), size, &size)
            && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.get())->User.Sid, &text) && text) {
            result = text;
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return result;
}

// Pipe name for the current user, or empty when the SID cannot be read (fail closed).
[[nodiscard]] inline std::wstring currentUserPipeName() { return windowsPipeName(currentUserSid()); }

// The configured Store package family, widened for the Win32 comparison.
[[nodiscard]] inline std::wstring allowedPackageFamily() { return widen(WindowsStorePackageFamilyName); }

// True until the real Store package family name replaces the placeholder.
[[nodiscard]] inline bool packageFamilyPending() {
    const std::string_view family(WindowsStorePackageFamilyName);
    return family.size() >= 8 && family.substr(family.size() - 8) == "_PENDING";
}

// Allowlist decision for one accepted pipe end. Same-user and local-only checks
// run separately (QLocalServer ACL plus LocalBackendPeer); this adds the Store
// package identity of the kernel-reported peer process.
[[nodiscard]] inline bool licensePeerAllowed(HANDLE pipe) {
    return society::peer::allowedLicensePeer(pipe, allowedPackageFamily());
}

} // namespace society::license::broker
#endif
