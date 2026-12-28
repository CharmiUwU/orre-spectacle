"""Read an arena archive of XD with the model importer: its scenes with every mesh in the world, in metres."""
import os
from importer.phases.extract.extract import extract_dat
from importer.phases.route.route import route_sections
from importer.phases.parse.parse import parse_sections
from importer.phases.describe.describe import describe_scene
from shared.helpers.logger import StubLogger


def load(path):
    raw = open(path, 'rb').read()
    opts = {"ik_hack": True, "verbose": False, "max_frame": 1000000000, "section_names": [], "filepath": path}
    out = []
    for entry in extract_dat(raw, os.path.basename(path), options=opts):
        dat = entry[0] if isinstance(entry, tuple) else getattr(entry, 'dat_bytes', entry)
        sm = route_sections(dat, game=None, logger=StubLogger())
        secs = parse_sections(dat, sm, opts, logger=StubLogger())
        out.append(describe_scene(secs, opts, logger=StubLogger()))
    return out
