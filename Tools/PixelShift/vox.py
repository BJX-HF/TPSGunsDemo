"""Blender block modeller and scene exchange for Pixel Shift.

All construction API coordinates are centimetres, +X front, +Y right, +Z up.
Each model becomes one Blender mesh. Its origin is its animation hinge.
The transfer file contains the actual evaluated mesh corners, not a recipe.
"""
from array import array
from pathlib import Path
from math import radians
import json
import re
import bpy
from mathutils import Vector, Euler

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "SourceArt" / "PixelShift"
OUT.mkdir(exist_ok=True, parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 0.01
scene.unit_settings.length_unit = "CENTIMETERS"
scene.view_settings.view_transform = 'AgX'
scene.world = bpy.data.worlds.new('Night Harbour')
scene.world.color = (.045, .077, .13)
VERSION = 1
_objects = {}
_active = None
# Outward winding after mirroring +Y.
_faces = [(0,1,2,3), (4,7,6,5), (0,4,5,1), (1,5,6,2), (2,6,7,3), (3,7,4,0)]
_signs = [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),
          (-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]
_mat = bpy.data.materials.new('Parcel • chroma & light')
_mat.use_nodes = True
_nodes = _mat.node_tree.nodes
_bsdf = _nodes.get('Principled BSDF')
_bsdf.inputs['Roughness'].default_value = 0.49
_bsdf.inputs['Metallic'].default_value = 0.08
_attr = _nodes.new('ShaderNodeVertexColor')
_attr.layer_name = 'ParcelRGB'
_attr.location = (-620, 220)
_mul = _nodes.new('ShaderNodeMath')
_mul.operation = 'MULTIPLY'
_mul.location = (-350, -130)
_mul.inputs[1].default_value = 6.0
_l = _mat.node_tree.links.new
_l(_attr.outputs['Color'], _bsdf.inputs['Base Color'])
_l(_attr.outputs['Color'], _bsdf.inputs['Emission Color'])
_l(_attr.outputs['Alpha'], _mul.inputs[0])
_l(_mul.outputs[0], _bsdf.inputs['Emission Strength'])


def _xyz(v):
    return (v[0], -v[1], v[2])


def _lin(c):
    c = c / 255.
    return (((c + 0.055) / 1.055) ** 2.4) if c > 0.04045 else c / 12.92


def _finish():
    global _active
    if _active is None:
        return
    obj, pivot, verts, colors, palette = _active
    if not verts:
        raise ValueError('Empty model: ' + obj.name)
    mesh = obj.data
    faces = [(i+a,i+b,i+c,i+d) for i in range(0,len(verts),8) for a,b,c,d in _faces]
    mesh.from_pydata(verts, [], faces)
    mesh.materials.append(_mat)
    col = mesh.color_attributes.new(name="ParcelRGB", type="FLOAT_COLOR", domain="POINT")
    col.data.foreach_set("color", colors)
    mesh.color_attributes.active_color = col
    mesh.update()
    _active = None


def model(name, pivot=(0,0,0), display=(0,0,0)):
    """Start a rigid part. Display offset is excluded on export."""
    global _active
    _finish()
    if not re.fullmatch('[A-Za-z][A-Za-z0-9_]*', name) or name in _objects:
        raise ValueError('Invalid or duplicate part: ' + repr(name))
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.location = _xyz(Vector(pivot) + Vector(display))
    obj["shift_pivot"] = list(pivot)
    obj["shift_display"] = list(display)
    palette = []
    _objects[name] = (obj, list(pivot), palette)
    _active = (obj, Vector(pivot), [], array('f'), palette)
    return obj


def box(center, dimensions, color, glow=0., rot=(0,0,0)):
    """Place a box, rotating about its own centre. XYZ angles in degrees."""
    if _active is None:
        raise RuntimeError("model() required")
    obj, pivot, verts, colors, palette = _active
    if min(dimensions) <= 0 or not (0 <= glow <= 1):
        raise ValueError((obj.name, center, dimensions, glow))
    rgb = color.lstrip('#').upper()
    if not re.fullmatch('[0-9A-F]{6}', rgb):
        raise ValueError(color)
    g = round(glow * 255.)
    lin = [_lin(c) for c in bytes.fromhex(rgb)] + [g/255.]
    colors.extend(lin * 8)
    palette.append((rgb, g))
    r = Euler(tuple(radians(a) for a in rot), 'XYZ').to_matrix()
    p = Vector(center) - pivot
    x,y,z = Vector(dimensions)*.5
    verts.extend(_xyz(p + r @ Vector((a*x,b*y,c*z))) for a,b,c in _signs)


def save(group):
    """Save artist-editable Blender geometry and a deterministic transfer file."""
    _finish()
    bpy.context.view_layer.update()
    parts = []
    for name,(obj,piv,pal) in _objects.items():
        m = obj.data
        if len(m.vertices) != len(pal)*8:
            raise ValueError(name)
        blocks = []
        for i, (rgb,g) in enumerate(pal):
            blocks.append([rgb, g] + [round(c,3) for j in range(8)
                                        for c in _xyz(m.vertices[8*i+j].co)])
        parts.append(dict(name=name, pivot=piv, blocks=blocks))
        print(f'{name:28s} {len(pal):6} boxes')
    for area in bpy.context.screen.areas if bpy.context.screen else []:
        if area.type == 'VIEW_3D':
            area.spaces.active.clip_end = 100000
            area.spaces.active.shading.color_type = 'VERTEX'
            area.spaces.active.region_3d.view_distance = 1600 if group == 'Cast' else 5300
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/f'{group}.blend'), compress=True)
    (OUT/f'{group}.json').write_text(
        json.dumps(dict(version=VERSION, meshes=parts), separators=(',',':')),
        encoding='utf-8')
    print('PIXEL SHIFT', group, len(parts), 'meshes exported')

def panel(bottom, top, y, depth, color, glow=.018):
    """Planar Y extrusion of a sloped graphic panel. The two input sections are
    (x_left, x_right, z). Preserve the same corner and face order used by box()."""
    a, b, z = bottom
    c, d, high = top
    if not a < b or not c < d or not z < high:
        raise ValueError((bottom, top))
    box((0,y,(z+high)/2), (1,depth,high-z), color, glow)
    _,pivot,verts,_,_ = _active
    for i, x in enumerate((a,b,b,a,c,d,d,c)):
        verts[i-8] = (x-pivot[0], *verts[i-8][1:])
