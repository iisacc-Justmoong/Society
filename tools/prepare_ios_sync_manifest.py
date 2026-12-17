#!/usr/bin/env python3
"""Prepare an unsigned iiSDKBuilder iOS manifest with one staged SQLite.

The caller supplies every staged SDK prefix and an existing application
manifest. This tool reads those inputs and writes only a new resource file;
it neither builds nor launches an app. The post-link bundle check remains
necessary because other embedded images can introduce another SQLite runtime.
"""

import argparse
import copy
import json
import re
import subprocess
import sys
from pathlib import Path


PRODUCT = Path(__file__).resolve().parents[1]
PACKAGES = {
    "provider": ("iiFileProvider", "iiFileProviderCatalog", "iiFileProviderNative",
                 "iiFileProviderObjects", "iiFileProviderSQLite3", "iiFileProviderTemporary"),
    "job": ("iiJob",),
    "project_manager": ("iiProjectManager",),
    "container": ("iiSocietyContainer",),
}


def _absolute(value, base):
    """Resolve a manifest path as iiSDKBuilder does, relative to its file."""
    if not isinstance(value, str) or not value:
        raise ValueError("Manifest paths must be nonempty strings")
    path = Path(value)
    return (path if path.is_absolute() else base / path).resolve()


def _symbol_lines(binary):
    """Read Mach-O symbols without loading or executing the target image."""
    return subprocess.run(["nm", "-m", str(binary)], check=True, capture_output=True,
                          text=True, timeout=90).stdout.splitlines()


def verify_staged_sqlite(prefixes):
    """Require visible imports in both SDKs to bind to the staged provider.

    The symbol table is evidence for these three images only; stripped images,
    a missing import, or another visible SQLite implementation are rejected.
    Architecture, ABI, other frameworks, and app extensions are outside this
    preflight and must be checked by the build and bundle validation.
    """
    provider = prefixes["provider"] / "lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3"
    consumers = (
        prefixes["job"] / "lib/iiJob.framework/iiJob",
        prefixes["project_manager"] / "lib/iiProjectManagerSqlite.framework/iiProjectManagerSqlite",
    )
    for binary in (provider, *consumers):
        if not binary.is_file():
            raise ValueError(f"Missing staged framework binary: {binary}")
    header = prefixes["provider"] / "include/iiFileProvider/sqlite/sqlite3.h"
    if not header.is_file():
        raise ValueError(f"Missing staged SQLite header: {header}")
    header_text = header.read_text(encoding="utf-8")
    version = re.search(r"^#define SQLITE_VERSION_NUMBER\s+(\d+)\s*$", header_text, re.MULTILINE)
    source = re.search(r'^#define SQLITE_SOURCE_ID\s+"([^"\n]+)"\s*$', header_text, re.MULTILINE)
    if not version or int(version.group(1)) < 3051003 or not source:
        raise ValueError("The staged SQLite header does not identify a supported WAL-fixed release")
    if provider.stat().st_size > 256 * 1024 * 1024:
        raise ValueError("The staged SQLite framework is unexpectedly large")
    provider_data = provider.read_bytes()
    if source.group(1).encode("ascii") not in provider_data:
        raise ValueError("The staged SQLite header and framework source IDs do not match")
    # The iOS Qt driver is built with these query capabilities enabled. The
    # package records whether the selected bundled runtime was configured to
    # provide them; a later bundle check still has to verify actual linkage.
    config = prefixes["provider"] / "lib/cmake/iiFileProviderSQLite3/iiFileProviderSQLite3Config.cmake"
    if not config.is_file() or not re.search(
            r'^set\(iiFileProviderSQLite3_QT_FEATURES\s+"(?:ON|TRUE|1)"\)$',
            config.read_text(encoding="utf-8"), re.MULTILINE):
        raise ValueError("The staged SQLite package does not select the Qt query features")
    # The package marker can be stale after a framework is replaced. Visible
    # compile-option strings provide an independent static check, although
    # they do not establish the behavior of a loaded runtime on an iOS device.
    options = ("ENABLE_COLUMN_METADATA", "ENABLE_FTS3", "ENABLE_FTS3_PARENTHESIS",
               "ENABLE_FTS4", "ENABLE_FTS5", "ENABLE_GEOPOLY", "ENABLE_MATH_FUNCTIONS", "ENABLE_RTREE")
    missing = [name for name in options if name.encode("ascii") + b"\0" not in provider_data]
    if missing:
        raise ValueError("The staged SQLite runtime lacks a visible Qt query feature: " + ", ".join(missing))
    lines = _symbol_lines(provider)
    symbol = re.compile(r"\b_sqlite3(?:Malloc|_[A-Za-z0-9_]+)\b")
    if any("undefined" in line and symbol.search(line) for line in lines):
        raise ValueError("The staged SQLite provider imports another SQLite runtime")
    for name in ("_sqlite3Malloc", "_sqlite3_open_v2"):
        definitions = [line for line in lines if line.split() and line.split()[-1] == name
                       and "undefined" not in line]
        if len(definitions) != 1:
            raise ValueError(f"The staged SQLite provider has no unique visible {name} definition")
    for binary in consumers:
        relevant = [line for line in _symbol_lines(binary) if symbol.search(line)]
        imports = [line for line in relevant if "undefined" in line]
        if not imports or any("undefined" not in line for line in relevant):
            raise ValueError(f"SQLite imports or definitions are not safe in {binary}")
        if any("(from iiFileProviderSQLite3)" not in line for line in imports):
            raise ValueError(f"A SQLite import does not bind to the staged provider in {binary}")


