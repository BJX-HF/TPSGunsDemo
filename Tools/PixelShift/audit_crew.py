"""Read-only Blender 4.2 audit of the Crew source meshes and UE transfer data.

From the directory containing SourceArt and Tools, run
  blender -b --factory-startup --python-exit-code 1 -P Tools/PixelShift/audit_crew.py
The matching SourceArt/PixelShift/Crew.blend can also be opened before -P.
Append -- fbx to export a single mesh-only Crew.fbx in the source directory.
Append -- --strict-parts to require a single island per part as well as per
assembled model. Use -- --help for other options. Never import vox.py here.
"""
import argparse
from collections import defaultdict
import json
from math import isfinite
from pathlib import Path
import re
import sys

import bpy
from mathutils import Matrix, Vector


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "SourceArt" / "PixelShift"
BLEND = SOURCE / "Crew.blend"
FACES = ((0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1),
         (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0))


def check(condition, message):
    if not condition:
        raise ValueError(message)


def finite(values):
    return all(type(x) in (int, float) and isfinite(x) for x in values)


def unique_fields(pairs):
    result = {}
    for k, value in pairs:
        check(k not in result, f"Crew.json repeated field {k!r}")
        result[k] = value
    return result


def read_parts(path):
    data = json.loads(path.read_bytes(), object_pairs_hook=unique_fields)
    check(isinstance(data, dict) and type(data.get("version")) is int and
          data["version"] == 1, f"{path} expected version 1")
    rows = data.get("meshes")
    check(isinstance(rows, list) and rows, f"{path} empty or missing meshes")
    parts, keys = {}, {}
    for i, part in enumerate(rows):
        name = part.get("name") if isinstance(part, dict) else None
        check(isinstance(name, str) and re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", name)
              and not name.endswith("_") and name.casefold() != "none",
              f"meshes[{i}] invalid key {name!r}")
        key = name.casefold()  # UE FName and the release filesystem ignore case.
        check(key not in keys, f"duplicate key {name} vs {keys.get(key)}")
        keys[key] = name
        pivot = part.get("pivot")
        check(isinstance(pivot, list) and len(pivot) == 3 and finite(pivot),
              f"{name} invalid pivot {pivot!r}")
        check(isinstance(part.get("blocks"), list) and part["blocks"],
              f"{name} empty or missing blocks")
        parts[name] = part
    for name in parts:
        root = name.partition("_")[0]
        check(root in parts, f"{name} missing root {root}")
        check(parts[root]["pivot"] == [0, 0, 0], f"{root} root pivot must be zero")
    return parts


def check_depot(parts, extra_dirs):
    """The importer stores every group's FNames in the same depot map."""
    dirs = {SOURCE, *(p.resolve() for p in extra_dirs)}
    # A standalone staging tree may sit under Saved in the real project.
    for parent in ROOT.parents:
        if any(parent.glob("*.uproject")):
            dirs.add(parent / "SourceArt" / "PixelShift")
            break
    names = {name.casefold(): name for name in parts}
    scanned = []
    for folder in sorted(dirs):
        check(folder.is_dir(), f"depot directory missing {folder}")
        for source in sorted(folder.glob("*.json")):
            if source.name.casefold() == "crew.json":
                continue
            other = json.loads(source.read_bytes())
            if not isinstance(other, dict) or "meshes" not in other:
                continue
            for row in other["meshes"]:
                key = row["name"].casefold()
                check(key not in names,
                      f"Crew key {names.get(key)} conflicts with {source} / {row['name']}")
            scanned.append(f"{source.stem}({len(other['meshes'])})")
    print("DEPOT", " ".join(scanned) if scanned else "no other mesh manifests available")


def axes(directions):
    result = []
    for direction in directions:
        if direction.length_squared < 1.e-14:
            continue
        axis = direction.normalized()
        if all(axis.cross(prev).length_squared > 1.e-12 for prev in result):
            result.append(axis)
    return result


