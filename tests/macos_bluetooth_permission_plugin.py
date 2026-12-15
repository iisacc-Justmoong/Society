#!/usr/bin/env python3
"""Verify the macOS discovery executables carry Qt's Bluetooth permission plugin.

The check only inspects executable symbols; it does not start the daemon or ask
macOS for Bluetooth access. The Qt static-plugin metadata probe is separate.
"""

import argparse
import subprocess
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executables", nargs="+", type=Path)
    args = parser.parse_args()
    failed = False
    for executable in args.executables:
        try:
            result = subprocess.run(
                ["/usr/bin/nm", "-g", str(executable)],
                check=True,
                capture_output=True,
                text=True,
            )
        except (OSError, subprocess.CalledProcessError) as error:
            print(f"Unable to inspect {executable}: {error}", file=sys.stderr)
            failed = True
            continue
        if "QDarwinBluetoothPermissionPlugin" not in result.stdout:
            print(f"Missing Bluetooth permission plugin: {executable}", file=sys.stderr)
            failed = True
        else:
            print(f"Bluetooth permission plugin present: {executable}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