def prepare_manifest(original, base, product, build_root, prefixes):
    """Return an isolated compile-only manifest; do not mutate caller data.

    Prefixes are explicit target-SDK installations, not host-library search
    hints. Existing unrelated package choices are preserved. All inputs must
    already exist; the builder still verifies the completed app separately.
    """
    manifest = copy.deepcopy(original)
    product, base, build_root = product.resolve(), base.resolve(), build_root.resolve()
    build_directory = (product / "build").resolve()
    if build_root == build_directory or not build_root.is_relative_to(build_directory):
        raise ValueError("The requested build root must be inside Society/build/")
    if not isinstance(manifest, dict) or manifest.get("mode", "application") != "application":
        raise ValueError("An application manifest is required")
    if manifest.get("projectBuildDirectory", False) is not False:
        raise ValueError("The manifest must use an isolated build root")
    app = manifest.get("app")
    kits = manifest.get("kits")
    if not isinstance(app, dict) or _absolute(app.get("source"), base) != product:
        raise ValueError("The manifest must select the Society source directory")
    if (not isinstance(kits, list) or len(kits) != 1 or not isinstance(kits[0], dict)
            or kits[0].get("platform") != "ios"):
        raise ValueError("Exactly one explicit iOS kit is required")
    kit = kits[0]
    kit_id = kit.get("id", "")
    if not isinstance(kit_id, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", kit_id):
        raise ValueError("Invalid iOS kit identifier")
    configuration = manifest.get("configuration", "Release")
    if configuration not in ("Debug", "Release", "RelWithDebInfo", "MinSizeRel"):
        raise ValueError("Invalid build configuration")
    sdks = manifest.get("sdks", [])
    if not isinstance(sdks, list) or any(not isinstance(sdk, dict) for sdk in sdks):
        raise ValueError("The SDK list is invalid")
    selected_names = {name for names in PACKAGES.values() for name in names}
    for sdk in sdks:
        name = sdk.get("name")
        if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", name):
            raise ValueError("Invalid SDK identifier")
        if name in selected_names:
            raise ValueError(f"{name} must be supplied as a staged prefix, not rebuilt by the application manifest")
    caches = [app.setdefault("cache", {})]
    caches.extend(sdk.setdefault("cache", {}) for sdk in sdks)
    if any(not isinstance(cache, dict) for cache in caches):
        raise ValueError("Project caches must be objects")

    selected = {}
    for role, names in PACKAGES.items():
        if role not in prefixes:
            raise ValueError(f"Missing {role} prefix")
        prefix = prefixes[role].resolve()
        selected[role] = prefix
        for name in names:
            config = prefix / "lib/cmake" / name / f"{name}Config.cmake"
            if not config.is_file():
                raise ValueError(f"Missing staged package: {config}")
    verify_staged_sqlite(selected)
    sqlite_header = selected["provider"] / "include/iiFileProvider/sqlite/sqlite3.h"

    replacements = {}
    for role, names in PACKAGES.items():
        prefix = selected[role]
        for name in names:
            key = name + "_DIR"
            for cache in caches:
                if key not in cache:
                    continue
                old = _absolute(cache[key], base)
                if old.name != name or old.parent.name != "cmake" or old.parent.parent.name != "lib":
                    raise ValueError(f"Unexpected staged package layout for {key}")
                previous = old.parents[2]
                if previous in replacements and replacements[previous] != prefix:
                    raise ValueError("One previous prefix contains different selected SDKs")
                replacements[previous] = prefix
                cache[key] = str(prefix / "lib/cmake" / name)
            # The application must select all provider components even when
            # its source manifest relied on search order for one of them.
            caches[0][key] = str(prefix / "lib/cmake" / name)

    paths = kit.get("prefixes", [])
    if not isinstance(paths, list):
        raise ValueError("Kit prefixes must be a list")
    paths = [replacements.get(_absolute(path, base), _absolute(path, base)) for path in paths]
    for prefix in selected.values():
        if prefix not in paths:
            paths.append(prefix)
    kit["prefixes"] = list(dict.fromkeys(map(str, paths)))
    if kit.get("toolchain"):
        kit["toolchain"] = str(_absolute(kit["toolchain"], base))
    app["source"] = str(product)
    if manifest.get("sdkRoot"):
        manifest["sdkRoot"] = str(_absolute(manifest["sdkRoot"], base))
    prefix_root = build_root / "kits" / kit_id / configuration / "prefix"
    if "iiSDKCore_DIR" in caches[0]:
        # Application mode builds Core even if it is omitted from `sdks`.
        caches[0]["iiSDKCore_DIR"] = str(prefix_root / "iiSDKCore/lib/cmake/iiSDKCore")
    for sdk in sdks:
        if "source" in sdk:
            sdk["source"] = str(_absolute(sdk["source"], base))
        name = sdk.get("name")
        key = str(name) + "_DIR"
        if key in caches[0]:
            caches[0][key] = str(prefix_root / str(name) / "lib/cmake" / str(name))
        sdk["cache"]["CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED"] = "NO"
        sdk["cache"]["CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY"] = ""
    caches[0].update({
        "CMAKE_STAGING_PREFIX": str(prefix_root),
        "CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED": "NO",
        "CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY": "",
        "IISDKBUILDER_PACKAGE": "OFF",
        "SQLite3_INCLUDE_DIR": str(sqlite_header.parent),
        "SQLite3_LIBRARY": str(selected["provider"] / "lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3"),
    })
    manifest.update({"buildRoot": str(build_root), "run": False, "deploy": False})
    return manifest


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", required=True, type=Path, help="Existing iiSDKBuilder application manifest")
    parser.add_argument("--build-root", required=True, type=Path)
    parser.add_argument("--provider", required=True, type=Path)
    parser.add_argument("--job", required=True, type=Path)
    parser.add_argument("--project-manager", required=True, type=Path)
    parser.add_argument("--container", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path, help="New manifest inside Society/resources/")
    args = parser.parse_args(argv)
    try:
        base = args.base.resolve(strict=True)
        output = args.output.resolve()
        resource_root = (PRODUCT / "resources").resolve()
        if not output.is_relative_to(resource_root) or output == resource_root:
            raise ValueError("Output must be a new file inside Society/resources/")
        original = json.loads(base.read_text(encoding="utf-8"))
        prefixes = {"provider": args.provider, "job": args.job,
                    "project_manager": args.project_manager, "container": args.container}
        manifest = prepare_manifest(original, base.parent, PRODUCT, args.build_root, prefixes)
        with output.open("x", encoding="utf-8") as destination:
            json.dump(manifest, destination, indent=2, ensure_ascii=False)
            destination.write("\n")
    except (ValueError, OSError, subprocess.SubprocessError, json.JSONDecodeError) as error:
        print(f"Cannot prepare iOS build manifest: {error}", file=sys.stderr)
        return 1
    print(f"Prepared compile-only manifest: {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
