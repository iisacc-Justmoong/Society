"""Exercise the iOS archive contract using real CMake target properties."""

from pathlib import Path
import subprocess
import sys
import unittest

import resource_workspace


ROOT = Path(__file__).resolve().parents[1]
CMAKE = Path(sys.argv[1]) if len(sys.argv) == 2 else None
MODULE = ROOT / 'cmake/single-app/SingleApp.cmake'


class IosStoreArchiveTests(unittest.TestCase):
    """Keep ordinary builds unchanged while allowing the iOS store archive."""

    def test_archive_includes_the_main_application_only_when_requested(self):
        with resource_workspace.temporary(ROOT, 'ios-store-archive-input-') as source, \
                resource_workspace.build(ROOT, 'ios-store-archive-build-') as build:
            (source / 'main.cpp').write_text('int main() { return 0; }\n')
            (source / 'build').symlink_to(build, target_is_directory=True)
            (source / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.24)
project(IosStoreArchiveFixture LANGUAGES CXX)
set(APPLE TRUE)
set(CMAKE_SYSTEM_NAME iOS)
add_executable(Society MACOSX_BUNDLE main.cpp)
add_executable(Extension MACOSX_BUNDLE main.cpp)
set_target_properties(Extension PROPERTIES XCODE_PRODUCT_TYPE "com.apple.product-type.app-extension")
include([=[{MODULE}]=])
product_single_app(Society bin)
foreach(name IN ITEMS SKIP_INSTALL DEPLOYMENT_LOCATION INSTALL_PATH)
    get_target_property(value Society XCODE_ATTRIBUTE_${{name}})
    file(APPEND "${{CMAKE_BINARY_DIR}}/properties.txt" "${{name}}=${{value}}\n")
endforeach()
get_target_property(extension_type Extension XCODE_PRODUCT_TYPE)
file(APPEND "${{CMAKE_BINARY_DIR}}/properties.txt" "EXTENSION=${{extension_type}}\n")
''')
            for enabled in (False, True):
                destination = build / ('store' if enabled else 'ordinary')
                result = subprocess.run([str(CMAKE), '-S', str(source), '-B', str(destination),
                                         f'-DSOCIETY_IOS_STORE_ARCHIVE={"ON" if enabled else "OFF"}'],
                                        capture_output=True, text=True, timeout=90)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                values = dict(line.split('=', 1) for line in (destination / 'properties.txt').read_text().splitlines())
                self.assertEqual(values['EXTENSION'], 'com.apple.product-type.app-extension')
                if enabled:
                    self.assertEqual(values['SKIP_INSTALL'], 'NO')
                    self.assertEqual(values['INSTALL_PATH'], '$(LOCAL_APPS_DIR)')
                    self.assertEqual(values['DEPLOYMENT_LOCATION'], 'value-NOTFOUND')
                else:
                    self.assertEqual(values['SKIP_INSTALL'], 'YES')
                    self.assertEqual(values['DEPLOYMENT_LOCATION'], 'NO')


if __name__ == '__main__':
    if CMAKE is None or not CMAKE.is_absolute():
        raise SystemExit('Pass an absolute CMake executable path')
    unittest.main(argv=[sys.argv[0]])
