#include "UninstallWindowsMsi.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <msi.h>

#include <optional>
#include <vector>

namespace society::uninstall {
namespace {
std::optional<std::wstring> property(const wchar_t *code, const wchar_t *name) {
    DWORD size = 0;
    wchar_t probe = L'\0';
    auto status = ::MsiGetProductInfoW(code, name, &probe, &size);
    if (status != ERROR_MORE_DATA && status != ERROR_SUCCESS) return {};
    if (size > 32767) return {};
    std::vector<wchar_t> value(static_cast<std::size_t>(size) + 1);
    DWORD capacity = static_cast<DWORD>(value.size());
    status = ::MsiGetProductInfoW(code, name, value.data(), &capacity);
    if (status != ERROR_SUCCESS) return {};
    return std::wstring(value.data(), capacity);
}
std::string utf8(const std::wstring &value) {
    if (value.empty()) return {};
    const auto count = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) return {};
    std::string result(static_cast<std::size_t>(count), '\0');
    if (!::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), count, nullptr, nullptr)) return {};
    return result;
}
}

MsiSelectionResult findSocietyWindowsMsi(const std::filesystem::path &root) {
    std::vector<MsiProduct> products;
    for (DWORD index = 0; index < 100000; ++index) {
        wchar_t code[39]{};
        const auto status = ::MsiEnumProductsW(index, code);
        if (status == ERROR_NO_MORE_ITEMS) return selectSocietyMsi(root, products);
        if (status != ERROR_SUCCESS) return {false, "Windows Installer registrations could not be enumerated.", {}};
        if (::MsiQueryProductStateW(code) != INSTALLSTATE_DEFAULT) continue;
        auto name = property(code, L"InstalledProductName");
        if (!name) name = property(code, L"ProductName");
        const auto location = property(code, L"InstallLocation");
        if (!name || !location || location->empty()) continue;
        products.push_back({utf8(code), utf8(*name), std::filesystem::path(*location)});
    }
    return {false, "Too many Windows Installer registrations were returned.", {}};
}

bool scheduleSocietyWindowsMsi(const std::string &productCode, std::string &error) {
    if (!validMsiProductCode(productCode)) {
        error = "The Windows Installer product code is invalid."; return false;
    }
    std::vector<wchar_t> directory(32768);
    const auto length = ::GetSystemDirectoryW(directory.data(), static_cast<UINT>(directory.size()));
    if (!length || length >= directory.size()) { error = "The Windows system directory is unavailable."; return false; }
    const auto program = std::filesystem::path(std::wstring(directory.data(), length)) / L"msiexec.exe";
    const std::wstring code(productCode.begin(), productCode.end());
    std::wstring command = L"\"" + program.wstring() + L"\" /x " + code +
        L" /passive /norestart MSIDISABLERMRESTART=1";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!::CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE,
                          CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &startup, &process)) {
        error = "Windows Installer could not be started."; return false;
    }
    ::CloseHandle(process.hThread);
    ::CloseHandle(process.hProcess);
    return true;
}

} // namespace society::uninstall
#endif
