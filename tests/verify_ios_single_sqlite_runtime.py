"""Check the visible SQLite runtime and bindings in an iOS process bundle.

Each SQLite amalgamation has private allocator state. If a linker resolves
public calls from one copy and private helpers from another, opening a query
can call an uninitialized allocator. The executable must expose exactly one
allocator definition across the executable and embedded frameworks; a stripped
symbol table is inconclusive. An embedded SQLite framework must also be the
binding target for every visible SQLite import in those images. With a static
executable provider, any external SQLite import indicates another runtime.
Separate app extensions and implementations with different symbol names are not
covered.
This check only reads the built bundle.
"""

import plistlib
import re
import subprocess
import sys
from pathlib import Path


def verify(bundle):
    """Reject duplicate, hidden or inconsistently bound visible SQLite cores."""
    info = plistlib.loads((bundle / "Info.plist").read_bytes())
    executable = info.get("CFBundleExecutable")
    if not isinstance(executable, str) or not executable or Path(executable).name != executable:
        raise ValueError("The iOS bundle has no valid executable name")
    binary = bundle / executable
    if not binary.is_file():
        raise ValueError("The iOS bundle executable is missing")
    images = [binary]
    frameworks = bundle / "Frameworks"
    if frameworks.is_dir():
        for framework in sorted(frameworks.glob("*.framework")):
            framework_binary = framework / framework.stem
            if not framework_binary.is_file():
                raise ValueError(f"Framework binary is missing: {framework.name}")
            images.append(framework_binary)
        images.extend(sorted(path for path in frameworks.glob("*.dylib") if path.is_file()))

    observations = {}
    for image in images:
        result = subprocess.run(["nm", "-m", str(image)], check=True,
                                capture_output=True, text=True, timeout=90)
        observations[image] = result.stdout.splitlines()
    allocators = [(image, line) for image, lines in observations.items() for line in lines
                  if line.split() and line.split()[-1] == "_sqlite3Malloc"
                  and "undefined" not in line]
    if not allocators:
        raise ValueError("SQLite allocator definition is not visible; the symbol table may be stripped or SQLite may be external")
    if len(allocators) > 1:
        raise ValueError(f"The iOS process images contain {len(allocators)} SQLite cores")
    provider = allocators[0][0]
    open_definition = re.compile(r"(?:^|\s)_sqlite3_open_v2(?:\s|$)")
    for image, lines in observations.items():
        if image != provider and any(open_definition.search(line) and "undefined" not in line for line in lines):
            raise ValueError(f"A separate SQLite definition is present in {image.name}")

    # The shared framework's Mach-O install name is the binding authority;
    # system SQLite and another framework are not equivalent. A static main
    # cannot safely account for an external import from a second runtime.
    library_name = provider.parent.stem if provider.parent.suffix == ".framework" else provider.stem
    imports = 0
    for image, lines in observations.items():
        for line in lines:
            if "undefined" not in line or not re.search(r"\b_sqlite3_[A-Za-z0-9_]+\b", line):
                continue
            imports += 1
            if provider == binary:
                raise ValueError(f"External SQLite import in {image.name} accompanies a static runtime")
            if f"(from {library_name})" not in line:
                raise ValueError(f"SQLite import in {image.name} does not bind to {library_name}")
    if provider != binary and not imports:
        raise ValueError("No SQLite imports to the shared runtime are visible")


if __name__ == "__main__":
    try:
        if len(sys.argv) != 2:
            raise ValueError("usage: verify_ios_single_sqlite_runtime.py APP_BUNDLE")
        verify(Path(sys.argv[1]))
    except (ValueError, OSError, subprocess.SubprocessError, plistlib.InvalidFileException) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
    print("Verified one visible SQLite runtime across iOS process images")
