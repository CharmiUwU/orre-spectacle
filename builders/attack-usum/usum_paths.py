"""Puts the code this folder builds on where Python finds it: the readers of builders/usum and the launcher's model reader."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent


def prepare(ctx):
    """once, before any other module of this folder is imported"""
    folders = (HERE, HERE.parent / 'usum', Path(ctx['launcher']) / 'scripts/3ds2pkx')
    sys.path[:0] = [str(folder) for folder in folders if str(folder) not in sys.path]
