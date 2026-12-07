#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>

#include <chrono>
#include <cstdio>
#include <thread>
#include <utility>

// Reproduce the production install request, including the worker thread and
// transfer policy. The loop is deliberately never run: admission and
// cancellation exercise the Core/iiNetwork boundary without network access.
static bool admitInstallRequest() {
    ii::runtime::EventLoop loop;
    ii::network::Http client(loop);
    ii::network::HttpRequest request;
    request.url = "https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.1.1/iisacc-Dreamscapes-Beta-0.1.1-20261124.pkg";
    request.maximum_bytes = 47629527;
    request.follow_redirects = false;
    request.timeout = std::chrono::minutes(5);
    request.connect_timeout = std::chrono::seconds(30);
    request.inactivity_timeout = std::chrono::seconds(15);
    request.received_headers = [](long status, const ii::network::HeaderFields &) { return status == 200; };
    request.consume = [](std::string_view) { return true; };
    auto admitted = client.request(std::move(request), [](ii::network::HttpResponse) {});
    if (!admitted || !client.busy()) {
        std::fprintf(stderr, "iiNetwork could not admit the install request: %s\n",
                     admitted ? "request was not retained" : admitted.error().message.c_str());
        return false;
    }
    client.cancel();
    if (client.busy()) {
        std::fputs("iiNetwork could not cancel an in-memory request\n", stderr);
        return false;
    }
    return true;
}

int main() {
    bool admitted = false;
    std::thread worker([&] { admitted = admitInstallRequest(); });
    worker.join();
    return admitted ? 0 : 1;
}
