"""Keep independent Builder outputs from changing or deleting other bundles."""

from pathlib import Path
import subprocess
import sys
import unittest

import resource_workspace


ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / 'cmake/single-app/SingleApp.cmake'
CMAKE = Path(sys.argv[1]) if len(sys.argv) == 2 else None


class SingleAppPlatformTests(unittest.TestCase):
    """Exercise platform ownership with actual CMake configure/build steps."""

    def make_fixture(self, source, build):
        (source / 'build').symlink_to(build, target_is_directory=True)
        (source / 'main.cpp').write_text('int main() { return 0; }\n')
        (source / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.24)
project(SingleAppPlatformFixture LANGUAGES CXX)
set(APPLE TRUE)
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_OSX_SYSROOT "${{TEST_SYSROOT}}")
set(CMAKE_OSX_ARCHITECTURES arm64)
set(IISDKBUILDER_APP_TREE_ENTRYPOINTS_ONLY "${{TEST_BUILDER}}")
add_executable(Society MACOSX_BUNDLE main.cpp)
include([=[{MODULE}]=])
product_single_app(Society bin)
''')

    def configure(self, source, destination, sysroot, builder):
        return subprocess.run([str(CMAKE), '-S', str(source), '-B', str(destination),
                               f'-DTEST_SYSROOT={sysroot}', f'-DTEST_BUILDER={builder}'],
                              capture_output=True, text=True, timeout=90)

    def test_independent_builder_trees_preserve_shared_output(self):
        with resource_workspace.temporary(ROOT, 'single-app-platform-input-') as source, \
                resource_workspace.build(ROOT, 'single-app-platform-build-') as build:
            self.make_fixture(source, build)
            marker = build / '.single-app-platform'
            marker.write_text('legacy-platform')
            sentinel = build / 'bin/Society.app/keep.txt'
            sentinel.parent.mkdir(parents=True)
            sentinel.write_text('existing bundle')
            first, second = build / 'first', build / 'second'
            for destination, sdk in ((first, 'sdk-one'), (second, 'sdk-two')):
                result = self.configure(source, destination, sdk, 'ON')
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(marker.read_text(), 'legacy-platform')
            self.assertEqual(sentinel.read_text(), 'existing bundle')
            for destination in (first, second):
                result = subprocess.run([str(CMAKE), '--build', str(destination),
                                         '--target', 'SocietyOutputPlatform'],
                                        capture_output=True, text=True, timeout=60)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_reusing_builder_tree_for_another_platform_preserves_bundle(self):
        with resource_workspace.temporary(ROOT, 'single-app-reuse-input-') as source, \
                resource_workspace.build(ROOT, 'single-app-reuse-build-') as build:
            self.make_fixture(source, build)
            destination = build / 'isolated'
            first = self.configure(source, destination, 'sdk-one', 'ON')
            self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
            sentinel = destination / 'iiSDKBuilderApps/Society.app/keep.txt'
            sentinel.parent.mkdir(parents=True)
            sentinel.write_text('existing bundle')
            second = self.configure(source, destination, 'sdk-two', 'ON')
            self.assertNotEqual(second.returncode, 0)
            self.assertIn('platform', (second.stdout + second.stderr).lower())
            self.assertEqual(sentinel.read_text(), 'existing bundle')

    def test_unmarked_existing_builder_bundle_is_not_adopted(self):
        with resource_workspace.temporary(ROOT, 'single-app-unmarked-input-') as source, \
                resource_workspace.build(ROOT, 'single-app-unmarked-build-') as build:
            self.make_fixture(source, build)
            destination = build / 'isolated'
            first = self.configure(source, destination, 'sdk-one', 'ON')
            self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
            # This models a tree made before per-builder markers existed.
            (destination / '.iisdkbuilder-app-platform').unlink()
            sentinel = destination / 'iiSDKBuilderApps/Society.app/keep.txt'
            sentinel.parent.mkdir(parents=True)
            sentinel.write_text('existing bundle')
            for sdk in ('sdk-one', 'sdk-two'):
                with self.subTest(sdk=sdk):
                    second = self.configure(source, destination, sdk, 'ON')
                    self.assertNotEqual(second.returncode, 0)
                    self.assertIn('marker', (second.stdout + second.stderr).lower())
                    self.assertEqual(sentinel.read_text(), 'existing bundle')
                    self.assertFalse((destination / '.iisdkbuilder-app-platform').exists())

    def test_symlinked_builder_marker_is_rejected(self):
        with resource_workspace.temporary(ROOT, 'single-app-link-input-') as source, \
                resource_workspace.build(ROOT, 'single-app-link-build-') as build:
            self.make_fixture(source, build)
            destination = build / 'isolated'
            destination.mkdir()
            target = source / 'existing-marker.txt'
            target.write_text('Darwin|sdk-one|arm64')
            marker = destination / '.iisdkbuilder-app-platform'
            marker.symlink_to(target)
            result = self.configure(source, destination, 'sdk-one', 'ON')
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('marker', (result.stdout + result.stderr).lower())
            self.assertTrue(marker.is_symlink())
            self.assertEqual(target.read_text(), 'Darwin|sdk-one|arm64')

    def test_legacy_output_platform_change_preserves_bundle(self):
        with resource_workspace.temporary(ROOT, 'single-app-legacy-input-') as source, \
                resource_workspace.build(ROOT, 'single-app-legacy-build-') as build:
            self.make_fixture(source, build)
            marker = build / '.single-app-platform'
            marker.write_text('legacy-platform')
            sentinel = build / 'bin/Society.app/keep.txt'
            sentinel.parent.mkdir(parents=True)
            sentinel.write_text('existing bundle')
            result = self.configure(source, build / 'ordinary', 'sdk-two', 'OFF')
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('platform', (result.stdout + result.stderr).lower())
            self.assertEqual(marker.read_text(), 'legacy-platform')
            self.assertEqual(sentinel.read_text(), 'existing bundle')


if __name__ == '__main__':
    if CMAKE is None or not CMAKE.is_absolute():
        raise SystemExit('Pass an absolute CMake executable path')
    unittest.main(argv=[sys.argv[0]])
