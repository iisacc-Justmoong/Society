#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// All values are owned by the caller. Package bytes must already have passed
// the catalogue, signer and platform-policy checks before this request is made.
// Both target paths are checked again by the privileged operation so an
// existing system or user installation is not intentionally replaced.
struct ManagedPackageRequest final {
    std::string packagePath;
    std::string sha256;
    std::uint64_t size = 0;
    std::string systemTarget;
    std::string userTarget;
};

// An argv vector, not a command line. The executor owns process creation and
// must not retain this invocation after returning. No credentials are supplied.
struct ManagedPackageInvocation final {
    std::string executable;
    std::vector<std::string> arguments;
};

// Result of a caller-supplied process executor. A normal zero exit alone is
// insufficient: the authorization bridge must also return its exact marker.
struct ManagedPackageProcessResult final {
    bool started = false;
    bool exited = false;
    int exitCode = 0;
    std::string output;
};

enum class ManagedPackageStatus { installed, cancelled, failed };

// "installed" means the package engine completed successfully; the host must
// still observe the expected app before presenting installation as complete.
struct ManagedPackageResult final {
    ManagedPackageStatus status = ManagedPackageStatus::failed;
};

// Validate the bounded request and submit one fixed macOS authorization script
// through the supplied executor. Input values remain separate argv entries and
// are shell-quoted by AppleScript. The privileged command copies the package
// to a root-only temporary directory, checks its exact size and digest, checks
// both targets again, then runs the system package engine without its GUI.
// The executor is called synchronously and no callbacks are retained. This
// function is platform-neutral and performs no I/O itself.
[[nodiscard]] ManagedPackageResult runManagedPackageInstall(const ManagedPackageRequest &request,
    const std::function<ManagedPackageProcessResult(const ManagedPackageInvocation &)> &execute);

// Execute the fixed argv through iiSDKCore. The caller owns the worker thread;
// this function waits for authorization and package completion and does not
// claim cancellation once the privileged operation has started. It never reads
// credentials and returns bounded process output for marker interpretation.
[[nodiscard]] ManagedPackageProcessResult executeManagedPackageProcess(const ManagedPackageInvocation &invocation);
