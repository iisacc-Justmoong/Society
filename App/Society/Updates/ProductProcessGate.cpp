#include <iiUpdateManager/ApplicationLifecycle.h>

#include <filesystem>
#include <iostream>
#include <libproc.h>
#include <sys/stat.h>
#include <unistd.h>

// A launchd-started helper must retain the product's shared execution lease
// for its entire lifetime. This small entry point runs the trusted sibling
// executable in the same process so the lease survives crashes and exec.
int main(int argc, char **argv)
{
    if (argc < 1 || !argv || !argv[0]) return 1;
    char path[PROC_PIDPATHINFO_MAXSIZE]{};
    if (::proc_pidpath(::getpid(), path, sizeof(path)) <= 0) return 1;
    std::error_code error;
    const auto executable = std::filesystem::canonical(path, error);
    if (error || !executable.is_absolute()) return 1;
    auto lease = iisacc::updates::native::protect_product_run(executable, "society");
    if (!lease) { std::cerr << "Society product update is pending or unavailable.\n"; return 1; }
    if (lease->has_value() && !iisacc::updates::native::retain_application_lease_for_exec(**lease)) return 1;
    const auto target = executable.parent_path() / (executable.filename().string() + ".real");
    struct stat info{};
    if (::lstat(target.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return 1;
    ::execv(target.c_str(), argv);
    return 1;
}
