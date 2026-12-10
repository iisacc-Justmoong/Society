#pragma once

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <string>
#include <string_view>

namespace society::peer {

// The kernel supplies the other endpoint's process ID. Select the client or
// server query from the actual pipe end rather than trusting a protocol field.
[[nodiscard]] inline DWORD pipePeerProcessId(HANDLE pipe) {
    DWORD flags=0; ULONG pid=0;
    if (!pipe || pipe==INVALID_HANDLE_VALUE || !GetNamedPipeInfo(pipe,&flags,nullptr,nullptr,nullptr)) return 0;
    const auto ok=(flags&PIPE_SERVER_END) ? GetNamedPipeClientProcessId(pipe,&pid) : GetNamedPipeServerProcessId(pipe,&pid);
    return ok ? DWORD(pid) : 0;
}

// Query the executable path of the identified process. Failure remains an
// empty result, so callers cannot silently trust an inaccessible process.
[[nodiscard]] inline std::wstring processImagePath(DWORD pid) {
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return {};
    std::wstring path(32768,L'\0'); DWORD length=DWORD(path.size());
    const auto ok=QueryFullProcessImageNameW(process,0,path.data(),&length);
    CloseHandle(process);
    if (!ok || !length) return {};
    path.resize(length);
    return path;
}

// Package family name of the identified process (MSIX/Store identity). Empty for
// unpackaged or inaccessible processes. Resolved at run time so the header keeps
// its Vista baseline; GetPackageFamilyName exists from Windows 8.
[[nodiscard]] inline std::wstring processPackageFamilyName(DWORD pid) {
    using Query = LONG (WINAPI *)(HANDLE, UINT32 *, PWSTR);
    static const auto query = reinterpret_cast<Query>(reinterpret_cast<void *>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetPackageFamilyName")));
    if (!query || !pid) return {};
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return {};
    UINT32 length=0; std::wstring name;
    if (query(process,&length,nullptr)==ERROR_INSUFFICIENT_BUFFER && length>1 && length<=256) {
        name.resize(length);
        if (query(process,&length,name.data())==ERROR_SUCCESS && length>0) name.resize(length-1);
        else name.clear();
    }
    CloseHandle(process);
    return name;
}

// SOC-4 license pipe allowlist: only the single configured Store package family
// (society::license::WindowsStorePackageFamilyName) may talk to the broker.
[[nodiscard]] inline bool allowedLicensePeer(HANDLE pipe, std::wstring_view allowedFamily) {
    if (allowedFamily.empty()) return false;
    const auto family=processPackageFamilyName(pipePeerProcessId(pipe));
    return !family.empty() && CompareStringOrdinal(family.c_str(),int(family.size()),allowedFamily.data(),int(allowedFamily.size()),TRUE)==CSTR_EQUAL;
}

}
#endif
