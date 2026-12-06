#include <iiSDKCore/Runtime/EventLoop.h>
#include <iiUpdateManager/NativeInstaller.h>

#include <cstdio>
#include <string>

// A regular non-package resource makes pkgutil reject verification. This
// exercises the installer's Core timer boundary without opening Installer.app,
// installing a product, or accessing a network service.
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    ii::runtime::EventLoop loop;
    iisacc::updates::native::Installer verifier(loop);
    bool completed = false;
    bool accepted = false;
    verifier.verify(argv[1], "congregation", "0.1.1", [&](bool valid, std::string) {
        completed = true;
        accepted = valid;
        loop.request_stop();
    });
    if (!completed) loop.run();
    if (!completed || accepted) {
        std::fputs("The installer did not safely reject the invalid package\n", stderr);
        return 1;
    }
    return 0;
}
