"""Generate the item directory through the pinned Orre converter."""
from pathlib import Path
import json
import struct
import sys


def build(ctx):
    scripts = Path(ctx["launcher"]) / "scripts/3ds2pkx"
    sys.path.insert(0, str(scripts))
    import item_icons
    from rom3ds import Rom3DS
    with Rom3DS(ctx["usum"]) as rom:
        if rom.product_code != "CTR-P-A2AA":
            raise ValueError("Select Pokémon Ultra Sun (CTR-P-A2AA), not " + rom.product_code)
    target = Path(ctx["mods"]) / "items/item-icons"
    item_icons.main(ctx["usum"], str(target))
    icons = list(target.glob("*.png"))
    if len(icons) != 737 or (target / "item-icons-version.txt").read_text().strip() != "1":
        raise ValueError("Expected 737 icons and one version file from Ultra Sun.")
    for path in icons:
        with path.open("rb") as stream:
            header = stream.read(24)
        if header[:8] != bytes.fromhex("89504e470d0a1a0a") or struct.unpack(">II", header[16:24]) != (32, 32):
            raise ValueError(f"Invalid icon {path.name}")


if __name__ == "__main__":
    build(json.loads(Path(sys.argv[1]).read_text()))
