"""Check the visible SQLite allocator definitions in an iOS executable.

Each SQLite amalgamation has private allocator state. If a linker resolves
public calls from one copy and private helpers from another, opening a query
can call an uninitialized allocator. The executable must expose exactly one
allocator definition to this check; a stripped symbol table is inconclusive.
Embedded frameworks and implementations with different symbol names are not
covered. This check only reads the built bundle.
"""

import plistlib
import subprocess
import sys
from pathlib import Path


def verify(bundle):
    """Read one bundle and fail if its SQLite allocator evidence is ambiguous."""
    info = plistlib.loads((bundle / "Info.plist").read_bytes())
    executable = info.get("CFBundleExecutable")
    if not isinstance(executable, str) or not executable or Path(executable).name != executable:
        raise ValueError("The iOS bundle has no valid executable name")
    binary = bundle / executable
    if not binary.is_file():
        raise ValueError("The iOS bundle executable is missing")
    result = subprocess.run(["nm", "-m", str(binary)], check=True,
                            capture_output=True, text=True, timeout=90)
    allocators = [line for line in result.stdout.splitlines()
                  if line.split() and line.split()[-1] == "_sqlite3Malloc"
                  and "undefined" not in line]
    if not allocators:
        raise ValueError("SQLite allocator definition is not visible; the symbol table may be stripped or SQLite may be external")
    if len(allocators) > 1:
        raise ValueError(f"The iOS executable contains {len(allocators)} SQLite cores")


if __name__ == "__main__":
    try:
        if len(sys.argv) != 2:
            raise ValueError("usage: verify_ios_single_sqlite_runtime.py APP_BUNDLE")
        verify(Path(sys.argv[1]))
    except (ValueError, OSError, subprocess.SubprocessError, plistlib.InvalidFileException) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
    print("Observed one SQLite allocator definition in the iOS executable")
