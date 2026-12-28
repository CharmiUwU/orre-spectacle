"""Finished parts of a stage, kept between runs, so that a stopped run goes on where it was."""
import hashlib
import json

from tools.common import files, sha


class Kept:
    """the name of every part holds a hash of all that it is made from: the converters, and what path() is told"""

    def __init__(self, folder, converters):
        self.folder, self.used = folder, set()
        self.code = [f'{root.name}/{name} {sha(path)}' for root in converters for name, path in files(root) if '__pycache__' not in name]

    def path(self, name, kind, *sources):
        token = hashlib.sha256(json.dumps([self.code, *sources]).encode()).hexdigest()[:16]
        path = self.folder / f'{name}-{token}.{kind}'
        self.used.add(path)
        return path

    def clean(self):
        """away with the parts of other sources"""
        for old in self.folder.iterdir():
            if old.is_file() and old not in self.used:
                old.unlink()
