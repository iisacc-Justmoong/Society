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
manifest_spec = importlib.util.spec_from_file_location('society_ios_sync_manifest', SOURCE / 'tools/prepare_ios_sync_manifest.py')
ios_sync_manifest = importlib.util.module_from_spec(manifest_spec)
manifest_spec.loader.exec_module(ios_sync_manifest)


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

    def test_sqlite_runtime_check_accepts_one_shared_framework_and_rejects_other_cores(self):
        with resource_workspace.temporary(SOURCE, 'ios-sqlite-runtime-test-') as temporary:
            bundle = Path(temporary) / 'Fixture.app'
            runtime = bundle / 'Frameworks' / 'iiFileProviderSQLite3.framework' / 'iiFileProviderSQLite3'
            adapter = bundle / 'Frameworks' / 'Adapter.framework' / 'Adapter'
            resource_workspace.provider.mkdir(runtime.parent, parents=True)
            resource_workspace.provider.mkdir(adapter.parent, parents=True)
            resource_workspace.provider.write_bytes(bundle / 'Info.plist', plistlib.dumps({'CFBundleExecutable': 'Fixture'}))
            for image in (bundle / 'Fixture', runtime, adapter):
                resource_workspace.provider.write_bytes(image, b'fixture')
            allocator = '0000000000001000 (__TEXT,__text) non-external _sqlite3Malloc\n'
            definition = '0000000000002000 (__TEXT,__text) external _sqlite3_open_v2\n'
            shared_import = '                 (undefined) external _sqlite3_open_v2 (from iiFileProviderSQLite3)\n'
            outputs = {bundle / 'Fixture': shared_import, runtime: allocator + definition, adapter: shared_import}

            def symbols(command, **_kwargs):
                return SimpleNamespace(stdout=outputs[Path(command[-1])])

            with patch.object(ios_sqlite_runtime.subprocess, 'run', side_effect=symbols):
                ios_sqlite_runtime.verify(bundle)
                outputs[adapter] = allocator + definition
                with self.assertRaisesRegex(ValueError, '2 SQLite cores'):
                    ios_sqlite_runtime.verify(bundle)
                outputs[adapter] = '                 (undefined) external _sqlite3_open_v2 (from libsqlite3)\n'
                with self.assertRaisesRegex(ValueError, 'does not bind'):
                    ios_sqlite_runtime.verify(bundle)
                outputs[bundle / 'Fixture'] = allocator + definition
                outputs[runtime] = ''
                with self.assertRaisesRegex(ValueError, 'External SQLite import'):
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

    def test_historical_builder_cannot_run_an_obsolete_build(self):
        with patch.object(build_ios.sys, 'argv', ['build_ios.py']), \
             patch.object(build_ios, 'preflight') as preflight, \
             patch.object(build_ios.subprocess, 'run') as run, \
             contextlib.redirect_stderr(io.StringIO()) as error:
            self.assertEqual(build_ios.main(), 2)
            self.assertIn('iiSDKBuilder', error.getvalue())
            preflight.assert_not_called()
            run.assert_not_called()


