#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    std::array<wchar_t, 32768> path{};
    const auto size = GetEnvironmentVariableW(L"SOCIETY_NATIVE_OPEN_TEST_MARKER", path.data(),
                                               static_cast<DWORD>(path.size()));
    if (!size || size >= path.size()) return 2;
    const auto file = CreateFileW(path.data(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 3;
    DWORD written = 0;
    const auto ok = WriteFile(file, "opened", 6, &written, nullptr);
    CloseHandle(file);
    return ok && written == 6 ? 0 : 4;
}
