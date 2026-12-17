"""Exercise the uninstaller's packaging contract without launching an app."""

import json
import plistlib
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
POLICY = ROOT / "cmake/MacUninstallerDeployment.cmake"


@unittest.skipUnless(sys.platform == "darwin", "macOS bundle staging requires macOS")
class MacUninstallerDeploymentTests(unittest.TestCase):
    def configure_and_build(self, compile_only):
        """Run an isolated CMake fixture; only its build hooks are executed."""
        resources = ROOT / "resources/.state"
        builds = ROOT / "build/macos-uninstaller-deployment-tests"
        resources.mkdir(parents=True, exist_ok=True)
        builds.mkdir(parents=True, exist_ok=True)
        inputs = tempfile.TemporaryDirectory(prefix="inputs-", dir=resources)
        outputs = tempfile.TemporaryDirectory(prefix="outputs-", dir=builds)
        self.addCleanup(inputs.cleanup)
        self.addCleanup(outputs.cleanup)
        source, build = Path(inputs.name), Path(outputs.name)
        (source / "main.cpp").write_text("int main() { return 0; }\n")
        (source / "fixture.entitlements").write_text("fixture\n")
        for name in ("lvui", "core", "observation", "vulkan", "sqlite"):
            (source / (name + ".dylib")).touch()
        (source / "sqlite3.h").touch()
        (source / "sqldrivers").mkdir()
        (source / "sqldrivers/libqsqlite.dylib").touch()
        for name in ("deploy", "verify"):
            (source / (name + ".py")).write_text(
                "import json, pathlib, sys\n"
                f"pathlib.Path({str(source / (name + '.json'))!r}).write_text(json.dumps(sys.argv[1:]))\n")
        (source / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.31)
project(UninstallerFixture LANGUAGES CXX)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_executable(SocietyUninstaller MACOSX_BUNDLE main.cpp)
add_executable(SocietyDaemon MACOSX_BUNDLE main.cpp)
foreach(pair IN ITEMS "LVUI::Native|lvui" "iiSDKCore::iiSDKCore|core" "iiSDKCore::Observation|observation" "Vulkan::Vulkan|vulkan")
  string(REPLACE "|" ";" values "${{pair}}")
  list(GET values 0 target)
  list(GET values 1 name)
  add_library(${{target}} SHARED IMPORTED)
  set_target_properties(${{target}} PROPERTIES IMPORTED_LOCATION "${{CMAKE_SOURCE_DIR}}/${{name}}.dylib")
endforeach()
include([=[{POLICY}]=])
society_mark_macos_update_worker(SocietyUninstaller)
society_mark_macos_product_daemon(SocietyDaemon)
society_stage_macos_uninstaller(SocietyUninstaller
  PYTHON "${{Python3_EXECUTABLE}}" DEPLOY_SCRIPT "${{CMAKE_SOURCE_DIR}}/deploy.py"
  VERIFY_SCRIPT "${{CMAKE_SOURCE_DIR}}/verify.py" MACDEPLOYQT "${{CMAKE_SOURCE_DIR}}/macdeployqt"
  IDENTITY "fixture-identity" ENTITLEMENTS "${{CMAKE_SOURCE_DIR}}/fixture.entitlements"
  SQLITE_PLUGIN "${{CMAKE_SOURCE_DIR}}/sqldrivers/libqsqlite.dylib"
  SQLITE_RUNTIME "${{CMAKE_SOURCE_DIR}}/sqlite.dylib" SQLITE_HEADER "${{CMAKE_SOURCE_DIR}}/sqlite3.h"
  RUNTIME_TARGETS LVUI::Native iiSDKCore::iiSDKCore iiSDKCore::Observation
  OPTIONAL_RUNTIME_TARGETS Vulkan::Vulkan)
''')
        configure = subprocess.run([
            "cmake", "-S", str(source), "-B", str(build), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release", "-DIISDKBUILDER_APP_TREE_ENTRYPOINTS_ONLY=ON",
            f"-DSOCIETY_COMPILE_ONLY={'ON' if compile_only else 'OFF'}"],
            capture_output=True, text=True, timeout=120)
        self.assertEqual(configure.returncode, 0, configure.stdout + configure.stderr)
        built = subprocess.run(["cmake", "--build", str(build), "--target", "SocietyUninstaller", "SocietyDaemon"],
                               capture_output=True, text=True, timeout=120)
        self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
        with (build / "SocietyUninstaller.app/Contents/Info.plist").open("rb") as stream:
            info = plistlib.load(stream)
            self.assertEqual(info["IISaccSocietyUpdateWorker"], 1)
            self.assertEqual(info["IISaccSocietyPackageWorker"], 2)
            self.assertEqual(info["IISaccSocietyRestartWorker"], 1)
        with (build / "SocietyDaemon.app/Contents/Info.plist").open("rb") as stream:
            self.assertEqual(plistlib.load(stream)["IISaccSocietyPackageGate"], 2)
        return source

    def test_distribution_stages_and_verifies_selected_sdk_runtimes(self):
        """The packaged uninstaller must use the selected SDK, not ambiguous search paths."""
        source = self.configure_and_build(False)
        deploy = json.loads((source / "deploy.json").read_text())
        verify = json.loads((source / "verify.json").read_text())
        self.assertEqual(deploy[deploy.index("--identity") + 1], "fixture-identity")
        self.assertTrue(deploy[deploy.index("--app") + 1].endswith("SocietyUninstaller.app"))
        self.assertEqual(deploy[deploy.index("--sqlite-plugin") + 1], str(source / "sqldrivers/libqsqlite.dylib"))
        self.assertEqual(deploy[deploy.index("--sqlite-runtime") + 1], str(source / "sqlite.dylib"))
        self.assertEqual(deploy[deploy.index("--sqlite-header") + 1], str(source / "sqlite3.h"))
        selected = {deploy[i + 1] for i, value in enumerate(deploy) if value == "--library"}
        self.assertEqual(selected, {str(source / (name + ".dylib"))
                                    for name in ("lvui", "core", "observation", "vulkan")})
        verified = {verify[i + 1] for i, value in enumerate(verify) if value == "--library"}
        self.assertEqual(verified, {str(source / (name + ".dylib"))
                                    for name in ("lvui", "core", "observation")})

    def test_compile_only_does_not_stage_or_sign(self):
        """Compile-only output must not invoke either deployment hook."""
        source = self.configure_and_build(True)
        self.assertFalse((source / "deploy.json").exists())
        self.assertFalse((source / "verify.json").exists())


if __name__ == "__main__":
    unittest.main()
