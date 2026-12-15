"""Read-only Blender check of the Night Dispatch cast and its UE exchange.

Run from the project's root with Blender 4.2 in background mode, opening
SourceArt/PixelShift/Cast.blend before passing --python Tools/PixelShift/audit_cast.py.
Append -- fbx to export a mesh-only copy with display offsets removed.
Does not import vox.py (it opens a fresh authoring file) or modify the .blend.
"""
from collections import defaultdict
import json
import sys
from math import cos, hypot, radians, sin
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2] / "SourceArt" / "PixelShift"
FACES = ((0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1),
         (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0))
# Clear regions on the two mirrored surfaces. The test uses the whole
# rectangular area, including the spaces between individual pixels.
PLATES = {
    # body          x bounds        z bounds      |y|     colour
    "Falcon": ((-.4, 11.5), (8.85, 13.1), 6.700, "D92440"),
    "Gemini": ((.6, 11.54), (8.3, 15.8), 8.225, "FFC638"),
    "Tide": ((4.23, 13.63), (6.3, 15.7), 7.695, "178EA2"),
}


def axes(vectors):
    unique = []
    for v in vectors:
        if v.length_squared < 1.e-12:
            continue
        n = v.normalized()
        if all(abs(n.dot(u)) < .999999 for u in unique):
            unique.append(n)
    return unique


class Block:
    def __init__(self, label, data, pivot):
        self.label, self.rgb = label, data[0]
        self.points = [Vector(data[k:k + 3]) + pivot for k in range(2, 26, 3)]
        self.lo = tuple(map(min, zip(*self.points)))
        self.hi = tuple(map(max, zip(*self.points)))
        p = self.points
        self.edges = axes(p[b] - p[a] for f in FACES for a, b in zip(f, f[1:] + f[:1]))
        self.normals = axes((p[b] - p[a]).cross(p[d] - p[a]) for a, b, _, d in FACES)


def on_plate(name, pieces, side):
    """Reject any overlay whose bounds reach the uninterrupted central panel."""
    (xl, xh), (zl, zh), depth, colour = PLATES[name]
    hits = [p for p in pieces if p.hi[0] > xl and p.lo[0] < xh
            and p.hi[2] > zl and p.lo[2] < zh
            and max(side*p.hi[1], side*p.lo[1]) >= depth-.001]
    assert len(hits) == 1, (name, side, "unexpected overlay", [p.label for p in hits])
    item = hits[0]
    assert item.rgb == colour and item.label.startswith(name + "#"), item.label
    # The visible face is a trapezoid. Check containment at the window's
    # bottom and top. Its left and right boundaries interpolate linearly.
    verts = sorted([p for p in item.points if abs(side*p.y - depth) < .001],
                   key=lambda v: (v.z, v.x))
    assert len(verts) == 4, item.label
    a, b, c, d = verts
    assert a.z == b.z < zl < zh < c.z == d.z
    for z in (zl, zh):
        t = (z - a.z)/(c.z - a.z)
        assert a.lerp(c, t).x < xl < xh < b.lerp(d, t).x
    print(f"PLATE {name} {'L' if side < 0 else 'R'} {item.label} RGB={colour} overlays=0")


def intersects(a, b, epsilon):
    """Static contact estimate, including sloped graphic panels."""
    if any(a.lo[i] > b.hi[i]+epsilon or b.lo[i] > a.hi[i]+epsilon for i in (1, 2)):
        return False
    for n in a.normals + b.normals + axes(u.cross(v) for u in a.edges for v in b.edges):
        ad = [p.dot(n) for p in a.points]
        bd = [p.dot(n) for p in b.points]
        if max(ad)+epsilon < min(bd) or max(bd)+epsilon < min(ad):
            return False
    return True


def static_islands(pieces, epsilon=.04):
    ordered = sorted(pieces, key=lambda a: a.lo[0])
    roots = {item: {item} for item in ordered}
    for idx, a in enumerate(ordered):
        for b in ordered[idx+1:]:
            if b.lo[0] > a.hi[0]+epsilon:
                break
            if roots[a] is roots[b] or not intersects(a, b, epsilon):
                continue
            large, small = sorted((roots[a], roots[b]), key=len, reverse=True)
            large.update(small)
            for item in small:
                roots[item] = large
    return sorted({id(g): g for g in roots.values()}.values(), key=len, reverse=True)


