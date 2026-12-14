#include "../App/Shared/WindowsPipePeer.h"
#include "../App/Society/Account/WindowsLicensePipe.h"

#ifndef _WIN32
#error This test must be compiled with a Windows target.
#endif

// Both ends of a real local pipe must identify the other process. The same
// source can also be cross-compiled without claiming a Windows runtime test.
int main() {
    if (society::peer::pipePeerProcessId(nullptr)!=0 || !society::peer::processImagePath(0).empty()) return 1;
    // An unpackaged test process has no Store identity, so the license allowlist rejects it.
    if (!society::peer::processPackageFamilyName(0).empty()) return 1;
    if (!society::peer::processPackageFamilyName(GetCurrentProcessId()).empty()) return 1;
    if (society::peer::allowedLicensePeer(nullptr, L"iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8")) return 1;
    // SOC-4 named-pipe broker: per-user name from the token SID; Store allowlist fails closed.
    namespace lb = society::license::broker;
    const auto sid=lb::currentUserSid();
    if (sid.rfind(L"S-1-",0)!=0 || lb::currentUserPipeName()!=lb::windowsPipeName(sid) || lb::currentUserPipeName().empty()) return 5;
    if (lb::packageFamilyPending() || lb::allowedPackageFamily()!=L"iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8") return 6;
    if (lb::licensePeerAllowed(nullptr) || lb::licensePeerAllowed(INVALID_HANDLE_VALUE)) return 7;
    const auto name=std::wstring(L"\\\\.\\pipe\\society-peer-test-")+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    const auto server=CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX,PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT,
                                       1,4096,4096,0,nullptr);
    if (server==INVALID_HANDLE_VALUE) return 2;
    const auto client=CreateFileW(name.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    if (client==INVALID_HANDLE_VALUE) { CloseHandle(server); return 3; }
    const auto connected=ConnectNamedPipe(server,nullptr) || GetLastError()==ERROR_PIPE_CONNECTED;
    const auto expected=GetCurrentProcessId();
    const auto fromServer=society::peer::pipePeerProcessId(server);
    const auto fromClient=society::peer::pipePeerProcessId(client);
    const auto image=society::peer::processImagePath(expected);
    // An unpackaged peer on a real pipe is rejected by the license allowlist.
    const auto peerAllowed=lb::licensePeerAllowed(server);
    CloseHandle(client); DisconnectNamedPipe(server); CloseHandle(server);
    return connected && fromServer==expected && fromClient==expected && !image.empty() && !peerAllowed ? 0 : 4;
}
