"""Core file and source checks. All generated data is local to the player."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PINS = {
    "ooz": ("https://github.com/powzix/ooz.git", "05038060aa68f9187ae9923b2388ca8db40e58d1"),
    "sse2neon": ("https://github.com/DLTcollab/sse2neon.git", "2272251cc3ad9cba8b8c47c4065811cfb396b802"),
    "bcdec": ("https://github.com/iOrange/bcdec.git", "80859ed3b7afb1c527a2a99d70c61457bea72d0c"),
    "launcher": ("https://github.com/chasem-dev/orre-launcher.git", "98673953f381d5bf8d90f70690c7859244904a2f"),
    "port": ("https://git.softwareauralabs.com/chase/pokemon-colosseum.git", "d15748a07d0208da94130954c825be93e7b5d83f"),
    "decomp": ("https://github.com/chasem-dev/Pokemon-XD-Decomp.git", "919b71308ac76bf788b5ad8b67c8f7830793eaf1")
}


def require(condition, reason):
    if not condition:
        raise ValueError(str(reason))


def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def write_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode='w', encoding='utf8', dir=path.parent, delete=False) as stream:
        json.dump(data, stream, indent=2, ensure_ascii=False)
        stream.write('\n')
    os.replace(stream.name, path)


def git(path, *args):
    return subprocess.check_output(['git', '-C', path, '-c', 'core.hooksPath=/dev/null', *args]).decode().strip()


def source(key, work, local=None):
    url, pin = PINS[key]
    path = work / 'sources' / (key + '-' + pin[:12])
    require(not path.is_symlink(), 'Refusing a linked cache directory.')
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=path.parent) as temp:
            repo = Path(temp) / 'repo'
            repo.mkdir()
            git(repo, 'init', '-q')
            git(repo, 'fetch', '-q', '--depth=1', '--no-tags', str(local or url), pin)
            git(repo, 'checkout', '-q', '--detach', pin)
            repo.rename(path)
    require(git(path, 'rev-parse', 'HEAD') == pin and not git(path, 'status', '--porcelain', '--ignored'),
            f'Changed {key} sources. Use a new work directory.')
    return path


def files(root):
    for path in sorted(root.rglob('*')):
        require(not path.is_symlink(), f'Linked file in output: {path}')
        if path.is_file():
            yield path.relative_to(root).as_posix(), path


def manifest(folder):
    return {name: sha(p) for name, p in files(folder) if name != 'SHA256SUMS'}


def seal(folder):
    hashes = manifest(folder)
    require(hashes, f'Empty output: {folder}')
    require(all(not set(name).intersection('\r\n') for name in hashes), 'Invalid filename')
    (folder / 'SHA256SUMS').write_text(''.join(f'{h}  {name}\n' for name, h in hashes.items()), encoding='utf8')


def verify(folder):
    listing = folder / 'SHA256SUMS'
    require(listing.is_file() and not listing.is_symlink(), 'Missing SHA256SUMS')
    wanted = {}
    for line in listing.read_text(encoding='utf8').splitlines():
        h, name = line.split('  ', 1)
        require(name not in wanted, 'Duplicate checksum entry')
        wanted[name] = h
    actual = manifest(folder)
    differences = sorted(k for k in wanted.keys() | actual.keys() if wanted.get(k) != actual.get(k))
    require(wanted and not differences, f'Checksum mismatch: {differences[:5]}')
    return len(actual)


def copy_dir(src, dest):
    require(not dest.exists() and not dest.is_symlink(), f'Choose a new location for {dest}')
    dest.parent.mkdir(parents=True, exist_ok=True)
    if sys.platform == 'darwin' and src.stat().st_dev == dest.parent.stat().st_dev:
        subprocess.run(['/bin/cp', '-cR', src, dest], check=True)
    else:
        shutil.copytree(src, dest)
