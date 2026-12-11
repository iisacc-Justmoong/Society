"""Exercise the real helper entry point and inherited update lease on macOS."""

import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def main() -> None:
    executable, resources = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix="product-process-gate-", dir=resources.resolve()) as temporary:
        parent = Path(temporary) / "apps"
        parent.mkdir(mode=0o700)
        product = parent / "Society"
        directory = product / "Society.app/Contents/MacOS"
        directory.mkdir(parents=True)
        (product / ".iisdkbuilder-package").write_text("iiSDKBuilder product package\n")
        entry = directory / "SocietyContainerDaemon"
        shutil.copy2(executable, entry)
        # System binaries carry protected file flags that an ordinary user
        # cannot reproduce; the helper only needs executable bytes and mode.
        shutil.copy("/bin/sleep", directory / "SocietyContainerDaemon.real")
        process = subprocess.Popen([str(entry), "30"], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            gate = parent / ".iisacc-update/society"
            deadline = time.monotonic() + 30
            while not (gate / "active.lock").exists() and time.monotonic() < deadline:
                if process.poll() is not None:
                    raise AssertionError(f"helper exited before acquiring lease: {process.communicate()}")
                time.sleep(0.05)
            assert (gate / "active.lock").exists()
            with (gate / "active.lock").open("r+") as lock:
                while True:
                    try:
                        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                        fcntl.flock(lock, fcntl.LOCK_UN)
                    except BlockingIOError:
                        break
                    if process.poll() is not None or time.monotonic() >= deadline:
                        raise AssertionError("running helper did not retain its update lease")
                    time.sleep(0.05)
                (gate / "transaction").write_text("pending")
                blocked = subprocess.run([str(entry), "1"], capture_output=True, timeout=10)
                assert blocked.returncode != 0
                process.terminate()
                process.wait(timeout=10)
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)


if __name__ == "__main__":
    main()
