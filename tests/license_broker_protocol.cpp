#include "../App/Society/Account/LicenseBrokerProtocol.h"
#include <cstdio>
#include <string>

// SOC-4 shared broker protocol: the Unix socket and the Windows named pipe use
// the same framing, operation set and limits. Plain C++ so mingw can build it.
namespace {
int failures = 0;
void check(bool ok, const char *what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}
std::string frame(const std::string &json) { return society::license::broker::frameHeader(std::uint32_t(json.size())) + json; }
society::license::broker::FrameState inspect(const std::string &bytes, std::uint32_t &n) {
    return society::license::broker::inspectFrame(reinterpret_cast<const unsigned char *>(bytes.data()), bytes.size(), n);
}
}

int main() {
    using namespace society::license::broker;
    using society::license::WindowsStorePackageFamilyName;
    std::uint32_t n = 0;
    const auto ok = frame(R"({"operation":"license-subscribe"})");
    check(inspect(ok, n) == FrameState::Ready && n == ok.size() - 4, "complete frame is ready");
    check(inspect(ok.substr(0, 3), n) == FrameState::Incomplete, "short header waits");
    check(inspect(ok.substr(0, ok.size() - 1), n) == FrameState::Incomplete, "partial body waits");
    check(inspect(ok + "x", n) == FrameState::Invalid, "trailing bytes are rejected");
    check(inspect(std::string(4, '\0'), n) == FrameState::Invalid, "empty frame is rejected");
    check(inspect(frameHeader(MaxFrameBytes + 1), n) == FrameState::Invalid, "oversized frame is rejected");
    check(inspect(frameHeader(MaxFrameBytes), n) == FrameState::Incomplete && n == MaxFrameBytes, "max frame waits for body");
    const auto big = frameHeader(0x01020304);
    check(big.size() == 4 && big[0] == 1 && big[1] == 2 && big[2] == 3 && big[3] == 4, "big-endian header");

    for (const char *op : {"", "local-license-v2", "update", "license-reverify", "license-subscribe", "container-recover-v1", "container-select-v1", "container-local-v1"})
        check(knownOperation(op), op);
    check(!knownOperation("license-revoke") && !knownOperation("LOCAL-LICENSE-V2"), "unknown operation rejected");
    check(usesVerification("license-reverify", false) && usesVerification("license-subscribe", false), "reverify/subscribe use verification");
    check(usesVerification("local-license-v2", true) && !usesVerification("local-license-v2", false), "v2 needs client info");
    check(!usesVerification("", true) && !usesVerification("update", true), "legacy and update stay legacy");
    check(MaxConnections == 16 && FallbackMilliseconds == 750 && AbortMilliseconds == 10000, "shared limits");

    check(windowsPipeName(L"S-1-5-21-100-200-300-1001") == L"iisacc-society-ipc-v1-S-1-5-21-100-200-300-1001-broker", "pipe name");
    check(windowsPipeName(L"").empty() && windowsPipeName(L"S-1").empty(), "short SID rejected");
    check(windowsPipeName(L"S-1-5\\..\\x").empty() && windowsPipeName(L"X-1-5-21").empty(), "malformed SID rejected");
    check(std::string(WindowsStorePackageFamilyName) == "iisacc.com.iisaccDreamscapes_y6p2zgw9ndvp8", "verified Dreamscapes Store family");
    check(widen("abc") == L"abc", "ascii widen");
    if (!failures) std::puts("license broker protocol: ok");
    return failures ? 1 : 0;
}
