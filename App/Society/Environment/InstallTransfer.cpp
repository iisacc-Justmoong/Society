#include "InstallTransfer.h"

#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>
#include <chrono>
#include <limits>
#include <utility>

InstallerTransferResult runInstallerTransfer(ii::runtime::EventLoop &loop,
    ii::network::Http &client, const InstallerTransferRequest &request) {
    if (!request.consume || request.expectedBytes == 0 ||
        request.expectedBytes > std::numeric_limits<std::size_t>::max())
        return {InstallerTransferError::startFailed, 0, "Invalid transfer configuration"};
    const auto isCancelled = [&] { return request.cancelled && request.cancelled(); };
    if (isCancelled()) return {InstallerTransferError::cancelled};

    ii::network::HttpRequest http;
    http.url = request.url;
    http.maximum_bytes = static_cast<std::size_t>(request.expectedBytes);
    http.follow_redirects = false;
    http.timeout = std::chrono::minutes(5);
    http.connect_timeout = std::chrono::seconds(30);
    http.inactivity_timeout = std::chrono::seconds(15);
    bool accepted = false, writeFailed = false, finished = false;
    std::uint64_t received = 0;
    ii::network::HttpResponse response;
    http.received_headers = [&](long status, const ii::network::HeaderFields &) {
        accepted = status == 200;
        return accepted;
    };
    http.consume = [&](std::string_view bytes) {
        if (isCancelled() || !accepted || bytes.size() > request.expectedBytes - received) return false;
        if (!request.consume(bytes)) { writeFailed = true; return false; }
        received += bytes.size();
        if (request.progress) request.progress(received, request.expectedBytes);
        return true;
    };
    const auto started = client.request(std::move(http), [&](ii::network::HttpResponse result) {
        response = std::move(result);
        finished = true;
        loop.request_stop();
    });
    if (!started) return {InstallerTransferError::startFailed, received, started.error().message};
    if (!finished) loop.run();
    if (!finished) client.cancel(); // No callback may retain references to this stack frame.
    if (isCancelled()) return {InstallerTransferError::cancelled, received};
    if (writeFailed) return {InstallerTransferError::writeFailed, received};
    if (!finished || !response.ok() || response.status != 200 || !accepted || received != request.expectedBytes)
        return {InstallerTransferError::transferFailed, received, response.error};
    return {InstallerTransferError::none, received};
}