class Block:
    """One convex voxel or sloped panel in assembled UE coordinates, in cm."""

    def __init__(self, label, row, pivot):
        self.label, self.rgb, self.glow = label, row[0], row[1]
        p = [Vector(row[i:i+3]) for i in range(2, 26, 3)]
        center = sum(p, Vector()) / 8
        normals = []
        for q, (a, b, c, d) in enumerate(FACES):
            # The UE builder uses (D-A) x (B-A) and splits ABC, ACD.
            ab, ac, ad = (p[j]-p[a] for j in (b, c, d))
            normal = ad.cross(ab).normalized()
            where = f"{label} face {q}"
            check(normal.dot(p[a]-center) > 1.e-6, f"{where} flat or reversed UE face")
            for tri in (ac.cross(ab), ad.cross(ac)):
                check(tri.dot(normal) > 1.e-8, f"{where} collapsed or reversed UE triangle")
            # The exchange rounds each corner to 0.001 cm.
            check(abs(ac.dot(normal)) < .003 and
                  all((v-p[a]).dot(normal) < .003 for v in p),
                  f"{where} non-planar or non-convex block")
            normals.append(normal)
        self.normals = axes(normals)
        self.edges = axes(p[b]-p[a] for f in FACES for a, b in zip(f, f[1:]+f[:1]))
        self.points = [v + pivot for v in p]
        self.lo = tuple(map(min, zip(*self.points)))
        self.hi = tuple(map(max, zip(*self.points)))


def touches(a, b, gap):
    """SAT on face normals and edge cross products, including rotated parts."""
    if any(a.lo[k] > b.hi[k]+gap or b.lo[k] > a.hi[k]+gap for k in range(3)):
        return False
    for axis in a.normals + b.normals + axes(x.cross(y) for x in a.edges for y in b.edges):
        left = [p.dot(axis) for p in a.points]
        right = [p.dot(axis) for p in b.points]
        if max(left)+gap < min(right) or max(right)+gap < min(left):
            return False
    return True


def static_islands(blocks, gap):
    ordered = sorted(blocks, key=lambda b: b.lo[0])
    owner = {b: {b} for b in ordered}
    for i, a in enumerate(ordered):
        for j in range(i+1, len(ordered)):
            b = ordered[j]
            if b.lo[0] > a.hi[0]+gap:
                break
            if owner[a] is owner[b] or not touches(a, b, gap):
                continue
            large, small = sorted((owner[a], owner[b]), key=len, reverse=True)
            large.update(small)
            for block in small:
                owner[block] = large
    islands = {id(g): g for g in owner.values()}.values()
    return sorted(islands, key=lambda g: (-len(g), min(b.label for b in g)))


