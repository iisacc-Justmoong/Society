"""Verify Society leaves container directories to the file manager."""
import pathlib
import plistlib
import subprocess
import resource_workspace
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class ContainerFormatTests(unittest.TestCase):
    def test_generated_app_preserves_links_without_claiming_container_directories(self):
        with resource_workspace.temporary(ROOT, "container-format-input-") as folder, \
             resource_workspace.build(ROOT, "container-format-build-") as build:
            source = pathlib.Path(folder)
            resource_workspace.provider.write_text(source / "CMakeLists.txt",
                'cmake_minimum_required(VERSION 3.24)\n'
                'project(ContainerFormat NONE)\n'
                'set(APPLE TRUE)\n'
                'add_library(Society INTERFACE)\n'
                f'include("{ROOT / "cmake/ApplicationLinks.cmake"}")\n'
                'society_add_application_links(Society)\n'
            )
            subprocess.run(["cmake", "-S", str(source), "-B", str(build)],
                           check=True, capture_output=True, text=True)
            plist = plistlib.loads((build / "Society-ApplicationLinks.plist.in").read_bytes())
            self.assertEqual(plist["CFBundleURLTypes"][0]["CFBundleURLSchemes"], ["society"])
            for declaration in plist.get("UTExportedTypeDeclarations", []):
                self.assertNotEqual(declaration.get("UTTypeIdentifier"), "com.iisacc.society.container")
                tags = declaration.get("UTTypeTagSpecification", {})
                self.assertNotIn("societycontainer", tags.get("public.filename-extension", []))
            for document in plist.get("CFBundleDocumentTypes", []):
                self.assertNotIn("societycontainer", document.get("CFBundleTypeExtensions", []))
                self.assertNotIn("com.iisacc.society.container", document.get("LSItemContentTypes", []))


if __name__ == "__main__":
    unittest.main()
