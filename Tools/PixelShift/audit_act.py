"""Verify the exported Port exchange without loading Blender or Unreal."""
import argparse
import json
from math import isfinite
from pathlib import Path


PORT = Path(__file__).resolve().parents[2] / "SourceArt/PixelShift/Port.json"
PREFIXES = ("Zone", "Act2Zone", "Act3Zone")


def require(valid, message):
    if not valid:
        raise ValueError(message)


def bounds(block):
    return tuple((min(block[i::3]), max(block[i::3])) for i in range(2, 5))


def audit(data):
    expected = {"Deck", "Wharf", "Horizon", "SealCrate"}
    expected.update(p + str(n) for p in (*PREFIXES, "Cargo") for n in range(1, 5))
    items = data["meshes"]
    require(data["version"] == 1, "Unsupported Port exchange")
    parts = {m["name"]: m["blocks"] for m in items}
    require(len(items) == len(parts), "Duplicate mesh name")
    require(set(parts) == expected, f"Wrong Port inventory: {expected ^ parts.keys()}")
    require(all(m["pivot"] == [0, 0, 0] for m in items), "Unexpected nonzero pivot")
    total = sum(map(len, parts.values()))
    require(total <= 30000, f"Port block budget exceeded: {total}")
    for name, blocks in parts.items():
        require(0 < len(blocks) <= 5500, f"{name} block count: {len(blocks)}")
        for i, b in enumerate(blocks):
            require(len(b) == 26 and 0 <= b[1] <= 255 and all(map(isfinite, b[2:])),
                    f"{name} malformed block {i}")
        boxes = [bounds(b) for b in blocks]
        extent = tuple((min(lo), max(hi)) for lo, hi in (zip(*axis) for axis in zip(*boxes)))
        if name == "Deck":
            require(extent[:2] == ((-1800, 1800), (-1600, 1600)) and extent[2][1] < 1,
                    f"Deck dimensions changed: {extent}")
            require(all(b[1] == 0 for b in blocks), "The play surface should only reflect light")
        if name in ("Deck", "Horizon", "Wharf"):
            unique = {tuple(b[2:]) for b in blocks}
            require(len(unique) == len(blocks), f"{name}: overlapping copies of the same block")
        if name == "SealCrate" or name.startswith("Cargo"):
            size = (190, 190, 190) if name == "SealCrate" else (500, 270, 255)
            x, y, z = size
            require(extent == ((-x/2, x/2), (-y/2, y/2), (0, z)), f"{name}: {extent}")
        if not name.startswith(PREFIXES):
            continue
        # Test entire block footprints so a thin bar with both ends outside still fails.
        inside = [(b, z1) for b, ((x0, x1), (y0, y1), (_, z1)) in zip(blocks, boxes)
                  if x0 < 1780 and x1 > -1780 and y0 < 1580 and y1 > -1580]
        top = max((z for _, z in inside), default=0)
        require(inside and top < 1.1, f"{name} missing or obstructed deck markings")
        require(all(b[0] != "E2B257" and b[1] == 0 for b, _ in inside),
                f"{name}: obsolete fixed supply bay or emissive paint on the playing surface")
        landmarks = [b for b in blocks if b[0] == "DC8864" and min(b[4::3]) > 2000]
        turbines = [b for b in blocks if b[0] == "9A88D2" and min(b[4::3]) > 450]
        require(bool(landmarks) == name.startswith("Act2"), f"{name} airship mismatch")
        require(bool(turbines) == name.startswith("Act3"), f"{name} rotor mismatch")
        print(f"{name:10} {len(blocks):5} blocks, floor max {top:.3f} cm")
    print(f"OK: {len(parts)} meshes, {total} blocks, 3 acts x 4 arenas")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exchange", type=Path, nargs="?", default=PORT)
    audit(json.loads(parser.parse_args().exchange.read_text(encoding="utf-8")))
