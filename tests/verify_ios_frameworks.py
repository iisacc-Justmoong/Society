"""Verify an iOS bundle's reachable @rpath dependencies without launching it."""

from pathlib import Path
import argparse
import plistlib
import re
import subprocess
import sys


def _otool(binary, option):
    """Read load commands from the supplied Mach-O; do not mutate the bundle."""
    return subprocess.run(["otool", option, str(binary)], check=True,
                          capture_output=True, text=True, timeout=30).stdout


def dependencies(binary):
    """Return dynamic library names recorded by the platform linker."""
    lines = _otool(binary, "-L").splitlines()[1:]
    return [line.strip().split(" (compatibility version", 1)[0]
            for line in lines if line.strip()]


def rpaths(binary):
    """Return LC_RPATH values, preserving Xcode's executable-relative paths."""
    lines = _otool(binary, "-l").splitlines()
    result = []
    for index, line in enumerate(lines):
        if line.strip() != "cmd LC_RPATH":
            continue
        for candidate in lines[index + 1:index + 5]:
            candidate = candidate.strip()
            if candidate.startswith("path ") and " (offset " in candidate:
                result.append(candidate[5:].split(" (offset ", 1)[0])
                break
    return result


def _executable(bundle):
    """Resolve a bundle executable without following a path outside the bundle."""
    with (bundle / "Info.plist").open("rb") as source:
        name = plistlib.load(source).get("CFBundleExecutable")
    if not isinstance(name, str) or not name or Path(name).name != name:
        raise ValueError(f"Invalid executable name in {bundle}")
    executable = bundle / name
    if not executable.is_file() or not executable.resolve().is_relative_to(bundle.resolve()):
        raise ValueError(f"Missing or redirected executable in {bundle}")
    return executable


def inspect(bundle, read_dependencies=dependencies, read_rpaths=rpaths):
    """Return missing runtime dependencies for the app and its extensions.

    The caller supplies the bundle; tests may inject deterministic readers.
    Only files reachable from executable load commands are inspected. A
    framework symlink escaping the bundle is rejected rather than trusted.
    """
    bundle = Path(bundle)
    errors = []
    main = _executable(bundle)
    framework_root = bundle / "Frameworks"
    if "@executable_path/Frameworks" not in read_rpaths(main):
        errors.append("Application has no @executable_path/Frameworks runpath")
    identifiers = {}
    if framework_root.is_dir():
        for framework in sorted(framework_root.glob("*.framework")):
            if not framework.resolve().is_relative_to(framework_root.resolve()):
                errors.append(f"Redirected framework: {framework.name}")
                continue
            try:
                with (framework / "Info.plist").open("rb") as source:
                    info = plistlib.load(source)
                identifier = info.get("CFBundleIdentifier")
                if not isinstance(identifier, str) or not re.fullmatch(r"[A-Za-z0-9.-]+", identifier):
                    errors.append(f"Missing or invalid framework identifier: {framework.name}")
                elif identifier.lower() in identifiers:
                    errors.append(f"Duplicate framework identifier: {identifier}")
                else:
                    identifiers[identifier.lower()] = framework.name
                if info.get("CFBundlePackageType") != "FMWK":
                    errors.append(f"Invalid framework package type: {framework.name}")
                _executable(framework)
            except (OSError, ValueError, plistlib.InvalidFileException) as error:
                errors.append(f"Invalid framework {framework.name}: {error}")
    roots = [main]
    cached_dependencies = {}
    plugins = bundle / "PlugIns"
    if plugins.is_dir():
        for extension in sorted(plugins.glob("*.appex")):
            executable = _executable(extension)
            direct = read_dependencies(executable)
            cached_dependencies[executable.resolve()] = direct
            paths = read_rpaths(executable)
            if (any(name.startswith("@rpath/") for name in direct) and
                    not {"@executable_path/../../Frameworks", "@loader_path/../../Frameworks"}.intersection(paths)):
                errors.append(f"Extension has no shared-framework runpath: {extension.name}")
            roots.append(executable)
    seen = set()
    pending = list(roots)
    while pending:
        binary = pending.pop()
        canonical = binary.resolve()
        if canonical in seen:
            continue
        seen.add(canonical)
        direct = cached_dependencies.get(canonical)
        if direct is None:
            direct = read_dependencies(binary)
        for name in direct:
            if not name.startswith("@rpath/"):
                continue
            relative = Path(name[len("@rpath/"):])
            if relative.is_absolute() or not relative.parts or ".." in relative.parts:
                errors.append(f"Unsafe runtime dependency: {name}")
                continue
            resolved = framework_root / relative
            if (not resolved.is_file() or
                    not resolved.resolve().is_relative_to(framework_root.resolve())):
                errors.append(f"Missing or redirected runtime dependency: {name}")
                continue
            pending.append(resolved)
    return sorted(set(errors))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    arguments = parser.parse_args()
    try:
        errors = inspect(arguments.bundle)
    except (OSError, ValueError, subprocess.SubprocessError, plistlib.InvalidFileException) as error:
        print(error, file=sys.stderr)
        return 1
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        return 1
    print("iOS runtime framework closure verified")
    return 0


if __name__ == "__main__":
    sys.exit(main())
