"""Exercise missing, transitive and redirected iOS runtime dependencies."""

from pathlib import Path
import plistlib
import tempfile
import unittest

from verify_ios_frameworks import inspect


ROOT = Path(__file__).resolve().parents[1]


class IosFrameworkClosureTests(unittest.TestCase):
    def setUp(self):
        state = ROOT / "resources/.state"
        state.mkdir(parents=True, exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(prefix="ios-framework-test-", dir=state)
        self.addCleanup(self.temporary.cleanup)
        self.bundle = Path(self.temporary.name) / "Society.app"
        self.bundle.mkdir()
        (self.bundle / "Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable": "Society"}))
        (self.bundle / "Society").write_bytes(b"fixture")
        self.read_rpaths = lambda _: ["@executable_path/Frameworks"]

    def framework(self, name):
        binary = self.bundle / "Frameworks" / f"{name}.framework" / name
        binary.parent.mkdir(parents=True, exist_ok=True)
        binary.write_bytes(b"fixture")
        (binary.parent / "Info.plist").write_bytes(plistlib.dumps({
            "CFBundleExecutable": name, "CFBundleIdentifier": f"com.iisacc.{name}",
            "CFBundlePackageType": "FMWK"}))
        return binary

    def test_complete_transitive_closure_passes(self):
        self.framework("First")
        self.framework("Second")
        edges = {"Society": ["@rpath/First.framework/First"],
                 "First": ["@rpath/Second.framework/Second"], "Second": []}
        self.assertEqual(inspect(self.bundle, lambda p: edges[p.name], self.read_rpaths), [])

    def test_missing_transitive_framework_is_reported(self):
        self.framework("First")
        edges = {"Society": ["@rpath/First.framework/First"],
                 "First": ["@rpath/Second.framework/Second"]}
        self.assertTrue(any("Second.framework" in error
                            for error in inspect(self.bundle, lambda p: edges[p.name], self.read_rpaths)))

    def test_missing_runpath_is_reported(self):
        self.assertTrue(any("runpath" in error
                            for error in inspect(self.bundle, lambda _: [], lambda _: [])))

    def test_framework_symlink_outside_bundle_is_rejected(self):
        external = Path(self.temporary.name) / "external"
        external.write_bytes(b"fixture")
        binary = self.framework("First")
        binary.unlink()
        binary.symlink_to(external)
        errors = inspect(self.bundle, lambda _: ["@rpath/First.framework/First"], self.read_rpaths)
        self.assertTrue(any("redirected" in error for error in errors))

    def test_missing_framework_identifier_is_rejected(self):
        binary = self.framework("First")
        (binary.parent / "Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable": "First"}))
        errors = inspect(self.bundle, lambda _: [], self.read_rpaths)
        self.assertTrue(any("identifier" in error for error in errors))

    def test_duplicate_framework_identifiers_are_rejected_even_if_unused(self):
        self.framework("First")
        second = self.framework("Second")
        (second.parent / "Info.plist").write_bytes(plistlib.dumps({
            "CFBundleExecutable": "Second", "CFBundleIdentifier": "com.iisacc.First",
            "CFBundlePackageType": "FMWK"}))
        errors = inspect(self.bundle, lambda _: [], self.read_rpaths)
        self.assertTrue(any("Duplicate" in error for error in errors))

    def test_extension_must_be_able_to_resolve_the_shared_frameworks(self):
        self.framework("First")
        extension = self.bundle / "PlugIns/Share.appex"
        extension.mkdir(parents=True)
        (extension / "Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable": "Share"}))
        (extension / "Share").write_bytes(b"fixture")
        edges = {"Society": [], "Share": ["@rpath/First.framework/First"], "First": []}
        paths = lambda binary: ["@executable_path/Frameworks"] if binary.name == "Society" else []
        errors = inspect(self.bundle, lambda p: edges[p.name], paths)
        self.assertTrue(any("extension" in error.lower() and "runpath" in error for error in errors))


if __name__ == "__main__":
    unittest.main()