def verify_part(part, obj):
    name, rows, mesh = obj.name, part["blocks"], obj.data
    pivot = Vector(part["pivot"])
    for prop in ("shift_display", "shift_pivot"):
        check(prop in obj and len(obj[prop]) == 3 and finite(obj[prop]), f"{name} bad {prop}")
    check((pivot-Vector(obj["shift_pivot"])).length < .0001, f"{name} hinge mismatch")
    expected = pivot + Vector(obj["shift_display"])
    expected.y *= -1
    check((obj.location-expected).length < .0001 and
          (obj.matrix_world.translation-expected).length < .0001, f"{name} bad display position")
    check(all(v.length < 1.e-6 for v in obj.matrix_world.to_3x3()-Matrix.Identity(3)),
          f"{name} non-identity orientation or scale")
    check(obj.parent is None and not obj.modifiers and not obj.constraints and
          mesh.shape_keys is None and not obj.animation_data, f"{name} not an independent rigid part")
    check(len(mesh.vertices) == 8*len(rows) and len(mesh.edges) == 12*len(rows)
          and len(mesh.polygons) == 6*len(rows) and len(mesh.loops) == 24*len(rows),
          f"{name} unexpected vertex, edge, face or loop count")
    col = mesh.color_attributes.get("ParcelRGB")
    check(col is not None and col.domain == "POINT" and col.data_type == "FLOAT_COLOR"
          and mesh.color_attributes.active_color == col and len(col.data) == len(mesh.vertices),
          f"{name} expected active ParcelRGB FLOAT_COLOR per vertex")
    for i, row in enumerate(rows):
        label = f"{name}#{i}"
        check(isinstance(row, list) and len(row) == 26 and isinstance(row[0], str)
              and re.fullmatch(r"[0-9A-F]{6}", row[0]) and type(row[1]) is int
              and 0 <= row[1] <= 255 and finite(row[2:]), f"{label} invalid block record")
        center = Vector()
        for j in range(8):
            k = 8*i + j
            point = mesh.vertices[k].co
            center += point * .125
            xyz = [round(c, 3) for c in (point.x, -point.y, point.z)]
            check(xyz == row[2+3*j:5+3*j], f"{label} vertex {j} coordinate mismatch {xyz}")
            color = col.data[k]
            check(all(0 <= c <= 1 for c in color.color), f"{label} vertex {j} invalid RGBA")
            rgb = bytes(round(c*255) for c in color.color_srgb[:3]).hex().upper()
            glow = round(color.color[3]*255)
            check(rgb == row[0] and glow == row[1],
                  f"{label} vertex {j} RGB/glow {rgb}/{glow} vs {row[:2]}")
        for q, layout in enumerate(FACES):
            face = mesh.polygons[i*6+q]
            check(tuple(v-8*i for v in face.vertices) == layout, f"{label} face {q} winding")
            check(not face.use_smooth and face.area > 1.e-8 and
                  face.normal.dot(face.center-center) > 1.e-6,
                  f"{label} face {q} smooth, degenerate or inward")
        yield Block(label, row, pivot)


def bounds(blocks):
    lo = tuple(min(b.lo[i] for b in blocks) for i in range(3))
    hi = tuple(max(b.hi[i] for b in blocks) for i in range(3))
    return lo, hi


def describe(scope, name, blocks, gap, pivot=None):
    lo, hi = bounds(blocks)
    size = [round(b-a, 3) for a, b in zip(lo, hi)]
    islands = static_islands(blocks, gap)
    ident = f"pivot={pivot}" if pivot is not None else f"z_cm={lo[2]:.3f}..{hi[2]:.3f}"
    print(f"{scope} {name} {ident} size_cm={size} blocks={len(blocks)} "
          f"quads={6*len(blocks)} tris={12*len(blocks)} colors={len({b.rgb for b in blocks})} "
          f"glow={min(b.glow for b in blocks)}..{max(b.glow for b in blocks)} "
          f"islands@{gap:g}={len(islands)}")
    for island in islands[1:]:
        labels = sorted(b.label for b in island)
        print("   DETACHED", scope, name, len(labels), *labels)
    return len(islands)


