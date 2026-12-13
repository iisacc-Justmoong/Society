"""Keep the native application resource manifest buildable from a checkout."""

from pathlib import Path
import unittest
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "App/Society/Native/NativeAppsAssets.qrc"


class NativeAppsAssetsTest(unittest.TestCase):
    def test_manifest_inputs_exist_and_svg_files_are_valid(self):
        files = list(ET.parse(MANIFEST).iter("file"))
        aliases = {entry.get("alias") for entry in files}
        self.assertTrue({"screens.svg", "iPhoneDevice.svg", "nodesdataColumn.svg"} <= aliases)
        for entry in files:
            with self.subTest(alias=entry.get("alias")):
                source = (MANIFEST.parent / entry.text).resolve()
                self.assertTrue(source.is_relative_to(ROOT))
                self.assertTrue(source.is_file(), str(source))
                if source.suffix == ".svg":
                    self.assertEqual(ET.parse(source).getroot().tag, "{http://www.w3.org/2000/svg}svg")


if __name__ == "__main__":
    unittest.main()
