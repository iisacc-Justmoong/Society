#!/usr/bin/env python3
"""Create a publisher-signed, codeless descriptor for a user-owned mirror.

This tool never uploads or starts an app. The operator supplies the existing
release metadata, artifact directory, output directory and Apple Developer ID
signing identity. A new, empty output directory is required so no user's files
are replaced. The target and every patch are copied and independently hashed.
"""

import argparse
import hashlib
import json
import plistlib
import re
import shutil
import subprocess
from pathlib import Path


VERSION = re.compile(r"^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")
FILENAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,127}\.iiapp$")
HASH = re.compile(r"^[a-f0-9]{64}$")
MAX_BYTES = 1024 * 1024 * 1024


def version(value):
    if not isinstance(value, str) or not VERSION.fullmatch(value):
        raise ValueError("Invalid release version")
    return tuple(int(x) for x in value.split("."))


def package_identity(size, digest):
    if isinstance(size, bool) or not isinstance(size, int) or not 0 < size <= MAX_BYTES:
        raise ValueError("Invalid artifact size")
    if not isinstance(digest, str) or not HASH.fullmatch(digest):
        raise ValueError("Invalid artifact checksum")
    return size, digest


def copy_verified(source_dir, output_dir, name, size, digest):
    if not isinstance(name, str) or not FILENAME.fullmatch(name):
        raise ValueError("Invalid artifact name")
    package_identity(size, digest)
    source = source_dir / name
    if source.is_symlink() or not source.is_file() or source.stat().st_size != size:
        raise ValueError("Missing artifact or incorrect size: " + name)
    result = hashlib.sha256()
    total = 0
    with source.open("rb") as src, (output_dir / name).open("xb") as dst:
        while chunk := src.read(256 * 1024):
            total += len(chunk)
            if total > size:
                raise ValueError("Artifact changed while copying: " + name)
            dst.write(chunk)
            result.update(chunk)
    if total != size or result.hexdigest() != digest:
        raise ValueError("Artifact checksum mismatch: " + name)


def create(metadata, artifacts, output, signing_identity, minimum_system):
    if not output.is_absolute() or output.exists() or not artifacts.is_absolute() or not artifacts.is_dir():
        raise ValueError("Use an absolute artifact folder and a new absolute output folder")
    if not re.fullmatch(r"[0-9]+\.[0-9]+(?:\.[0-9]+)?", minimum_system):
        raise ValueError("Invalid minimum macOS version")
    data = json.loads(metadata.read_text(encoding="utf-8"))
    releases = [r for r in data.get("releases", []) if r.get("productId") == "dreamscapes"
                and r.get("platformKey") == "macos-arm64" and r.get("fileName", "").endswith(".iiapp")]
    if not releases:
        raise ValueError("No Dreamscapes application image in the release metadata")
    chosen = max(releases, key=lambda r: version(r.get("version")))
    target_version = chosen["version"]
    image = {"file": chosen["fileName"], "sizeBytes": chosen["fileSizeBytes"], "sha256": chosen["sha256"]}
    package_identity(image["sizeBytes"], image["sha256"])
    patches = []
    names = {image["file"]}
    bases = set()
    for item in chosen.get("deltas", []):
        base_version = item.get("baseVersion")
        if version(base_version) >= version(target_version) or base_version in bases:
            raise ValueError("Invalid or duplicate delta base")
        if item.get("format") != "iiapp1" or item.get("targetSizeBytes") != image["sizeBytes"] or item.get("targetSha256") != image["sha256"]:
            raise ValueError("Delta does not target the selected application image")
        package_identity(item.get("baseSizeBytes"), item.get("baseSha256"))
        patch = {"baseVersion": base_version, "baseSizeBytes": item["baseSizeBytes"], "baseSha256": item["baseSha256"],
                 "file": item["fileName"], "sizeBytes": item["fileSizeBytes"], "sha256": item["sha256"]}
        if patch["file"] in names:
            raise ValueError("Duplicate artifact name")
        names.add(patch["file"])
        bases.add(base_version)
        patches.append(patch)
    descriptor = {"schema": 1, "product": "dreamscapes", "platform": "macos-arm64", "version": target_version,
                  "minimumSystemVersion": minimum_system, "applicationImage": image, "deltas": patches}
    output.mkdir(mode=0o700)
    try:
        for item in [image, *patches]:
            copy_verified(artifacts, output, item["file"], item["sizeBytes"], item["sha256"])
        bundle = output / "Dreamscapes.release.bundle"
        resources = bundle / "Contents" / "Resources"
        resources.mkdir(parents=True)
        with (bundle / "Contents" / "Info.plist").open("xb") as file:
            plistlib.dump({"CFBundleIdentifier": "com.iisacc.dreamscapes.release", "CFBundlePackageType": "BNDL",
                           "CFBundleShortVersionString": target_version, "CFBundleVersion": target_version}, file)
        (resources / "release.json").write_text(json.dumps(descriptor, separators=(",", ":")) + "\n", encoding="utf-8")
        subprocess.run(["/usr/bin/codesign", "--force", "--sign", signing_identity, "--timestamp", str(bundle)], check=True)
        subprocess.run(["/usr/bin/codesign", "--verify", "--strict", str(bundle)], check=True)
    except BaseException:
        # Only the new output directory created by this invocation is removed.
        shutil.rmtree(output)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--metadata", type=Path, required=True)
    parser.add_argument("--artifacts", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--signing-identity", required=True)
    parser.add_argument("--minimum-system", required=True)
    args = parser.parse_args()
    create(args.metadata, args.artifacts, args.output, args.signing_identity, args.minimum_system)


if __name__ == "__main__":
    main()
