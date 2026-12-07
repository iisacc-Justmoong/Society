#include "Society/Environment/InstallTransfer.h"

#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

// The fixture URL is supplied by the test runner and never names a product
// service. No file, GUI, operating-system installer, or installed app is used.
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const std::string mode = argv[2];
    const std::string payload = "Society installer fixture";
    std::string written;
    std::uint64_t progress = 0;
    InstallerTransferRequest request;
    request.url = argv[1];
    request.expectedBytes = mode == "oversize" ? 4 : payload.size();
    request.cancelled = [&] { return mode == "cancelled" || (mode == "cancel-after-data" && !written.empty()); };
    request.consume = [&](std::string_view bytes) {
        if (mode == "write-error") return false;
        written.append(bytes);
        return true;
    };
    request.progress = [&](std::uint64_t received, std::uint64_t) { progress = received; };
    ii::runtime::EventLoop loop;
    ii::network::Http client(loop);
    if (mode == "start-error") {
        // Occupy the injected client without running its loop or contacting
        // the server. Admission failure must expose a useful diagnostic.
        ii::network::HttpRequest held;
        held.url = request.url;
        if (!client.request(std::move(held), [](ii::network::HttpResponse) {})) return 3;
    }
    const auto result = runInstallerTransfer(loop, client, request);
    if (mode == "start-error") client.cancel();
    const bool valid = mode == "success" ? result.error == InstallerTransferError::none && written == payload && progress == payload.size()
        : mode == "cancelled" ? result.error == InstallerTransferError::cancelled && written.empty()
        : mode == "cancel-after-data" ? result.error == InstallerTransferError::cancelled && !written.empty() && written.size() <= payload.size()
        : mode == "start-error" ? result.error == InstallerTransferError::startFailed && !result.detail.empty() && written.empty()
        : mode == "write-error" ? result.error == InstallerTransferError::writeFailed && written.empty()
        : mode == "redirect" || mode == "error" ? result.error == InstallerTransferError::transferFailed && written.empty()
        : result.error == InstallerTransferError::transferFailed && written.size() <= request.expectedBytes;
    if (!valid) {
        std::fprintf(stderr, "unexpected %s result: error=%d, received=%llu, written=%zu, detail=%s\n",
            mode.c_str(), static_cast<int>(result.error), static_cast<unsigned long long>(result.receivedBytes),
            written.size(), result.detail.c_str());
        return 1;
    }
    return 0;
}
