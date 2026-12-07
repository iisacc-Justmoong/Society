#include "Society/Environment/ManagedPackageInstall.h"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
void check(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}
}

int main(int argc, char **argv) {
    ManagedPackageRequest request{
        "/private/tmp/a space ' ; $(touch unwanted).pkg", std::string(64, 'a'), 12345,
        "/Applications/Example.app", "/Users/example/Applications/Example.app"};
    ManagedPackageInvocation observed;
    int calls = 0;
    const auto execute = [&](const ManagedPackageInvocation &invocation) {
        ++calls;
        observed = invocation;
        return ManagedPackageProcessResult{true, true, 0, "SOCIETY_INSTALL_SUCCEEDED\n"};
    };
    if (argc == 2 && std::string(argv[1]) == "--script") {
        (void)runManagedPackageInstall(request, execute);
        std::cout << observed.arguments.at(1);
        return 0;
    }
    const auto success = runManagedPackageInstall(request, execute);
    check(success.status == ManagedPackageStatus::installed && calls == 1, "successful process completion is reported");
    check(observed.executable == "/usr/bin/osascript" && observed.arguments.size() == 8, "the fixed macOS authorization program is used");
    check(observed.arguments[0] == "-e" && observed.arguments[2] == "--", "script and data use separate process arguments");
    check(observed.arguments[3] == request.packagePath && observed.arguments[4] == request.sha256 &&
          observed.arguments[5] == "12345" && observed.arguments[6] == request.systemTarget && observed.arguments[7] == request.userTarget,
          "untrusted paths and catalogue values remain separate arguments");
    check(observed.arguments[1].find(request.packagePath) == std::string::npos, "package names are never inserted into executable script text");
    check(observed.arguments[1].find("quoted form of") != std::string::npos, "AppleScript quotes arguments before shell use");
    check(observed.arguments[1].find("/usr/sbin/installer") != std::string::npos &&
          observed.arguments[1].find("/usr/bin/shasum") != std::string::npos,
          "the root-side operation rechecks bytes and uses the fixed system installer");
    const auto cancelled = runManagedPackageInstall(request, [](const auto &) {
        return ManagedPackageProcessResult{true, true, 0, "SOCIETY_INSTALL_CANCELLED\n"};
    });
    check(cancelled.status == ManagedPackageStatus::cancelled, "declined authorization is cancellation");
    for (const auto &result : {ManagedPackageProcessResult{false, false, 0, ""},
                               ManagedPackageProcessResult{true, false, 0, "SOCIETY_INSTALL_SUCCEEDED\n"},
                               ManagedPackageProcessResult{true, true, 1, "SOCIETY_INSTALL_SUCCEEDED\n"},
                               ManagedPackageProcessResult{true, true, 0, "unexpected output"}}) {
        check(runManagedPackageInstall(request, [&](const auto &) { return result; }).status == ManagedPackageStatus::failed,
              "an unstarted, abnormal or ambiguous process cannot report installation success");
    }
    for (const auto &bad : {ManagedPackageRequest{"relative.pkg", std::string(64, 'a'), 1, request.systemTarget, request.userTarget},
                            ManagedPackageRequest{request.packagePath, "bad-hash", 1, request.systemTarget, request.userTarget},
                            ManagedPackageRequest{request.packagePath, std::string(64, 'a'), 0, request.systemTarget, request.userTarget},
                            ManagedPackageRequest{request.packagePath, std::string(64, 'a'), 1, "relative.app", request.userTarget},
                            ManagedPackageRequest{request.packagePath, std::string(64, 'a'), 1, "/tmp/Example.app", request.userTarget},
                            ManagedPackageRequest{request.packagePath, std::string(64, 'a'), 1, request.systemTarget, "/Users/example/Downloads/Example.app"},
                            ManagedPackageRequest{request.packagePath, std::string(64, 'a'), 1, request.systemTarget, "/Users/example/Applications/Other.app"}}) {
        calls = 0;
        check(runManagedPackageInstall(bad, execute).status == ManagedPackageStatus::failed && calls == 0,
              "invalid arguments cannot start the privileged operation");
    }
}
