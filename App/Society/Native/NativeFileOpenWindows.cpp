#include "NativeFileOpen.h"
#include "NativeFileOpenWindows_p.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <limits>
#include <string_view>

namespace society::native {
namespace detail {
std::optional<std::wstring> windowsShellPath(std::string_view path) {
    if (path.empty() || path.size() > 32767 || path.find('\0') != std::string_view::npos ||
        path.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)())) return {};
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
                                            static_cast<int>(path.size()), nullptr, 0);
    if (!length) return {};
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(), static_cast<int>(path.size()),
                            result.data(), length) != length) return {};
    auto native = std::filesystem::path(result);
    if (!native.is_absolute() || result.starts_with(L"\\\\.\\")) return {};
    native.make_preferred();
    result = native.native();
    if (GetFileAttributesW(result.c_str()) == INVALID_FILE_ATTRIBUTES) return {};
    return result;
}
}
namespace {
struct Apartment final {
    HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};
}

std::optional<std::string> openNativeFile(const std::string &absolutePath) {
    const auto path = detail::windowsShellPath(absolutePath);
    if (!path) return "The file path is invalid or unavailable";
    Apartment apartment;
    if (FAILED(apartment.status)) return "The file must be opened from the application thread";
    SHELLEXECUTEINFOW request{};
    request.cbSize = sizeof(request);
    request.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
    request.lpVerb = L"open";
    request.lpFile = path->c_str();
    request.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&request)) return "The operating system could not open this file";
    if (request.hProcess) CloseHandle(request.hProcess);
    return {};
}

std::optional<std::string> revealNativeFile(const std::string &absolutePath) {
    const auto path = detail::windowsShellPath(absolutePath);
    if (!path) return "The file path is invalid or unavailable";
    Apartment apartment;
    if (FAILED(apartment.status)) return "The file must be revealed from the application thread";
    PIDLIST_ABSOLUTE item = nullptr;
    if (FAILED(SHParseDisplayName(path->c_str(), nullptr, &item, 0, nullptr)) || !item)
        return "The operating system could not locate this file";
    const auto result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    CoTaskMemFree(item);
    if (FAILED(result)) return "The operating system could not show this file";
    return {};
}

std::optional<std::string> shareNativeFiles(const std::vector<std::string> &) {
    return "Sharing files is not yet available on this platform";
}
}
