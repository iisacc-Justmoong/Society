"""Check the network and app-image implementations Society actually binds.

The executable is inspected as data: no application, installer, or network
service is started. macOS uses two-level symbol namespaces, so an undefined
HTTP symbol bound to another SDK's dylib is a different implementation from
the selected static iiNetwork package even when the symbol names match.
"""

import subprocess
import sys


def main() -> int:
    """Reject missing HTTP symbols and bindings to an unrelated dylib."""
    if len(sys.argv) != 2:
        print("usage: verify_macos_network_binding.py <Society executable>", file=sys.stderr)
        return 2
    symbols = subprocess.run(["/usr/bin/nm", "-m", sys.argv[1]], check=True, capture_output=True)
    demangled = subprocess.run(["/usr/bin/c++filt"], input=symbols.stdout, check=True, capture_output=True, text=False)
    lines = demangled.stdout.decode("utf-8", errors="replace").splitlines()
    for name in ("ii::network::Http::Http(ii::runtime::EventLoop&)", "ii::network::Http::request("):
        matches = [line for line in lines if name in line]
        if not matches or any("(undefined)" in line for line in matches):
            print(f"Society does not bind {name} to its selected iiNetwork implementation:", file=sys.stderr)
            print("\n".join(matches) if matches else "symbol missing", file=sys.stderr)
            return 1
    for name in ("iisacc::updates::native::restore_application(",
                 "iisacc::updates::native::verify_mac_bundle_trust("):
        matches = [line for line in lines if name in line]
        if not matches or any("(undefined)" in line for line in matches):
            print(f"Society does not bind {name} to its selected iiUpdateManager implementation:", file=sys.stderr)
            print("\n".join(matches) if matches else "symbol missing", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
