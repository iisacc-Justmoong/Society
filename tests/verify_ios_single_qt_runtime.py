"""Reject embedded iOS frameworks that contain another Qt Core runtime.

The iOS Qt distribution is static. Putting it into a dynamic framework creates
private thread-local Qt state that is incompatible with objects made by the
application's copy. Only inspect an already built bundle; never launch it.
"""

import subprocess
import sys
from pathlib import Path


def verify(bundle):
    frameworks = bundle / "Frameworks"
    if not frameworks.is_dir():
        raise ValueError("iOS framework directory is missing")
    offenders = []
    for framework in sorted(frameworks.glob("*.framework")):
        binary = framework / framework.stem
        if not binary.is_file():
            raise ValueError(f"Framework binary is missing: {framework.name}")
        result = subprocess.run(["nm", "-m", str(binary)], check=True,
                                capture_output=True, text=True, timeout=90)
        if any("__ZN7QThread13currentThreadEv" in line and "undefined" not in line
               for line in result.stdout.splitlines()):
            offenders.append(framework.name)
    if offenders:
        raise ValueError("Embedded frameworks contain a separate Qt Core runtime: " + ", ".join(offenders))


if __name__ == "__main__":
    try:
        if len(sys.argv) != 2:
            raise ValueError("usage: verify_ios_single_qt_runtime.py APP_BUNDLE")
        verify(Path(sys.argv[1]))
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
    print("Verified that embedded iOS frameworks do not contain a separate Qt Core runtime")
