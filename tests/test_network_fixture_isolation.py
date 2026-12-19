"""Verify network CTests cannot inherit a person's selected Society container."""

import json
from pathlib import Path
import subprocess
import sys
import unittest


BUILD = Path(sys.argv[1]).resolve()
TEST_ROOT = Path(sys.argv[2]).resolve()
CTEST = sys.argv[3]
PROVIDER_RUNTIME = sys.argv[4] if len(sys.argv) > 4 else ''
CORE_RUNTIME = sys.argv[5] if len(sys.argv) > 5 else ''
sys.argv = [sys.argv[0]]


class NetworkFixtureIsolation(unittest.TestCase):
    def test_retirement_suites_use_only_test_owned_selection(self):
        """A retiring host must never exercise a person's selected storage."""
        result = subprocess.run(
            [CTEST, '--test-dir', str(BUILD), '--show-only=json-v1'],
            capture_output=True, text=True, check=True,
        )
        tests = {item['name']: item for item in json.loads(result.stdout)['tests']}
        for name in ('Society.LanHostAccountContainerIsolation',
                     'Society.HostTransportRetirement', 'Society.HostTransportReentrancy'):
            self.assertIn(name, tests)
            properties = {entry['name']: entry['value'] for entry in tests[name]['properties']}
            environment = dict(item.split('=', 1) for item in properties.get('ENVIRONMENT', []))
            self.assertEqual(environment.get('SOCIETY_CONTAINER_PATH'), '', name)
            for key in ('SOCIETY_STORAGE_SETTINGS_PATH', 'IISACC_SHARED_STORAGE_ROOT'):
                self.assertIn(key, environment, name)
                path = Path(environment[key])
                self.assertTrue(path.is_absolute() and path.resolve().is_relative_to(TEST_ROOT), f'{name}: {key}')
                self.assertNotEqual(path.resolve(), TEST_ROOT, f'{name}: {key}')

    def test_retirement_suites_use_the_selected_macos_core(self):
        """Exercise the Core selected by this build before any transitive rpath."""
        if sys.platform != 'darwin' or not CORE_RUNTIME:
            self.skipTest('The selected Core runtime is macOS-specific')
        result = subprocess.run(
            [CTEST, '--test-dir', str(BUILD), '--show-only=json-v1'],
            capture_output=True, text=True, check=True,
        )
        tests = {item['name']: item for item in json.loads(result.stdout)['tests']}
        expected = f'DYLD_LIBRARY_PATH=path_list_prepend:{CORE_RUNTIME}'
        for name in ('Society.LanHostAccountContainerIsolation',
                     'Society.HostTransportRetirement', 'Society.HostTransportReentrancy'):
            self.assertIn(name, tests)
            properties = {entry['name']: entry['value'] for entry in tests[name]['properties']}
            modifications = properties.get('ENVIRONMENT_MODIFICATION', [])
            self.assertIn(expected, modifications, name)
            if PROVIDER_RUNTIME:
                provider = f'DYLD_LIBRARY_PATH=path_list_prepend:{PROVIDER_RUNTIME}'
                self.assertIn(provider, modifications, name)
                self.assertGreater(modifications.index(expected), modifications.index(provider), name)

    def test_all_network_suites_use_only_the_test_owned_selection(self):
        result = subprocess.run(
            [CTEST, '--test-dir', str(BUILD), '--show-only=json-v1'],
            capture_output=True, text=True, check=True,
        )
        tests = {item['name']: item for item in json.loads(result.stdout)['tests']}
        required = {
            'Society.NetworkDrive', 'Society.ContainerSelectionReentrancy', 'Society.ContainerSelectionRecovery', 'Society.LanRelayFallback', 'Society.SharedRelayDiscovery', 'Society.ContainerAccountIsolation',
            'Society.DesktopPrivateNetwork', 'Society.AccountServiceRelayIntegration', 'Society.AccountRegistrationIsolation', 'Society.ManagedRelayAuthRecovery',
            'Society.ClientOnlyNetwork', 'Society.ClientManagedRelayDiscovery',
            'Society.PhotoLibraryIntegration', 'Society.DesktopPrivateNetworkSystemDiscovery',
        }
        self.assertFalse(required - tests.keys())
        optional = {'Society.DaemonPrivateNetworkSystemDiscovery'} & tests.keys()
        for name in sorted(required | optional):
            properties = {entry['name']: entry['value'] for entry in tests[name]['properties']}
            environment = dict(item.split('=', 1) for item in properties.get('ENVIRONMENT', []))
            self.assertEqual(environment.get('SOCIETY_CONTAINER_PATH'), '', name)
            for key in ('SOCIETY_STORAGE_SETTINGS_PATH', 'IISACC_SHARED_STORAGE_ROOT'):
                self.assertIn(key, environment, name)
                path = Path(environment[key])
                self.assertTrue(path.is_absolute() and path.resolve().is_relative_to(TEST_ROOT), f'{name}: {key}')
                self.assertNotEqual(path.resolve(), TEST_ROOT, f'{name}: {key}')

    def test_client_and_photo_suites_use_the_selected_macos_provider(self):
        if sys.platform != 'darwin' or not PROVIDER_RUNTIME:
            self.skipTest('The selected provider runtime is macOS-specific')
        result = subprocess.run(
            [CTEST, '--test-dir', str(BUILD), '--show-only=json-v1'],
            capture_output=True, text=True, check=True,
        )
        tests = {item['name']: item for item in json.loads(result.stdout)['tests']}
        expected = f'DYLD_LIBRARY_PATH=path_list_prepend:{PROVIDER_RUNTIME}'
        for name in ('Society.ClientOnlyNetwork', 'Society.ClientManagedRelayDiscovery',
                     'Society.PhotoLibraryIntegration'):
            self.assertIn(name, tests)
            properties = {entry['name']: entry['value'] for entry in tests[name]['properties']}
            self.assertIn(expected, properties.get('ENVIRONMENT_MODIFICATION', []), name)


if __name__ == '__main__':
    unittest.main()
