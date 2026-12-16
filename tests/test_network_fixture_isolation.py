"""Verify network CTests cannot inherit a person's selected Society container."""

import json
from pathlib import Path
import subprocess
import sys
import unittest


BUILD = Path(sys.argv[1]).resolve()
TEST_ROOT = Path(sys.argv[2]).resolve()
CTEST = sys.argv[3]
sys.argv = [sys.argv[0]]


class NetworkFixtureIsolation(unittest.TestCase):
    def test_all_network_suites_use_only_the_test_owned_selection(self):
        result = subprocess.run(
            [CTEST, '--test-dir', str(BUILD), '--show-only=json-v1'],
            capture_output=True, text=True, check=True,
        )
        tests = {item['name']: item for item in json.loads(result.stdout)['tests']}
        required = {
            'Society.NetworkDrive', 'Society.ContainerSelectionReentrancy', 'Society.ContainerSelectionRecovery', 'Society.LanRelayFallback', 'Society.SharedRelayDiscovery', 'Society.ContainerAccountIsolation',
            'Society.DesktopPrivateNetwork', 'Society.AccountRegistrationIsolation', 'Society.ManagedRelayAuthRecovery',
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


if __name__ == '__main__':
    unittest.main()