def verify_coin_slot(name, pivot, blocks, body):
    """Bound the partial coin during any in-plane rotation at its authored centre.

    Uses ShiftCharge.cpp's maximum preview scale; the fully lit resting coin is
    checked separately because its stepped rim sits behind the fixed lip.
    """
    x, y, z = pivot
    assert x == 59.94 and z == 10 and y == (-6.39 if name.endswith("L") else 6.39)
    corners = [b[j:j+3] for b in blocks for j in range(2, 26, 3)]
    radius = .82 * max(hypot(v[1],v[2]) for v in corners)
    half_depth = .94 * max(abs(v[0]) for v in corners)
    directions = [(sin(radians(a)),cos(radians(a))) for a in range(0, 360, 30)]
    # For each intersecting X range, find a separating plane in the YZ
    # projection. A rotating disc always remains inside its bounding circle.
    clearance = min(max(min((q.y-y)*u + (q.z-z)*v for q in p.points)
                        for u,v in directions)
                    for p in body if p.label.startswith("Gemini#")
                    and p.lo[0] < x+half_depth and p.hi[0] > x-half_depth)
    assert radius < clearance, (name, radius, clearance)
    print(f"REASSEMBLY {name} max_radius={radius:.3f} free_radius>={clearance:.3f}")


def verify_shot(part, blocks):
    """All colour extends behind the flight point; light reads from both ends."""
    assert part["pivot"] == [0,0,0] and len(blocks) == 15
    assert max(b.hi[0] for b in blocks) == 0
    assert min(b.lo[0] for b in blocks) == -16
    assert round(max(b.hi[1] for b in blocks), 2) == 4.6
    assert max(b.hi[2] for b in blocks) == 3
    for axis in (1,2):
        for block in blocks:
            assert any(other.rgb == block.rgb and
                       all(other.lo[k] == (-block.hi[k] if k == axis else block.lo[k]) and
                           other.hi[k] == (-block.lo[k] if k == axis else block.hi[k])
                           for k in range(3)) for other in blocks), block.label
    core, = [b for b in blocks if b.lo[1] < 0 < b.hi[1] and b.lo[2] < 0 < b.hi[2]]
    assert core.hi[0] == 0 and core.lo[0] <= -12
    assert core.hi[1] >= 1.5 and core.hi[2] >= 1.1
    assert core.rgb == "F8FFFF" and max(row[1] for row in part["blocks"] if row[0] == core.rgb) >= 210
    tips = [b for b in blocks if b.lo[0] == -16]
    assert len(tips) == 2 and all(b.rgb == "D92440" for b in tips)
    print("MATCH Shot +X leading point, white core open fore and aft, two red tips")


def verify_tail_lights(parts):
    """The fixed rear counter must not inherit the moving front halo's pivot."""
    assert parts["Falcon_Signal"]["pivot"] == [-23.07, 0, 9.4]
    assert "Tide_Signal" not in parts
    for i in range(6):
        part = parts[f"Tide_Back{i}"]
        assert part["pivot"] == [-19.79, 0, 10.02]
        assert len(part["blocks"]) == 2
        angle = radians((5 - i) * 60)
        normal = Vector((-sin(angle), cos(angle)))
        tangent = Vector((cos(angle), sin(angle)))
        offsets = []
        for data in part["blocks"]:
            assert data[:2] == ["34ECD9", 92]
            # The light sits on the black tile, in front of its blue surround.
            assert min(data[2::3]) >= -.23 and max(data[2::3]) >= .26
            coords = [Vector((y, z)) for y, z in zip(data[3::3], data[4::3])]
            centre = sum(coords, Vector((0,0))) / 8
            assert 2.12 < centre.dot(normal) < 2.14
            assert max(abs(v.y) for v in coords) < 2.75
            offsets.append(round(centre.dot(tangent), 3))
        assert min(offsets) < -.47 and max(offsets) > .47
    print("MATCH Tide_Back0..5: six two-tile groups, first gap at top, last light upper right")


def verify_part(part, obj):
    geom, blocks = obj.data, part["blocks"]
    pivot = Vector(part["pivot"])
    offset = Vector(obj["shift_display"])
    assert (pivot - Vector(obj["shift_pivot"])).length < .0001, obj.name
    expected = pivot + offset
    expected.y *= -1
    assert (obj.location - expected).length < .0001, obj.name
    assert obj.parent is None and not obj.modifiers
    assert Vector(obj.rotation_euler).length < 1.e-6
    assert (obj.scale - Vector((1, 1, 1))).length < 1.e-6
    assert len(geom.vertices) == len(blocks)*8 and len(geom.polygons) == len(blocks)*6
    field = geom.color_attributes["ParcelRGB"]
    assert field.domain == "POINT" and field.data_type == "FLOAT_COLOR"
    for i, item in enumerate(blocks):
        label = f"{obj.name}#{i}"
        assert len(item) == 26
        center = Vector()
        for j in range(8):
            k = i*8 + j
            v = geom.vertices[k].co
            center += v * .125
            xyz = [round(p, 3) for p in (v.x, -v.y, v.z)]
            assert xyz == item[2+3*j:5+3*j], (label, k, xyz)
            color = field.data[k]
            rgb = bytes(round(t * 255) for t in color.color_srgb[:3]).hex().upper()
            assert rgb == item[0] and round(color.color[3]*255) == item[1], (label, k)
        for q, layout in enumerate(FACES):
            face = geom.polygons[i*6+q]
            assert tuple(v - i*8 for v in face.vertices) == layout, (label, q)
            assert face.normal.dot(face.center-center) > .001, (label, q)
        yield Block(label, item, pivot)


