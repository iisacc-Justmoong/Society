"""Verify that the iOS app enters native main instead of Qt's UIKit wrapper.

The caller supplies an already linked app binary. This read-only check does not
launch it or rely on private process state; an actual device test is separate.
"""

import re
import plistlib
import subprocess
import sys
from pathlib import Path


def command(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=90).stdout


def verify(binary):
    symbols = command("nm", "-nm", str(binary))
    main = re.search(r"^([0-9a-fA-F]+)\s+.*\bexternal _main$", symbols, re.MULTILINE)
    if not main:
        raise ValueError("native _main symbol is unavailable")
    commands = command("otool", "-l", str(binary))
    text = re.search(r"segname __TEXT\s+vmaddr (0x[0-9a-fA-F]+).*?fileoff (\d+)", commands, re.DOTALL)
    entry = re.search(r"cmd LC_MAIN\s+cmdsize \d+\s+entryoff (\d+)", commands)
    if not text or not entry:
        raise ValueError("Mach-O native entry information is unavailable")
    address = int(text.group(1), 16) + int(entry.group(1)) - int(text.group(2))
    if address != int(main.group(1), 16):
        raise ValueError("iOS executable does not enter native _main")
    with (binary.parent / "Info.plist").open("rb") as source:
        info = plistlib.load(source)
    manifest = info.get("UIApplicationSceneManifest", {})
    configurations = manifest.get("UISceneConfigurations", {}) if isinstance(manifest, dict) else {}
    scenes = configurations.get("UIWindowSceneSessionRoleApplication", []) if isinstance(configurations, dict) else []
    if not isinstance(scenes, list) or not any(
        isinstance(scene, dict) and scene.get("UISceneDelegateClassName") == "IIGUIIOSScene"
        for scene in scenes
    ):
        raise ValueError("iOS app does not configure the iiGUI window scene")


if __name__ == "__main__":
    try:
        if len(sys.argv) != 2:
            raise ValueError("usage: verify_ios_native_entry.py APP_EXECUTABLE")
        verify(Path(sys.argv[1]))
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)
    print("Verified iOS native _main entry and iiGUI scene")
