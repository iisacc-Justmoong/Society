#include <iiSDKCore/Runtime/EventLoop.h>
#include <iiUpdateManager/NativeInstaller.h>

#include <cstdio>
#include <string>
#include <utility>

// With one argument a non-package fixture must be rejected. With a package,
// product and version, this same headless verifier can assess a release without
// opening Installer.app, installing a product, or accessing an account session.
int main(int argc, char **argv) {
    if (argc != 2 && argc != 4) return 2;
    ii::runtime::EventLoop loop;
    iisacc::updates::native::Installer verifier(loop);
    bool completed = false;
    bool accepted = false;
    std::string detail;
    verifier.verify(argv[1], argc == 4 ? argv[2] : "congregation", argc == 4 ? argv[3] : "0.1.1", [&](bool valid, std::string message) {
        completed = true;
        accepted = valid;
        detail = std::move(message);
        loop.request_stop();
    });
    if (!completed) loop.run();
    if (!completed || accepted != (argc == 4)) {
        std::fprintf(stderr, "Unexpected installer verification result: %s\n", detail.c_str());
        return 1;
    }
    return 0;
}