def export_fbx():
    """An optional exchange copy. The game importer reads the JSON directly."""
    if "--" not in sys.argv or "fbx" not in sys.argv[sys.argv.index("--")+1:]:
        return
    path = Path(bpy.data.filepath).with_suffix(".fbx")
    placed = {o:o.location.copy() for o in bpy.context.scene.objects if o.type == "MESH"}
    try:
        for obj in placed:
            x,y,z = obj["shift_pivot"]
            obj.location = (x,-y,z)
        bpy.context.view_layer.update()
        result = bpy.ops.export_scene.fbx(filepath=str(path), object_types={"MESH"},
                    bake_anim=False, use_custom_props=False, colors_type="SRGB",
                    axis_forward="-Y", axis_up="Z", apply_unit_scale=True)
        assert result == {"FINISHED"} and path.stat().st_size > 0
    finally:
        for obj,loc in placed.items():
            obj.location = loc
        bpy.context.view_layer.update()


def run():
    assert Path(bpy.data.filepath).resolve() == ROOT / "Cast.blend"
    manifest = json.loads((ROOT / "Cast.json").read_bytes())
    objects = {o.name: o for o in bpy.context.scene.objects if o.type == "MESH"}
    parts = {m["name"]: m for m in manifest["meshes"]}
    assert manifest["version"] == 1 and len(manifest["meshes"]) == len(parts) == 61
    assert set(objects) == set(parts)
    assert not bpy.data.libraries and abs(bpy.context.scene.unit_settings.scale_length-.01) < 1.e-6
    assert len({o.data.materials[0].name for o in objects.values()}) == 1
    groups = defaultdict(list)
    for name, part in parts.items():
        root = name.partition("_")[0]
        assert parts[root]["pivot"] == [0, 0, 0]
        assert tuple(objects[name]["shift_display"]) == tuple(objects[root]["shift_display"])
        groups[root].extend(verify_part(part, objects[name]))
    assert groups.keys() == {"Runner", "Bee", "Rush", "Whale", "Crab", "Boss",
                             "Falcon", "Gemini", "Tide", "Shot", "Coin"}
    count = sum(len(g) for g in groups.values())
    print(f"MATCH meshes={len(objects)} groups={len(groups)} blocks={count} "
          f"vertices={count*8} outward_quads={count*6}")
    for name, pieces in groups.items():
        islands = static_islands(pieces)
        dims = [round(max(p.hi[i] for p in pieces)-min(p.lo[i] for p in pieces),3) for i in range(3)]
        print(f"GROUP {name} blocks={len(pieces)} size={dims} islands@0.04={len(islands)}")
        # The current line-up intentionally has no loose decorations at rest.
        # Print the IDs of any loose blocks before reporting a regression.
        for island in islands[1:]:
            print("    DETACHED", len(island), sorted(item.label for item in island)[:6])
        assert len(islands) == 1, (name, "detached decoration at rest")
        if name in PLATES:
            for side in (-1,1):
                on_plate(name, pieces, side)
    verify_shot(parts["Shot"],groups["Shot"])
    verify_tail_lights(parts)
    for name in ("Gemini_SunL", "Gemini_SunR"):
        coin, copy = parts["Coin"]["blocks"], parts[name]["blocks"]
        assert len(coin) == len(copy) == 88
        folds = [b for b in coin if b[0] == "662529"]
        assert len(folds) >= 12 and all(b[1] <= 3 for b in folds)
        # Distinct paper and fold values on both sides, including in flight.
        for side in (-1, 1):
            assert any(min(side*x for x in b[2::3]) > 1 for b in folds)
        for actual, model in zip(copy, coin):
            assert actual[:2] == model[:2]
            assert max(abs(a-b) for a,b in zip(actual[2:],model[2:])) < .0011
        verify_coin_slot(name, parts[name]['pivot'], copy, groups['Gemini'])
        print(f"MATCH {name} vs Coin, {len(coin)} blocks")
    print("PASS Cast.blend / Cast.json geometry, pivots, palette, glow, side panels and coin copies")


if __name__ == "__main__":
    run()
    export_fbx()
