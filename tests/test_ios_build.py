"""Exercise missing-toolchain gates and separate device/simulator build plans."""
import contextlib
import importlib.util
import io
import json
import plistlib
from pathlib import Path
import resource_workspace
import unittest
from types import SimpleNamespace
from unittest.mock import patch

SOURCE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('society_ios_build', SOURCE / 'tools/build_ios.py')
build_ios = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build_ios)
runtime_spec = importlib.util.spec_from_file_location('society_ios_qt_runtime', SOURCE / 'tests/verify_ios_single_qt_runtime.py')
ios_qt_runtime = importlib.util.module_from_spec(runtime_spec)
runtime_spec.loader.exec_module(ios_qt_runtime)
sqlite_spec = importlib.util.spec_from_file_location('society_ios_sqlite_runtime', SOURCE / 'tests/verify_ios_single_sqlite_runtime.py')
ios_sqlite_runtime = importlib.util.module_from_spec(sqlite_spec)
sqlite_spec.loader.exec_module(ios_sqlite_runtime)


class IosBuildTest(unittest.TestCase):
    def test_sqlite_runtime_check_rejects_multiple_allocator_cores(self):
        with resource_workspace.temporary(SOURCE, 'ios-sqlite-runtime-test-') as temporary:
            bundle = Path(temporary) / 'Fixture.app'
            resource_workspace.provider.mkdir(bundle, parents=True)
            resource_workspace.provider.write_bytes(bundle / 'Info.plist', plistlib.dumps({'CFBundleExecutable': 'Fixture'}))
            resource_workspace.provider.write_bytes(bundle / 'Fixture', b'fixture')
            allocator = '0000000000001000 (__TEXT,__text) non-external _sqlite3Malloc\n'
            with patch.object(ios_sqlite_runtime.subprocess, 'run', return_value=SimpleNamespace(stdout=allocator)):
                ios_sqlite_runtime.verify(bundle)
            with patch.object(ios_sqlite_runtime.subprocess, 'run', return_value=SimpleNamespace(stdout=allocator * 2)):
                with self.assertRaisesRegex(ValueError, '2 SQLite cores'):
                    ios_sqlite_runtime.verify(bundle)

    def test_sqlite_runtime_check_rejects_missing_allocator_evidence(self):
        with resource_workspace.temporary(SOURCE, 'ios-sqlite-runtime-test-') as temporary:
            bundle = Path(temporary) / 'Fixture.app'
            resource_workspace.provider.mkdir(bundle, parents=True)
            resource_workspace.provider.write_bytes(bundle / 'Info.plist', plistlib.dumps({'CFBundleExecutable': 'Fixture'}))
            resource_workspace.provider.write_bytes(bundle / 'Fixture', b'fixture')
            for symbols in ('', '                 (undefined) external _sqlite3Malloc\n'):
                with self.subTest(symbols=symbols), \
                     patch.object(ios_sqlite_runtime.subprocess, 'run', return_value=SimpleNamespace(stdout=symbols)):
                    with self.assertRaisesRegex(ValueError, 'SQLite allocator definition is not visible'):
                        ios_sqlite_runtime.verify(bundle)

    def test_framework_qt_runtime_check_rejects_private_core_copy(self):
        with resource_workspace.temporary(SOURCE, 'ios-qt-runtime-test-') as temporary:
            bundle = Path(temporary) / 'Fixture.app'
            framework = bundle / 'Frameworks' / 'Adapter.framework'
            resource_workspace.provider.mkdir(framework, parents=True)
            resource_workspace.provider.write_bytes(framework / 'Adapter', b'fixture')
            defined = '0000000000001000 (__TEXT,__text) non-external __ZN7QThread13currentThreadEv\n'
            undefined = '                 (undefined) external __ZN7QThread13currentThreadEv\n'
            with patch.object(ios_qt_runtime.subprocess, 'run', return_value=SimpleNamespace(stdout=defined)):
                with self.assertRaisesRegex(ValueError, 'Adapter.framework'):
                    ios_qt_runtime.verify(bundle)
            with patch.object(ios_qt_runtime.subprocess, 'run', return_value=SimpleNamespace(stdout=undefined)):
                ios_qt_runtime.verify(bundle)

    def test_container_is_installed_before_helper_configures(self):
        for mode in ('ios-device', 'ios-simulator'):
            plan = build_ios.commands(mode, Path('/Volumes/Storage/Qt/6.8.3'), '', 'Debug')
            container_install = next(i for i, step in enumerate(plan)
                                     if '--install' in step and 'iiSocietyContainer' in step[2])
            helper_index = next(i for i, step in enumerate(plan)
                                if '-S' in step and Path(step[step.index('-S') + 1]).name == 'iiSocietyHelper')
            self.assertLess(container_install, helper_index)
            prefix = build_ios.PRODUCT / 'resources/dependencies/ios' / mode
            self.assertIn(f'-DiiSocietyContainer_DIR={prefix}/lib/cmake/iiSocietyContainer', plan[helper_index])
            account_install = next(i for i, step in enumerate(plan)
                                   if '--install' in step and 'iiAccountManager' in step[2])
            self.assertLess(account_install, helper_index)
            self.assertIn(f'-DiiAccountManager_DIR={prefix}/lib/cmake/iiAccountManager', plan[helper_index])
            host_install = next(i for i, step in enumerate(plan)
                                if '--install' in step and 'iiWebServer' in step[2])
            self.assertLess(host_install, helper_index)
            for dependency in ('iiSocietyContainer', 'iiWebServer'):
                self.assertIn(f'-D{dependency}_DIR={prefix}/lib/cmake/{dependency}', plan[helper_index])
            self.assertFalse(any('iiSocietySync' in option or 'iiSocietyMonitor' in option
                                 or 'iiSocietyGeneration' in option for step in plan for option in step))

    def test_command_line_tools_do_not_count_as_an_ios_sdk(self):
        with resource_workspace.temporary(SOURCE, 'ios-build-test-') as directory:
            qt = Path(directory)
            for name in ('ios/lib/cmake/Qt6/qt.toolchain.cmake', 'macos/lib/cmake/Qt6/Qt6Config.cmake',
                         'ios/plugins/sqldrivers/libqsqlite.a'):
                path = qt / name
                resource_workspace.provider.mkdir(path.parent, parents=True, exist_ok=True)
                resource_workspace.provider.write_bytes(path, b'')
            with patch.object(build_ios, 'probe', return_value=None):
                result = build_ios.preflight(qt, 'iphonesimulator', '')
            self.assertTrue(any('Full Xcode' in failure for failure in result['problems']))
            self.assertIsNone(result['sdkPath'])

    def test_presets_and_bootstrap_use_the_same_abi_and_storage_sdks(self):
        presets = json.loads((SOURCE / 'CMakePresets.json').read_text())['configurePresets']
        for mode, sdk in (('ios-device', 'iphoneos'), ('ios-simulator', 'iphonesimulator')):
            plan = build_ios.commands(mode, Path('/Volumes/Storage/Qt/6.8.3'), 'TESTTEAM', 'Debug')
            configurations = [step for step in plan if '-S' in step]
            self.assertEqual({Path(c[c.index('-S') + 1]).name for c in configurations},
                             {'LVRS', 'iiAccountManager', 'iiWebServer', 'iiSocietyContainer',
                              'iiSocietyHelper', 'iiPhotoLibrary', 'Society'})
            for command in configurations:
                self.assertIn(f'-DCMAKE_OSX_SYSROOT={sdk}', command)
                output = Path(command[command.index('-B') + 1])
                self.assertEqual(output.name, mode)
                self.assertEqual(output.parent.name, 'build')
                self.assertNotIn('/Users/', ' '.join(command))
            self.assertIn('-DLVRS_BUILD_SHARED_LIBS=OFF', configurations[0])
            account = next(c for c in configurations if Path(c[c.index('-S') + 1]).name == 'iiAccountManager')
            self.assertIn('-DIIACCOUNTMANAGER_BUILD_QUICK=ON', account)
            self.assertIn(f'-DLVRS_DIR={build_ios.PRODUCT / "resources/dependencies/ios" / mode}/lib/cmake/LVRS', account)
            variables = next(p['cacheVariables'] for p in presets if p['name'] == mode)
            self.assertEqual(variables['CMAKE_OSX_SYSROOT'], sdk)
            self.assertEqual({k for k in variables if k.startswith('ii')},
                             {'iiAccountManager_DIR', 'iiWebServer_DIR', 'iiSocietyContainer_DIR', 'iiSocietyHelper_DIR', 'iiPhotoLibrary_DIR'})
            hosting = next(c for c in configurations if Path(c[c.index('-S') + 1]).name == 'iiWebServer')
            self.assertIn('-DBUILD_SHARED_LIBS=OFF', hosting)
            self.assertIn(mode, variables['LVRS_DIR'])
            self.assertEqual(variables['CMAKE_PREFIX_PATH'], f'${{sourceDir}}/resources/dependencies/ios/{mode}')

    def test_preflight_check_reports_on_stdout_without_build_files(self):
        with resource_workspace.temporary(SOURCE, 'ios-preflight-test-') as temporary:
            project = Path(temporary) / 'project'
            resource_workspace.provider.mkdir(project)
            for problems, status in (([], 0), (['missing SDK'], 1)):
                with self.subTest(problems=problems):
                    output, errors = io.StringIO(), io.StringIO()
                    report = {'xcode': 'fixture', 'sdk': 'iphonesimulator',
                              'sdkPath': '/fixture/sdk', 'problems': problems}
                    with patch.object(build_ios, 'PRODUCT', project), \
                         patch.object(build_ios, 'preflight', return_value=report), \
                         patch.object(build_ios.sys, 'argv', ['build_ios.py', '--check']), \
                         patch.object(build_ios.subprocess, 'run') as run, \
                         contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors):
                        self.assertEqual(build_ios.main(), status)
                    self.assertEqual(json.loads(output.getvalue())['problems'], problems)
                    if problems:
                        self.assertIn('missing SDK', errors.getvalue())
                    self.assertFalse((project / 'build').exists())
                    run.assert_not_called()


if __name__ == '__main__':
    unittest.main()
