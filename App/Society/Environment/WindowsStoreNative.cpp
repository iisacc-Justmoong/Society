#include "WindowsStoreNative.h"

#if defined(_WIN32)
#include <windows.h>
#include <appmodel.h>
#include <shobjidl.h>
#include <cstddef>
#include <cstdint>
#include <vector>
#endif

namespace society::windows {
#if defined(_WIN32)
namespace {
/// Limit inputs to the Windows package-family grammar used by the signed
/// catalogue. Paths and command-line arguments cannot be passed to Windows.
bool validFamily(std::wstring_view value) {
    const auto split = value.find(L'_');
    if (split == value.npos || split < 3 || split > 50 || value.size() != split + 14) return false;
    const auto alnum = [](wchar_t c) { return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9'); };
    if (!alnum(value.front())) return false;
    for (std::size_t i = 1; i < split; ++i)
        if (!alnum(value[i]) && value[i] != L'.' && value[i] != L'-') return false;
    for (std::size_t i = split + 1; i < value.size(); ++i)
        if (!((value[i] >= L'a' && value[i] <= L'z') || (value[i] >= L'0' && value[i] <= L'9'))) return false;
    return true;
}
wchar_t foldAscii(wchar_t c) { return c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c; }
bool equalAscii(std::wstring_view left, std::wstring_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t i = 0; i < left.size(); ++i) if (foldAscii(left[i]) != foldAscii(right[i])) return false;
    return true;
}
bool belongsToFamily(std::wstring_view application, std::wstring_view family) {
    if (application.size() <= family.size() + 1 || application.size() > 256 || application[family.size()] != L'!' ||
        !equalAscii(application.substr(0, family.size()), family)) return false;
    for (const auto c : application.substr(family.size() + 1))
        if (!((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') ||
              c == L'.' || c == L'_' || c == L'-')) return false;
    return true;
}
}
#endif

StoreObservation observeStorePackage(std::wstring_view family) {
#if defined(_WIN32)
    if (!validFamily(family)) return {};
    const std::wstring nativeFamily(family);
    UINT32 count = 0, length = 0;
    const auto first = GetPackagesByPackageFamily(nativeFamily.c_str(), &count, nullptr, &length, nullptr);
    if (first == APPMODEL_ERROR_NO_PACKAGE || (first == ERROR_SUCCESS && count == 0))
        return {StoreObservation::State::absent, {}};
    // Bound allocations and treat a changed or inaccessible package database
    // as unknown, not as permission to install a duplicate.
    if (first != ERROR_INSUFFICIENT_BUFFER || !count || count > 64 || !length || length > 65536) return {};
    std::vector<PWSTR> names(count);
    std::vector<WCHAR> strings(length);
    if (GetPackagesByPackageFamily(nativeFamily.c_str(), &count, names.data(), &length, strings.data()) != ERROR_SUCCESS)
        return {};
    if (!count) return {StoreObservation::State::absent, {}};
    std::wstring application;
    bool ambiguous = false;
    for (UINT32 i = 0; i < count; ++i) {
        PACKAGE_INFO_REFERENCE reference{};
        if (OpenPackageInfoByFullName(names[i], 0, &reference) != ERROR_SUCCESS) { ambiguous = true; continue; }
        UINT32 bytes = 0, applications = 0;
        const auto required = GetPackageApplicationIds(reference, &bytes, nullptr, &applications);
        if (required == ERROR_INSUFFICIENT_BUFFER && bytes && bytes <= 65536) {
            std::vector<std::max_align_t> storage((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            if (GetPackageApplicationIds(reference, &bytes, reinterpret_cast<BYTE *>(storage.data()), &applications) == ERROR_SUCCESS &&
                applications <= 64 && applications * sizeof(PCWSTR) <= bytes) {
                const auto ids = reinterpret_cast<PCWSTR const *>(storage.data());
                const auto begin = reinterpret_cast<std::uintptr_t>(storage.data());
                const auto end = begin + bytes;
                for (UINT32 j = 0; j < applications; ++j) {
                    const auto address = reinterpret_cast<std::uintptr_t>(ids[j]);
                    if (address < begin || address >= end || (address - begin) % alignof(wchar_t) != 0) { ambiguous = true; continue; }
                    const auto maxLength = (end - address) / sizeof(wchar_t);
                    std::size_t n = 0;
                    while (n < maxLength && ids[j][n] != L'\0') ++n;
                    if (n == maxLength) { ambiguous = true; continue; }
                    const std::wstring candidate(ids[j], n);
                    if (!belongsToFamily(candidate, family)) { ambiguous = true; continue; }
                    if (!application.empty() && !equalAscii(application, candidate)) ambiguous = true;
                    else application = candidate;
                }
            } else ambiguous = true;
        } else if (required != ERROR_SUCCESS) ambiguous = true;
        ClosePackageInfo(reference);
    }
    return {StoreObservation::State::installed, ambiguous ? std::wstring{} : application};
#else
    (void)family;
    return {};
#endif
}

bool activateStorePackage(std::wstring_view family) {
#if defined(_WIN32)
    const auto observed = observeStorePackage(family);
    if (observed.state != StoreObservation::State::installed || observed.applicationId.empty()) return false;
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE) return false;
    IApplicationActivationManager *manager = nullptr;
    const auto created = CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
                                           IID_IApplicationActivationManager, reinterpret_cast<void **>(&manager));
    DWORD processId = 0;
    const auto activated = SUCCEEDED(created) && manager &&
        SUCCEEDED(manager->ActivateApplication(observed.applicationId.c_str(), nullptr, AO_NONE, &processId));
    if (manager) manager->Release();
    if (SUCCEEDED(initialized)) CoUninitialize();
    return activated;
#else
    (void)family;
    return false;
#endif
}
} // namespace society::windows