class IosSharedSqliteManifestTest(unittest.TestCase):
    """Exercise prefix selection with real fixture files and simulated nm output."""

    def fixture(self, directory):
        root = Path(directory)
        product = root / 'Society'
        resource_workspace.provider.mkdir(product / 'resources', parents=True)
        prefixes = {role: root / 'stages' / role for role in ios_sync_manifest.PACKAGES}
        for role, names in ios_sync_manifest.PACKAGES.items():
            for name in names:
                config = prefixes[role] / 'lib/cmake' / name / (name + 'Config.cmake')
                resource_workspace.provider.mkdir(config.parent, parents=True, exist_ok=True)
                resource_workspace.provider.write_bytes(config, b'# fixture')
        qt_features = prefixes['provider'] / 'lib/cmake/iiFileProviderSQLite3/iiFileProviderSQLite3Config.cmake'
        resource_workspace.provider.write_bytes(qt_features, b'set(iiFileProviderSQLite3_QT_FEATURES "ON")\n')
        files = (
            prefixes['provider'] / 'include/iiFileProvider/sqlite/sqlite3.h',
            prefixes['provider'] / 'lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3',
            prefixes['job'] / 'lib/iiJob.framework/iiJob',
            prefixes['project_manager'] / 'lib/iiProjectManagerSqlite.framework/iiProjectManagerSqlite',
        )
        for file in files:
            resource_workspace.provider.mkdir(file.parent, parents=True, exist_ok=True)
            resource_workspace.provider.write_bytes(file, b'fixture')
        source_id = b'2026-12-07 14:18:39 ' + b'a' * 64
        resource_workspace.provider.write_bytes(files[0], b'#define SQLITE_VERSION_NUMBER 3055000\n#define SQLITE_SOURCE_ID "' + source_id + b'"\n')
        options = (b'ENABLE_COLUMN_METADATA\0ENABLE_FTS3\0ENABLE_FTS3_PARENTHESIS\0'
                   b'ENABLE_FTS4\0ENABLE_FTS5\0ENABLE_GEOPOLY\0'
                   b'ENABLE_MATH_FUNCTIONS\0ENABLE_RTREE\0')
        resource_workspace.provider.write_bytes(files[1], b'fixture-' + source_id + b'\0' + options)
        old = {role: root / 'old' / role for role in prefixes}
        def package(role, name):
            return str(old[role] / 'lib/cmake' / name)
        original = {
            'schema': 1, 'mode': 'application', 'sdkRoot': str(root / 'SDK'),
            'app': {'name': 'Society', 'source': str(product), 'cache': {
                'iiFileProvider_DIR': package('provider', 'iiFileProvider'),
                'iiFileProviderNative_DIR': package('provider', 'iiFileProviderNative'),
                'iiJob_DIR': package('job', 'iiJob'),
                'iiProjectManager_DIR': package('project_manager', 'iiProjectManager'),
                'iiSocietyContainer_DIR': package('container', 'iiSocietyContainer'),
                'iiProjectManagerFileProvider_DIR': '/unrelated/project-bridge',
                'iiSDKCore_DIR': '/old/core', 'IISDKBUILDER_PACKAGE': 'ON'}},
            'sdks': [{'name': 'iiSDKCore', 'source': str(root / 'SDK/iiSDKCore'), 'cache': {}},
                     {'name': 'Bridge', 'source': str(root / 'SDK/Bridge'), 'cache': {
                         'iiFileProviderNative_DIR': package('provider', 'iiFileProviderNative'),
                         'iiJob_DIR': package('job', 'iiJob')}}],
            'configuration': 'Release', 'run': True, 'deploy': True,
            'kits': [{'id': 'ios-device-arm64', 'platform': 'ios',
                      'prefixes': [*(str(path) for path in old.values()), '/unrelated/prefix']}]}
        return product, prefixes, original, old

    @staticmethod
    def good_symbols(binary):
        if binary.name == 'iiFileProviderSQLite3':
            return ['0001 non-external _sqlite3Malloc', '0002 external _sqlite3_open_v2']
        return ['                 (undefined) external _sqlite3_exec (from iiFileProviderSQLite3)']

    def test_manifest_selects_staged_provider_throughout_without_changing_original(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, old = self.fixture(directory)
            before = json.loads(json.dumps(original))
            build = product / 'build/iiSDKBuilder/shared-test'
            with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols):
                result = ios_sync_manifest.prepare_manifest(original, product / 'resources', product, build, prefixes)
            self.assertEqual(original, before)
            cache = result['app']['cache']
            self.assertEqual(cache['iiFileProviderSQLite3_DIR'], str(prefixes['provider'] / 'lib/cmake/iiFileProviderSQLite3'))
            self.assertEqual(cache['iiJob_DIR'], str(prefixes['job'] / 'lib/cmake/iiJob'))
            self.assertEqual(cache['iiProjectManager_DIR'], str(prefixes['project_manager'] / 'lib/cmake/iiProjectManager'))
            self.assertEqual(cache['iiSocietyContainer_DIR'], str(prefixes['container'] / 'lib/cmake/iiSocietyContainer'))
            self.assertEqual(cache['SQLite3_INCLUDE_DIR'], str(prefixes['provider'] / 'include/iiFileProvider/sqlite'))
            self.assertEqual(cache['SQLite3_LIBRARY'], str(prefixes['provider'] / 'lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3'))
            self.assertEqual(cache['iiProjectManagerFileProvider_DIR'], '/unrelated/project-bridge')
            stage = build / 'kits/ios-device-arm64/Release/prefix'
            self.assertEqual(cache['iiSDKCore_DIR'], str(stage / 'iiSDKCore/lib/cmake/iiSDKCore'))
            self.assertEqual(cache['CMAKE_STAGING_PREFIX'], str(stage))
            self.assertEqual(result['sdks'][1]['cache']['iiJob_DIR'], cache['iiJob_DIR'])
            for role in old:
                self.assertNotIn(str(old[role]), result['kits'][0]['prefixes'])
                self.assertIn(str(prefixes[role]), result['kits'][0]['prefixes'])
            self.assertIn('/unrelated/prefix', result['kits'][0]['prefixes'])
            self.assertEqual(cache['IISDKBUILDER_PACKAGE'], 'OFF')
            self.assertEqual(cache['CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED'], 'NO')
            self.assertFalse(result['run'])
            self.assertFalse(result['deploy'])

    def test_preflight_rejects_wrong_or_invisible_sqlite_bindings(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            def check(symbols, expected):
                with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=symbols):
                    with self.assertRaisesRegex(ValueError, expected):
                        ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                           product / 'build/iiSDKBuilder/shared-test', prefixes)
            def system_sqlite(binary):
                if binary.name == 'iiJob':
                    return ['(undefined) external _sqlite3_exec (from libsqlite3)']
                return self.good_symbols(binary)
            check(system_sqlite, 'does not bind')
            def missing_provider(binary):
                return [] if binary.name == 'iiFileProviderSQLite3' else self.good_symbols(binary)
            check(missing_provider, 'no unique visible')
            def duplicate_core(binary):
                return ['0001 external _sqlite3_exec'] if binary.name == 'iiJob' else self.good_symbols(binary)
            check(duplicate_core, 'imports or definitions')
            def provider_imports_system(binary):
                if binary.name == 'iiFileProviderSQLite3':
                    return self.good_symbols(binary) + ['(undefined) external _sqlite3_exec (from libsqlite3)']
                return self.good_symbols(binary)
            check(provider_imports_system, 'imports another SQLite')

    def test_rejects_wrong_kit_and_build_location(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            with self.assertRaisesRegex(ValueError, 'inside Society/build'):
                ios_sync_manifest.prepare_manifest(original, product / 'resources', product, Path(directory) / 'elsewhere', prefixes)
            original['kits'][0]['platform'] = 'macos'
            with self.assertRaisesRegex(ValueError, 'iOS kit'):
                ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                   product / 'build/iiSDKBuilder/shared-test', prefixes)
            original['kits'][0]['platform'] = 'ios'
            original['sdks'].append({'name': 'iiJob', 'cache': {}})
            with self.assertRaisesRegex(ValueError, 'staged prefix'):
                ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                   product / 'build/iiSDKBuilder/shared-test', prefixes)
            original['sdks'].pop()
            original['projectBuildDirectory'] = True
            with self.assertRaisesRegex(ValueError, 'isolated build root'):
                ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                   product / 'build/iiSDKBuilder/shared-test', prefixes)

    def test_implicitly_selected_core_does_not_reuse_an_old_app_prefix(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            original['sdks'] = []
            build = product / 'build/iiSDKBuilder/shared-test'
            with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols):
                result = ios_sync_manifest.prepare_manifest(original, product / 'resources', product, build, prefixes)
            self.assertEqual(result['app']['cache']['iiSDKCore_DIR'],
                             str(build / 'kits/ios-device-arm64/Release/prefix/iiSDKCore/lib/cmake/iiSDKCore'))

    def test_rejects_old_or_mismatched_sqlite_header(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            header = prefixes['provider'] / 'include/iiFileProvider/sqlite/sqlite3.h'
            framework = prefixes['provider'] / 'lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3'
            with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols):
                resource_workspace.provider.write_bytes(framework, b'different SQLite source')
                with self.assertRaisesRegex(ValueError, 'source IDs do not match'):
                    ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                       product / 'build/iiSDKBuilder/shared-test', prefixes)
                resource_workspace.provider.write_bytes(header, b'#define SQLITE_VERSION_NUMBER 3049001\n#define SQLITE_SOURCE_ID "old"\n')
                with self.assertRaisesRegex(ValueError, 'WAL-fixed'):
                    ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                       product / 'build/iiSDKBuilder/shared-test', prefixes)

    def test_rejects_provider_without_qt_query_features(self):
        """A shared runtime must explicitly retain the Qt driver's query features."""
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            config = prefixes['provider'] / 'lib/cmake/iiFileProviderSQLite3/iiFileProviderSQLite3Config.cmake'
            resource_workspace.provider.write_bytes(config, b'set(iiFileProviderSQLite3_QT_FEATURES "OFF")\n')
            with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols):
                with self.assertRaisesRegex(ValueError, 'Qt query features'):
                    ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                       product / 'build/iiSDKBuilder/shared-test', prefixes)

    def test_rejects_feature_marker_when_runtime_lacks_query_capability(self):
        """A package marker alone cannot prove the staged binary has the feature."""
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            framework = prefixes['provider'] / 'lib/iiFileProviderSQLite3.framework/iiFileProviderSQLite3'
            resource_workspace.provider.write_bytes(framework, framework.read_bytes().replace(b'ENABLE_RTREE\0', b'MISSING_RTREE\0'))
            with patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols):
                with self.assertRaisesRegex(ValueError, 'visible Qt query feature'):
                    ios_sync_manifest.prepare_manifest(original, product / 'resources', product,
                                                       product / 'build/iiSDKBuilder/shared-test', prefixes)

    def test_output_creation_does_not_overwrite_an_existing_manifest(self):
        with resource_workspace.temporary(SOURCE, 'ios-shared-manifest-test-') as directory:
            product, prefixes, original, _ = self.fixture(directory)
            base = product / 'resources/base.json'
            output = product / 'resources/generated.json'
            resource_workspace.provider.write_bytes(base, json.dumps(original).encode())
            arguments = ['--base', str(base), '--build-root', str(product / 'build/iiSDKBuilder/shared-test'),
                         '--provider', str(prefixes['provider']), '--job', str(prefixes['job']),
                         '--project-manager', str(prefixes['project_manager']), '--container', str(prefixes['container']),
                         '--output', str(output)]
            with patch.object(ios_sync_manifest, 'PRODUCT', product), \
                 patch.object(ios_sync_manifest, '_symbol_lines', side_effect=self.good_symbols), \
                 contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(ios_sync_manifest.main(arguments), 0)
                first = output.read_bytes()
                self.assertEqual(ios_sync_manifest.main(arguments), 1)
                self.assertEqual(output.read_bytes(), first)


if __name__ == '__main__':
    unittest.main()
