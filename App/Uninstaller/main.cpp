#include "UninstallApplication.h"
#ifdef SOCIETY_UPDATE_WORKER
#include "Society/Updates/ManagedApplicationWorker.h"
#include <QCoreApplication>
#include <filesystem>
#include <charconv>
#include <limits>
#include <string_view>
#include <sys/types.h>
#endif

/// Pass process arguments and streams to this application's entry point.
int main(int argc, char *argv[])
{
#ifdef SOCIETY_UPDATE_WORKER
    if (argc == 4 && std::string_view(argv[1]) == "--society-update-worker") {
        const std::string_view raw(argv[3]);
        long waitPid = 0;
        const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), waitPid);
        if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() || waitPid < 0 ||
            waitPid == 1 || waitPid > std::numeric_limits<pid_t>::max()) return 1;
        QCoreApplication application(argc, argv);
        return runManagedApplicationWorker(std::filesystem::path(argv[2]), waitPid);
    }
#endif
    return runSocietyUninstaller(argc, argv);
}

