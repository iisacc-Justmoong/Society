"""Check selection of a compatible product-local iiGUI package."""

from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
POLICY = ROOT / "cmake/MacRuntimePackages.cmake"


class MacRuntimePackageTests(unittest.TestCase):
    """The package selection must honor explicit consumer choices."""

    def setUp(self):
        state = ROOT / "resources/.state"
        state.mkdir(parents=True, exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(prefix="runtime-package-", dir=state)
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.prefix = self.root / "iiGUI-core-compatible"
        for name in ("iiGUI", "iiGUIPainter", "lunasvg", "plutovg"):
            config = self.prefix / "lib/cmake" / name / f"{name}Config.cmake"
            config.parent.mkdir(parents=True, exist_ok=True)
            config.write_text("")
        self.network = self.root / "iiNetwork-core-compatible"
        config = self.network / "lib/cmake/iiNetwork/iiNetworkConfig.cmake"
        config.parent.mkdir(parents=True, exist_ok=True)
        config.write_text("")
        self.account = self.root / "iiAccountManager-core-compatible"
        config = self.account / "lib/cmake/iiAccountManagerPresentation/iiAccountManagerPresentationConfig.cmake"
        config.parent.mkdir(parents=True, exist_ok=True)
        config.write_text("")
        self.lvui = self.root / "LVUI-rows-stage"
        config = self.lvui / "lib/cmake/LVUI/LVUIConfig.cmake"
        config.parent.mkdir(parents=True, exist_ok=True)
        config.write_text("")
        compiler = self.lvui / "bin/lvui-compile"
        compiler.parent.mkdir(parents=True, exist_ok=True)
        compiler.write_text("")
        header = self.lvui / "include/LVUI/EditCommand.h"
        header.parent.mkdir(parents=True, exist_ok=True)
        header.write_text("")

    def select(self, extra=""):
        script = self.root / "select.cmake"
        report = self.root / "selected.txt"
        script.write_text(f'''set(APPLE TRUE)
set(CMAKE_SYSTEM_NAME Darwin)
{extra}
include([=[{POLICY}]=])
society_use_local_macos_runtime_packages([=[{self.root}]=])
file(WRITE [=[{report}]=] "${{iiGUI_DIR}}\n${{SOCIETY_NAV_IIGUI_PREFIX}}\n${{SOCIETY_NATIVE_IIGUI_PREFIX}}\n${{iiGUIPainter_DIR}}\n${{lunasvg_DIR}}\n${{plutovg_DIR}}\n${{iiNetwork_DIR}}\n${{iiAccountManagerPresentation_DIR}}\n${{LVUI_DIR}}\n${{SOCIETY_NAV_LVUI_DIR}}\n${{SOCIETY_NATIVE_LVUI_DIR}}\n${{LVUI_HOST_COMPILER}}\n")
''')
        result = subprocess.run(["cmake", "-P", str(script)], capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return report.read_text().splitlines()

    def test_local_iigui_package_is_selected_together(self):
        self.assertEqual(self.select()[:8], [
            str(self.prefix / "lib/cmake/iiGUI"), str(self.prefix), str(self.prefix),
            str(self.prefix / "lib/cmake/iiGUIPainter"),
            str(self.prefix / "lib/cmake/lunasvg"), str(self.prefix / "lib/cmake/plutovg"),
            str(self.network / "lib/cmake/iiNetwork"),
            str(self.account / "lib/cmake/iiAccountManagerPresentation"),
        ])

    def test_current_lvui_compiler_and_libraries_are_selected_together(self):
        selected = self.select()
        config = str(self.lvui / "lib/cmake/LVUI")
        self.assertEqual(selected[8:12], [config, config, config, str(self.lvui / "bin/lvui-compile")])

    def test_explicit_lvui_choice_is_not_overridden(self):
        selected = self.select('set(LVUI_DIR "/explicit/lvui")')
        self.assertEqual(selected[8], "/explicit/lvui")
        self.assertEqual(selected[9:12], ["", "", ""])

    def test_explicit_package_and_prefix_remain_authoritative(self):
        selected = self.select('set(iiGUI_DIR "/explicit/iiGUI")\n'
                               'set(SOCIETY_NAV_IIGUI_PREFIX "/explicit/navigation")\n'
                               'set(SOCIETY_NATIVE_IIGUI_PREFIX "/explicit/native")')
        self.assertEqual(selected[:3], ["/explicit/iiGUI", "/explicit/navigation", "/explicit/native"])
        self.assertEqual(selected[3:6], ["", "", ""])
        self.assertEqual(selected[6], str(self.network / "lib/cmake/iiNetwork"))

    def test_explicit_network_package_is_preserved(self):
        selected = self.select('set(iiNetwork_DIR "/explicit/network")')
        self.assertEqual(selected[6], "/explicit/network")

    def test_explicit_account_presentation_is_preserved(self):
        selected = self.select('set(iiAccountManagerPresentation_DIR "/explicit/account")')
        self.assertEqual(selected[7], "/explicit/account")


if __name__ == "__main__":
    unittest.main()
