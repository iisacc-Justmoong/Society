"""Verify the account-only Windows startup fragment without starting an app."""

from pathlib import Path
import unittest
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
FRAGMENT = ROOT / "App/Daemon/platform/windows/StartupTask.appxmanifest.fragment.xml"
UAP5 = "http://schemas.microsoft.com/appx/manifest/uap/windows10/5"
UAP10 = "http://schemas.microsoft.com/appx/manifest/uap/windows10/10"


class WindowsStartupTaskContractTests(unittest.TestCase):
    """Keep the future packaged startup on the existing account sync path.

    These tests read the fragment only. They do not assemble, install, start,
    register, or certify an MSIX package on a Windows device.
    """

    def test_startup_passes_only_the_existing_sync_option(self):
        """A login task requests synchronization without credentials or URLs."""
        root = ET.parse(FRAGMENT).getroot()
        extensions = root.findall(f"{{{UAP5}}}Extension")
        self.assertEqual(len(extensions), 1)
        extension = extensions[0]
        self.assertEqual(extension.get("Category"), "windows.startupTask")
        self.assertEqual(extension.get("Executable"), "SocietyDaemon.exe")
        self.assertEqual(extension.get("EntryPoint"), "Windows.FullTrustApplication")
        self.assertEqual(extension.get(f"{{{UAP10}}}Parameters"), "--sync")
        task = extension.find(f"{{{UAP5}}}StartupTask")
        self.assertIsNotNone(task)
        self.assertEqual(task.get("TaskId"), "SocietyLicenseDaemon")
        self.assertEqual(task.get("Enabled"), "true")

    def test_sync_argument_survives_xml_fragment_composition(self):
        """Moving the extension into a package preserves its qualified option."""
        source = ET.parse(FRAGMENT).getroot()
        package_extensions = ET.Element("Extensions")
        package_extensions.extend(list(source))
        parsed = ET.fromstring(ET.tostring(package_extensions, encoding="utf-8"))
        extension = parsed.find(f"{{{UAP5}}}Extension")
        self.assertIsNotNone(extension)
        self.assertEqual(extension.get(f"{{{UAP10}}}Parameters"), "--sync")


if __name__ == "__main__":
    unittest.main()