def verify_design(parts, groups):
    """Cross-check the gameplay contract independently of the artist's rig manifest."""
    boss = {"Core": (134,0,208), "Crown": (-8,0,370), "Arm": (-5,162,297), "Claw": (43,254,186)}
    pivots = {
        "Skater": {"Wheel": (0,34,18), "Key": (-21,0,90)},
        "Fork": {"Foot": (-3,21,39), "Wing": (0,39,87)},
        "Ram": {"Foot": (-3,34,42), "Arm": (4,64,118), "Horn": (13,54,162)},
        "Press": boss, "Overlord": boss,
        "Drone": {"Wing": (-22.5,18,6.2)}, "Turret": {"Head": (0,0,38)},
        "SupplyHealth": {"Chute": (0,0,86)}, "SupplyShield": {"Chute": (0,0,86)},
        "SupplyBlast": {"Chute": (0,0,86)}, "SupplyPulse": {"Chute": (0,0,86)}
    }
    expected = {}
    for root, entries in pivots.items():
        expected[root] = (0,0,0)
        for key,(x,y,z) in entries.items():
            if y:
                expected[root+"_"+key+"L"] = (x,-y,z)
                expected[root+"_"+key+"R"] = (x,y,z)
            else:
                expected[root+"_"+key] = (x,y,z)
    check(set(groups) == set(pivots), "incorrect model set")
    check(set(parts) == set(expected) and len(parts) == 43, "unexpected Crew motion keys")
    by_part = defaultdict(list)
    for blocks in groups.values():
        for block in blocks:
            by_part[block.label.partition("#")[0]].append(block)
    for name,pivot in expected.items():
        check(tuple(parts[name]["pivot"]) == pivot, f"{name} expected pivot {pivot}")
    heights = {"Skater":110, "Fork":154, "Ram":214, "Press":486, "Overlord":486,
               "SupplyHealth":190, "SupplyShield":190, "SupplyBlast":190, "SupplyPulse":190, "Turret":119.5}
    for name,height in heights.items():
        lo,hi = bounds(groups[name])
        check(abs(lo[2]) < .001 and abs(hi[2]-height) < .001, f"{name} height {lo}..{hi}")
    for name in ("SupplyHealth", "SupplyShield", "SupplyBlast", "SupplyPulse"):
        lo,hi = bounds(by_part[name])
        check(lo == (-48,-48,0) and hi == (48,48,86), f"{name} box {lo}..{hi}")
    for name in ("Fork", "Ram", "Skater"):
        joint = "Wheel" if name == "Skater" else "Foot"
        for side in "LR":
            check(abs(bounds(by_part[name+"_"+joint+side])[0][2]) < .001, f"{name} ground contact")

    # Ray through the true gameplay point from the front, including any occluding trim.
    from mathutils.geometry import intersect_ray_tri
    def front(model, expected_mesh, xyz, direction=(1.,0.,0.)):
        n = Vector(direction).normalized()
        ray = Vector(xyz) + 1000*n
        hits = []
        for block in groups[model]:
            if direction == (1.,0.,0.) and any(
                xyz[i]<block.lo[i]-.002 or xyz[i]>block.hi[i]+.002 for i in (1,2)):
                continue
            p = block.points
            for a,b,c,d in FACES:
                for k,j in ((b,c),(c,d)):
                    v = intersect_ray_tri(p[a], p[k], p[j], -n, ray, True)
                    if v is not None:
                        hits.append(((v-Vector(xyz)).dot(n), block.label, block.glow))
        check(hits, f"{model} no surface on {xyz}")
        err,tag,glow = max(hits)
        check(abs(err)<.003 and tag.startswith(expected_mesh+"#") and glow >= 25,
              f"{model} point {xyz} hit {tag} error={err} glow={glow}")
        print(f"CONTACT {model} point={xyz} surface={tag} error_cm={err:.5f} glow={glow}")
    for name,xyz in (("Skater",(36,0,55)), ("Fork",(46,0,83)), ("Ram",(76,0,119)),
                     ("Drone",(0,0,0)), ("Turret",(38,0,74)),
                     ("Press",(141,0,208)), ("Overlord",(141,0,208))):
        suffix = "_Head" if name == "Turret" else "_Core" if name in ("Press","Overlord") else ""
        front(name, name+suffix, xyz)
    for s,side in ((-1,"L"), (1,"R")):
        front("Fork", "Fork_Wing"+side, (39.428,56.107*s,75), (.98480775,s*.17364818,0.))
    for name in ("Press","Overlord"):
        reduced = [b for b in groups[name] if not b.label.startswith(name+"_Core#")
                   and b.lo[1]<=0<=b.hi[1] and b.lo[2]<=208<=b.hi[2]]
        clear = 141-max(b.hi[0] for b in reduced)
        check(clear>12, f"{name} lamp buried at maximum inward travel")
        print(f"RECESS {name} core_clearance_cm={clear:.3f}")
    print("DESIGN 11 models, 43 exact pivots, ground contacts, 9 luminous surfaces, 4 landed boxes")


