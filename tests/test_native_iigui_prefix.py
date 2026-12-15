"""Verify that reconfiguring a helper switches the entire iiGUI package family."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / 'cmake/NativeIiGui.cmake'
CMAKE = Path(sys.argv[1]) if len(sys.argv) == 2 else None


class NativeIiGuiPrefixTests(unittest.TestCase):
    """Exercise real CMake ExternalProject reconfiguration with isolated packages."""

    def test_changed_prefix_replaces_cached_painter(self):
        """A cached Painter from the old SDK must not survive a prefix change."""
        inputs = ROOT / 'resources/.state'
        outputs = ROOT / 'build'
        inputs.mkdir(parents=True, exist_ok=True)
        outputs.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='native-iigui-input-', dir=inputs) as source_name, \
                tempfile.TemporaryDirectory(prefix='native-iigui-build-', dir=outputs) as build_name:
            source = Path(source_name)
            build = Path(build_name)
            for prefix in (source / 'first sdk', source / 'second sdk'):
                for package in ('iiGUI', 'iiGUIPainter', 'lunasvg', 'plutovg'):
                    folder = prefix / 'lib/cmake' / package
                    folder.mkdir(parents=True)
                    content = ''
                    if package == 'iiGUI':
                        content = ('include(CMakeFindDependencyMacro)\n'
                                   'find_dependency(iiGUIPainter CONFIG '
                                   'PATHS "${CMAKE_CURRENT_LIST_DIR}/../iiGUIPainter" NO_DEFAULT_PATH)\n')
                    (folder / (package + 'Config.cmake')).write_text(content)
            child = source / 'child'
            child.mkdir()
            (child / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.22)
project(NativeIiGuiFixture LANGUAGES NONE)
find_package(iiGUI CONFIG REQUIRED)
find_package(lunasvg CONFIG REQUIRED)
find_package(plutovg CONFIG REQUIRED)
file(WRITE "${CMAKE_BINARY_DIR}/resolved.txt"
    "${iiGUI_DIR}|${iiGUIPainter_DIR}|${lunasvg_DIR}|${plutovg_DIR}")
''')
            (source / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.22)
project(NativeIiGuiParent LANGUAGES NONE)
include(ExternalProject)
include([=[{MODULE}]=])
society_native_iigui_cache_args(native_args "${{TEST_IIGUI_PREFIX}}")
ExternalProject_Add(Fixture SOURCE_DIR "${{CMAKE_CURRENT_SOURCE_DIR}}/child"
    BINARY_DIR "${{CMAKE_CURRENT_BINARY_DIR}}/child" CMAKE_ARGS ${{native_args}}
    BUILD_COMMAND "" INSTALL_COMMAND "")
''')
            for name in ('first sdk', 'second sdk'):
                prefix = source / name
                for command in ([str(CMAKE), "-S", str(source), "-B", str(build),
                                 f'-DTEST_IIGUI_PREFIX={prefix}'],
                                [str(CMAKE), "--build", str(build)]):
                    result = subprocess.run(command, capture_output=True, text=True, timeout=60)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                actual = (build / 'child/resolved.txt').read_text().split('|')
                expected = [str(prefix / 'lib/cmake' / package)
                            for package in ('iiGUI', 'iiGUIPainter', 'lunasvg', 'plutovg')]
                self.assertEqual(actual, expected)


if __name__ == '__main__':
    if CMAKE is None or not CMAKE.is_absolute():
        raise SystemExit('Pass an absolute CMake executable path')
    unittest.main(argv=[sys.argv[0]])
