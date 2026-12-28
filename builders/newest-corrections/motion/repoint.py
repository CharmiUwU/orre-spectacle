"""Points of a body that were put right before a look was converted once more (repoint.json: look -> point -> bone and place in cm, the name of another point, or
nothing). All other corrections of points are made in the finished files (pointfix.py)."""
import json
from pathlib import Path

import points


def install():
    points.change(json.loads(Path(__file__).with_name('repoint.json').read_text(encoding='utf8')))
