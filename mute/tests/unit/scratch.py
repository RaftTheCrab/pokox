"""Scratch directories for the Mute golden tests.

tempfile.TemporaryDirectory creates its directory with mode 0700. On the team's
Windows machines that mode leaves the new directory unwritable, so a test that
stages a file in it dies with PermissionError instead of comparing goldens.
These directories are created with the default mode and behave the same way.
"""
import os
import shutil
import tempfile
import uuid


class Workspace:
    def __init__(self, prefix='poko-test-'):
        safe = ''.join(c if c.isalnum() or c in '-_.' else '-' for c in prefix)
        self.name = os.path.join(tempfile.gettempdir(), safe + uuid.uuid4().hex)
        os.makedirs(self.name)

    def __enter__(self):
        return self.name

    def __exit__(self, *exception):
        self.cleanup()

    def cleanup(self):
        shutil.rmtree(self.name, ignore_errors=True)


def workspace(prefix='poko-test-'):
    return Workspace(prefix)
