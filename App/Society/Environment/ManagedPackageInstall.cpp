#include "ManagedPackageInstall.h"

#include <iiSDKCore/Process/Process.h>
#include <algorithm>
#include <filesystem>
#include <string_view>
#include <utility>

namespace {
// The only shell is Apple's administrator-authorization bridge. All variable
// values arrive as separate argv entries and are quoted by AppleScript; the
// root operation runs fixed system tools and installs only the bytes whose
// size and SHA-256 the application already verified. The root-only copy closes
// the verification-to-authorization replacement window for the user cache.
constexpr std::string_view script = R"APPLESCRIPT(on run argv
    if (count of argv) is not 5 then error "Invalid installation request"
    set sourceArg to quoted form of (item 1 of argv)
    set hashArg to quoted form of (item 2 of argv)
    set sizeArg to quoted form of (item 3 of argv)
    set systemArg to quoted form of (item 4 of argv)
    set userArg to quoted form of (item 5 of argv)
    set commandText to "set -eu; umask 077; src=" & sourceArg & "; expected=" & hashArg & "; expected_size=" & sizeArg & "; system_target=" & systemArg & "; user_target=" & userArg
    set commandText to commandText & "; absent_targets() { [ ! -e \"$system_target\" ] && [ ! -L \"$system_target\" ] && [ ! -e \"$user_target\" ] && [ ! -L \"$user_target\" ]; }; absent_targets; temp=$(/usr/bin/mktemp -d /private/tmp/com.iisacc.society.XXXXXXXX); trap '/bin/rm -f \"$temp/package.pkg\"; /bin/rmdir \"$temp\" 2>/dev/null || true' EXIT; blocks=$(((expected_size + 1048575) / 1048576)); /bin/dd if=\"$src\" of=\"$temp/package.pkg\" bs=1048576 count=\"$blocks\" 2>/dev/null; [ \"$(/usr/bin/stat -f %z \"$temp/package.pkg\")\" = \"$expected_size\" ]; checksum=$(/usr/bin/shasum -a 256 \"$temp/package.pkg\"); [ \"${checksum%% *}\" = \"$expected\" ]; absent_targets; /usr/sbin/installer -pkg \"$temp/package.pkg\" -target /"
    try
        do shell script commandText with administrator privileges with prompt "Society needs administrator permission to install the selected iisacc app."
    on error errorMessage number errorNumber
        if errorNumber is -128 then return "SOCIETY_INSTALL_CANCELLED"
        error "Society could not complete package installation." number errorNumber
    end try
    return "SOCIETY_INSTALL_SUCCEEDED"
end run)APPLESCRIPT";

bool absolutePath(const std::string &value, std::string_view suffix) {
    return !value.empty() && value.size() <= 32768 && value.find('\0') == std::string::npos &&
        std::filesystem::path(value).is_absolute() && std::filesystem::path(value).extension().string() == suffix &&
        std::filesystem::path(value).lexically_normal().string() == value;
}

bool expectedTargets(const ManagedPackageRequest &request) {
    const std::filesystem::path system(request.systemTarget), user(request.userTarget);
    return system.parent_path() == std::filesystem::path("/Applications") &&
        user.parent_path().filename() == std::filesystem::path("Applications") &&
        system != user && system.filename() == user.filename();
}

std::string trimLineEndings(std::string value) {
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) value.pop_back();
    return value;
}
}

ManagedPackageResult runManagedPackageInstall(const ManagedPackageRequest &request,
    const std::function<ManagedPackageProcessResult(const ManagedPackageInvocation &)> &execute) {
    constexpr std::uint64_t maxSize = 1024ull * 1024 * 1024;
    const bool validHash = request.sha256.size() == 64 &&
        std::all_of(request.sha256.begin(), request.sha256.end(), [](unsigned char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        });
    if (!execute || !absolutePath(request.packagePath, ".pkg") || !absolutePath(request.systemTarget, ".app") ||
        !absolutePath(request.userTarget, ".app") || !expectedTargets(request) || !validHash || !request.size || request.size > maxSize)
        return {};
    ManagedPackageInvocation invocation{"/usr/bin/osascript", {"-e", std::string(script), "--", request.packagePath,
        request.sha256, std::to_string(request.size), request.systemTarget, request.userTarget}};
    const auto result = execute(invocation);
    if (!result.started || !result.exited || result.exitCode != 0) return {};
    const auto marker = trimLineEndings(result.output);
    if (marker == "SOCIETY_INSTALL_SUCCEEDED") return {ManagedPackageStatus::installed};
    if (marker == "SOCIETY_INSTALL_CANCELLED") return {ManagedPackageStatus::cancelled};
    return {};
}

ManagedPackageProcessResult executeManagedPackageProcess(const ManagedPackageInvocation &invocation) {
    if (invocation.executable != "/usr/bin/osascript" || invocation.arguments.size() != 8 ||
        invocation.arguments[0] != "-e" || invocation.arguments[1] != script || invocation.arguments[2] != "--") return {};
    ii::process::Launch launch;
    launch.arguments.reserve(invocation.arguments.size() + 1);
    launch.arguments.push_back(invocation.executable);
    launch.arguments.insert(launch.arguments.end(), invocation.arguments.begin(), invocation.arguments.end());
    launch.inherit_environment = false;
    launch.environment.emplace("PATH", "/usr/bin:/bin:/usr/sbin:/sbin");
    launch.input = ii::process::Input::closed;
    launch.error = ii::process::ErrorOutput::merge_output;
    auto process = ii::process::Process::start(launch);
    if (!process) return {};
    ii::process::CommunicationOptions options;
    options.output_limit = 16 * 1024;
    options.error_limit = 16 * 1024;
    auto result = process->communicate({}, options);
    if (!result || result->output_truncated || result->error_truncated) return {true};
    const auto &bytes = result->output;
    std::string output;
    if (!bytes.empty()) output.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
    return {true, result->exit.reason == ii::process::ExitReason::exited,
        static_cast<int>(result->exit.code), std::move(output)};
}
