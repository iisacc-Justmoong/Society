"""Verify CMake selects iOS framework bundles without ambiguous names."""

from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / "cmake/IosFrameworks.cmake"


class IosFrameworkSelectionTests(unittest.TestCase):
    def setUp(self):
        inputs = ROOT / "resources/.state"
        outputs = ROOT / "build/ios-framework-selection-tests"
        inputs.mkdir(parents=True, exist_ok=True)
        outputs.mkdir(parents=True, exist_ok=True)
        self.source_temp = tempfile.TemporaryDirectory(prefix="inputs-", dir=inputs)
        self.build_temp = tempfile.TemporaryDirectory(prefix="outputs-", dir=outputs)
        self.addCleanup(self.source_temp.cleanup)
        self.addCleanup(self.build_temp.cleanup)
        self.source = Path(self.source_temp.name)
        self.build = Path(self.build_temp.name)
        self.first = self.source / "one/First.framework"
        self.first.mkdir(parents=True)
        (self.first / "First").write_bytes(b"fixture")

    def configure(self, *, collision=False):
        second = self.source / "two/First.framework"
        second.mkdir(parents=True)
        (second / "First").write_bytes(b"fixture")
        other = second if collision else self.first
        (self.source / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.31)
project(IosFrameworkFixture LANGUAGES CXX)
set(CMAKE_BUILD_TYPE Release)
add_library(First SHARED IMPORTED)
set_target_properties(First PROPERTIES IMPORTED_LOCATION_RELEASE [=[{self.first / "First"}]=])
add_library(Other SHARED IMPORTED)
set_target_properties(Other PROPERTIES IMPORTED_LOCATION_RELEASE [=[{other / "First"}]=])
add_library(Static STATIC IMPORTED)
set_target_properties(Static PROPERTIES IMPORTED_LOCATION_RELEASE [=[{self.source / "not-a-framework.a"}]=])
include([=[{MODULE}]=])
society_collect_ios_frameworks(selected)
file(WRITE "${{CMAKE_BINARY_DIR}}/selected.txt" "${{selected}}")
''')
        return subprocess.run(["cmake", "-S", str(self.source), "-B", str(self.build)],
                              capture_output=True, text=True, timeout=90)

    def test_duplicate_references_are_embedded_once(self):
        result = self.configure()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual((self.build / "selected.txt").read_text(), str(self.first))

    def test_different_frameworks_with_same_name_are_rejected(self):
        result = self.configure(collision=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("First.framework", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
