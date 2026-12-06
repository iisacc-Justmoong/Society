#include <iiNetwork/Http.h>
#include <iiSDKCore/Runtime/EventLoop.h>

#include <chrono>
#include <cstdio>
#include <utility>

// Admission and cancellation use Core task tokens across iiNetwork's binary
// boundary. The loop is deliberately never run, so this test cannot start the
// transfer or contact the address; it only exercises the in-memory reactor.
int main() {
    ii::runtime::EventLoop loop;
    ii::network::Http client(loop);
    ii::network::HttpRequest request;
    request.url = "http://127.0.0.1/";
    request.proxy.type = ii::network::ProxyType::disabled;
    request.initial_response_timeout = std::chrono::seconds(5);
    auto admitted = client.request(std::move(request), [](ii::network::HttpResponse) {});
    if (!admitted || !client.busy()) {
        std::fputs("iiNetwork could not admit an in-memory request\n", stderr);
        return 1;
    }
    client.cancel();
    if (client.busy()) {
        std::fputs("iiNetwork could not cancel an in-memory request\n", stderr);
        return 1;
    }
    return 0;
}