def audit(opts):
    if not bpy.data.filepath:
        check(bpy.app.background, "Open Crew.blend first in an interactive session")
        bpy.ops.wm.open_mainfile(filepath=str(BLEND), load_ui=False, use_scripts=False)
    check(Path(bpy.data.filepath).resolve() == BLEND, f"expected {BLEND}")
    scene = bpy.context.scene
    units = scene.unit_settings
    check(units.system == "METRIC" and units.length_unit == "CENTIMETERS"
          and abs(units.scale_length-.01) < 1.e-6, "expected metric centimetres")
    check(not bpy.data.libraries, "linked libraries in Crew.blend")
    parts = read_parts(SOURCE / "Crew.json")
    check_depot(parts, opts.depot)
    objects = {o.name: o for o in scene.objects if o.type == "MESH"}
    check(objects.keys() == parts.keys(), f"mesh mismatch: missing {parts.keys()-objects.keys()}, "
          f"extra {objects.keys()-parts.keys()}")
    check(all(len(o.data.materials) == 1 and o.data.materials[0] for o in objects.values())
          and len({o.data.materials[0] for o in objects.values()}) == 1,
          "expected one shared material")
    groups = defaultdict(list)
    loose, detached = [], []
    for name, part in parts.items():
        root = name.partition("_")[0]
        obj = objects[name]
        check(tuple(obj["shift_display"]) == tuple(objects[root]["shift_display"]),
              f"{name} display offset differs from {root}")
        blocks = list(verify_part(part, obj))
        groups[root].extend(blocks)
        if describe("PART", name, blocks, opts.gap, part["pivot"]) > 1:
            loose.append(name)
    for name, blocks in groups.items():
        if describe("GROUP", name, blocks, opts.gap) > 1:
            detached.append(name)
    count = sum(map(len, groups.values()))
    print(f"MATCH meshes={len(parts)} groups={len(groups)} blocks={count} "
          f"vertices={8*count} outward_quads={6*count} triangles={12*count} "
          f"multi_island_parts={len(loose)} disconnected_models={len(detached)}")
    check(not detached, f"detached blocks at rest in {detached}")
    check(not opts.strict_parts or not loose, f"disjoint parts {loose}")
    verify_design(parts, groups)
    return objects


def export_fbx(objects):
    """Keep authored hinges but remove all display spacing for exchange."""
    path = BLEND.with_suffix(".fbx")
    original = {o: o.location.copy() for o in objects.values()}
    try:
        for obj in original:
            x, y, z = obj["shift_pivot"]
            obj.location = (x, -y, z)
        bpy.context.view_layer.update()
        result = bpy.ops.export_scene.fbx(filepath=str(path), object_types={"MESH"},
                  bake_anim=False, use_custom_props=False, use_mesh_modifiers=False,
                  colors_type="SRGB", axis_forward="-Y", axis_up="Z", apply_unit_scale=True)
        check(result == {"FINISHED"} and path.stat().st_size > 0, f"export failed {path}")
        print("FBX", path, path.stat().st_size, "bytes")
    finally:
        for obj, position in original.items():
            obj.location = position
        bpy.context.view_layer.update()


def main():
    cli = argparse.ArgumentParser(prog="audit_crew.py", description=__doc__,
                                  formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument("export", nargs="?", choices=("fbx",), help="optional mesh-only export")
    cli.add_argument("--strict-parts", action="store_true", help="reject multi-island parts")
    cli.add_argument("--gap", type=float, default=.04, help="SAT contact tolerance in cm (0.04)")
    cli.add_argument("--depot", type=Path, action="append", default=[],
                     help="additional directory of mesh manifests for key collision checks")
    opts = cli.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    check(isfinite(opts.gap) and opts.gap >= 0, "gap must be finite and non-negative")
    objects = audit(opts)
    if opts.export == "fbx":
        export_fbx(objects)
    print("PASS Crew.blend / Crew.json rigid meshes, pivots, colors, glow and static contacts")


if __name__ == "__main__":
    main()
