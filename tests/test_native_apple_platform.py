"""Verify parent Apple settings reach each isolated native helper project."""

from pathlib import Path
import os
import subprocess
import sys
import unittest

import resource_workspace


ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / 'cmake/NativeApplePlatform.cmake'
CMAKE = Path(sys.argv[1]) if len(sys.argv) == 2 else None


class NativeApplePlatformTests(unittest.TestCase):
    """Exercise real ExternalProject configuration without launching an app."""

    def test_all_helpers_follow_reconfigured_parent_settings(self):
        with resource_workspace.temporary(ROOT, 'native-apple-input-') as source, \
                resource_workspace.build(ROOT, 'native-apple-build-') as build:
            child = source / 'child'
            child.mkdir()
            (child / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(NativeAppleChild LANGUAGES NONE)
file(WRITE "${CMAKE_BINARY_DIR}/resolved.txt"
    "${CMAKE_OSX_SYSROOT}\\n${CMAKE_OSX_ARCHITECTURES}\\n${CMAKE_OSX_DEPLOYMENT_TARGET}")
''')
            (source / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.24)
project(NativeAppleParent LANGUAGES NONE)
include(ExternalProject)
include([=[{MODULE}]=])
set(CMAKE_OSX_SYSROOT "${{TEST_SYSROOT}}")
set(CMAKE_OSX_ARCHITECTURES "${{TEST_ARCHITECTURES}}")
set(CMAKE_OSX_DEPLOYMENT_TARGET "${{TEST_DEPLOYMENT}}")
society_native_apple_platform_cache_args(native_platform_args)
foreach(name IN ITEMS files chooser calibrator)
    ExternalProject_Add(${{name}} SOURCE_DIR "${{CMAKE_CURRENT_SOURCE_DIR}}/child"
        BINARY_DIR "${{CMAKE_CURRENT_BINARY_DIR}}/${{name}}-child"
        LIST_SEPARATOR "${{SOCIETY_NATIVE_APPLE_LIST_SEPARATOR}}"
        CMAKE_ARGS ${{native_platform_args}} BUILD_COMMAND "" INSTALL_COMMAND "")
endforeach()
''')
            first, second = source / 'First SDK', source / 'Second SDK'
            first.mkdir()
            second.mkdir()
            env = dict(os.environ)
            env.pop('SDKROOT', None)
            env.pop('MACOSX_DEPLOYMENT_TARGET', None)
            configurations = ((str(first), 'arm64;x86_64', '13.2'),
                              (str(second), 'arm64', '14.1'), ('', '', ''))
            for sysroot, architectures, deployment in configurations:
                for command in ([str(CMAKE), '-S', str(source), '-B', str(build),
                                 f'-DTEST_SYSROOT={sysroot}',
                                 f'-DTEST_ARCHITECTURES={architectures}',
                                 f'-DTEST_DEPLOYMENT={deployment}'],
                                [str(CMAKE), '--build', str(build)]):
                    result = subprocess.run(command, capture_output=True, text=True,
                                            timeout=90, env=env)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                for name in ('files', 'chooser', 'calibrator'):
                    actual = (build / f'{name}-child/resolved.txt').read_text().split('\n')
                    self.assertEqual(actual, [sysroot, architectures, deployment], name)

    def test_separator_in_input_is_rejected(self):
        with resource_workspace.temporary(ROOT, 'native-apple-invalid-') as source:
            script = source / 'invalid.cmake'
            script.write_text(f'''include([=[{MODULE}]=])
set(CMAKE_OSX_SYSROOT "path${{SOCIETY_NATIVE_APPLE_LIST_SEPARATOR}}suffix")
society_native_apple_platform_cache_args(arguments)
''')
            result = subprocess.run([str(CMAKE), '-P', str(script)], capture_output=True,
                                    text=True, timeout=30)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('separator', result.stdout + result.stderr)


if __name__ == '__main__':
    if CMAKE is None or not CMAKE.is_absolute():
        raise SystemExit('Pass an absolute CMake executable path')
    unittest.main(argv=[sys.argv[0]])
