"""Temporary directory helper shared by the test suites."""

import os
import shutil
import tempfile
import time
import warnings
from pathlib import Path


class TemporaryDirectory:
    """tempfile.TemporaryDirectory creates its directory with mode 0700, which
    restricted Windows hosts refuse to the creating process; create it with a
    normal ACL and then tighten the mode."""

    def __init__(self, prefix="poko-test-"):
        self.name = str(
            Path(tempfile.gettempdir()) / f"{prefix}{os.getpid()}-{os.urandom(4).hex()}"
        )
        os.makedirs(self.name)
        try:
            os.chmod(self.name, 0o700)
        except OSError:
            shutil.rmtree(self.name, ignore_errors=True)
            raise

    def __enter__(self):
        return self.name

    def __exit__(self, *exception):
        self.cleanup()

    def cleanup(self):
        for attempt in range(4):
            try:
                shutil.rmtree(self.name)
                return
            except FileNotFoundError:
                return
            except OSError:
                time.sleep(0.1 * (2**attempt))
        shutil.rmtree(self.name, ignore_errors=True)
        if os.path.exists(self.name):
            warnings.warn(
                f"temp directory was not removed: {self.name}", ResourceWarning
            )
