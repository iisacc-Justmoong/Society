#!/usr/bin/env python3
"""Exercise release packaging with test-owned files and no real signing."""
import hashlib
import importlib.util
import json
import plistlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location("create_user_release", ROOT / "tools/create_user_release.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class UserReleaseBuilderTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="user-release-builder-", dir=ROOT / "resources")
        self.root = Path(self.temporary.name)
        self.artifacts = self.root / "artifacts"
        self.artifacts.mkdir()
        image, patch = b"target image", b"incremental patch"
        (self.artifacts / "Dreamscapes-0.3.3.iiapp").write_bytes(image)
        (self.artifacts / "update.iiapp").write_bytes(patch)
        self.release = {"productId": "dreamscapes", "platformKey": "macos-arm64", "version": "0.3.3",
                        "fileName": "Dreamscapes-0.3.3.iiapp", "fileSizeBytes": len(image),
                        "sha256": hashlib.sha256(image).hexdigest(), "deltas": [{"baseVersion": "0.3.2",
                            "baseSizeBytes": 10, "baseSha256": "a" * 64, "fileName": "update.iiapp",
                            "fileSizeBytes": len(patch), "sha256": hashlib.sha256(patch).hexdigest(),
                            "format": "iiapp1", "targetSizeBytes": len(image),
                            "targetSha256": hashlib.sha256(image).hexdigest()}]}
        self.metadata = self.root / "input.json"
        self.metadata.write_text(json.dumps({"releases": [self.release]}), encoding="utf-8")

    def tearDown(self):
        self.temporary.cleanup()

    def test_signed_descriptor_contains_only_authenticated_release_identities(self):
        output = self.root / "output"
        with mock.patch.object(MODULE.subprocess, "run") as run:
            MODULE.create(self.metadata, self.artifacts, output, "fixture identity", "12.0")
        self.assertEqual(run.call_count, 2)
        bundle = output / "Dreamscapes.release.bundle/Contents"
        info = plistlib.loads((bundle / "Info.plist").read_bytes())
        self.assertEqual(info["CFBundleIdentifier"], "com.iisacc.dreamscapes.release")
        manifest = json.loads((bundle / "Resources/release.json").read_text())
        self.assertEqual(manifest["version"], "0.3.3")
        self.assertEqual(manifest["deltas"][0]["baseSha256"], "a" * 64)
        self.assertEqual((output / "update.iiapp").read_bytes(), b"incremental patch")

    def test_rejects_existing_output_or_tampered_artifacts(self):
        output = self.root / "output"
        output.mkdir()
        (output / "keep").write_text("user data")
        with self.assertRaises(ValueError):
            MODULE.create(self.metadata, self.artifacts, output, "fixture", "12.0")
        self.assertTrue((output / "keep").exists())
        (self.artifacts / "update.iiapp").write_bytes(b"modified patch!!!")
        with self.assertRaises(ValueError), mock.patch.object(MODULE.subprocess, "run") as run:
            MODULE.create(self.metadata, self.artifacts, self.root / "invalid", "fixture", "12.0")
        run.assert_not_called()

    @unittest.skipUnless(sys.platform == "darwin", "macOS codeless bundle signing")
    def test_codeless_descriptor_supports_local_code_signing(self):
        real_run = subprocess.run

        def local_sign(arguments, **kwargs):
            command = list(arguments)
            if "--sign" in command:
                command[command.index("--sign") + 1] = "-"
                command[command.index("--timestamp")] = "--timestamp=none"
            return real_run(command, **kwargs)

        with mock.patch.object(MODULE.subprocess, "run", side_effect=local_sign):
            MODULE.create(self.metadata, self.artifacts, self.root / "signed", "unused fixture", "12.0")
        bundle = self.root / "signed/Dreamscapes.release.bundle"
        real_run(["/usr/bin/codesign", "--verify", "--strict", str(bundle)], check=True)


if __name__ == "__main__":
    unittest.main()
