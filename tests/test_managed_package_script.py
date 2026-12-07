"""Compile and exercise the managed-install script without elevation or installers."""

import hashlib
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
AUTHORIZATION = ('with administrator privileges with prompt '
                 '"Society needs administrator permission to install the selected iisacc app."')


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_managed_package_script.py <test executable>")
    script = subprocess.run([sys.argv[1], "--script"], check=True, capture_output=True, text=True).stdout
    if script.count(AUTHORIZATION) != 1 or script.count("/usr/sbin/installer") != 1:
        raise AssertionError("Unexpected production authorization script")
    with tempfile.TemporaryDirectory(prefix=".managed-install-test-", dir=ROOT / "resources") as tmp:
        root = Path(tmp)
        subprocess.run(["/usr/bin/osacompile", "-o", str(root / "install.scpt"), "-e", script],
                       check=True, capture_output=True, text=True, timeout=30)
        marker = root / "installer-called"
        fake = root / "fake-installer"
        fake.write_text("#!/bin/sh\nprintf called > " + shlex.quote(str(marker)) + "\n", encoding="utf-8")
        fake.chmod(0o700)
        safe = (script.replace(AUTHORIZATION, "")
                .replace("/usr/sbin/installer", shlex.quote(str(fake)))
                .replace("/private/tmp/com.iisacc.society.XXXXXXXX", shlex.quote(str(root / "work.XXXXXXXX"))))
        package = root / "package ' ; $(touch SHOULD_NOT_EXIST).pkg"
        package.write_bytes(b"verified package fixture\n")
        checksum = hashlib.sha256(package.read_bytes()).hexdigest()
        system_target = root / "System.app"
        user_target = root / "User.app"

        def invoke(digest=checksum, size=None):
            return subprocess.run(["/usr/bin/osascript", "-e", safe, "--", str(package), digest,
                                   str(package.stat().st_size if size is None else size),
                                   str(system_target), str(user_target)], cwd=root,
                                  env={"PATH": "/usr/bin:/bin:/usr/sbin:/sbin"},
                                  capture_output=True, text=True, timeout=30)

        good = invoke()
        if good.returncode != 0 or good.stdout.strip() != "SOCIETY_INSTALL_SUCCEEDED" or not marker.is_file():
            raise AssertionError(f"Valid local fixture failed: {good.stderr}")
        if (root / "SHOULD_NOT_EXIST").exists():
            raise AssertionError("A package path was interpreted as shell code")
        marker.unlink()
        for bad in (invoke("0" * 64), invoke(size=package.stat().st_size + 1)):
            if bad.returncode == 0 or marker.exists():
                raise AssertionError("Changed package bytes or size reached the installer")
        system_target.mkdir()
        blocked = invoke()
        if blocked.returncode == 0 or marker.exists():
            raise AssertionError("An existing application was not protected")
        system_target.rmdir()
        user_target.symlink_to(root / "missing-target")
        blocked_link = invoke()
        if blocked_link.returncode == 0 or marker.exists():
            raise AssertionError("An existing symbolic link was not protected")
        if list(root.glob("work.*")):
            raise AssertionError("A temporary package copy was not cleaned up")


if __name__ == "__main__":
    main()
