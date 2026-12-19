"""Verify the actual Blender meshes. Pass -- plate for a studio render in Docs."""
from pathlib import Path
from math import hypot, radians
import json
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from audit_cast import export_fbx, verify_part
from build_effects import NAMES, check_effect
from impact_fx import CONTACT, check_contact

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'SourceArt' / 'PixelShift'
SCENE = bpy.context.scene


def check():
    assert Path(bpy.data.filepath).resolve() == SOURCE / 'Signals.blend'
    manifest = json.loads((SOURCE / 'Signals.json').read_bytes())
    items = {m['name']:m for m in manifest['meshes']}
    meshes = {o.name:o for o in SCENE.objects if o.type == 'MESH'}
    assert len(items) == len(manifest['meshes'])
    assert items.keys() == {'Chip','DottedRing','Radius','Glint','Bolt','Mail',
                            'SunSeal','RushWing','Vortex'} | NAMES | CONTACT
    assert items.keys() == meshes.keys()
    sizes = {'RushWing':(4,40,16), 'SunSeal':(4,130,130)}
    count = 0
    for name, part in items.items():
        blocks = list(verify_part(part, meshes[name]))
        count += len(blocks)
        check_effect(name, part, blocks)
        check_contact(name, part, blocks)
        if name == 'Vortex':
            assert part['pivot'] == [0,0,0]
            assert 90 <= len(blocks) <= 125
            assert len({b.rgb for b in blocks}) >= 10
            radii = [hypot(p.x,p.y) for b in blocks for p in b.points]
            assert min(radii) > 10 and 90 < max(radii) <= 100
            assert max(hypot(p.x,p.y) for b in blocks for p in b.points if p.z < -51) < 36
            assert -95 < min(b.lo[2] for b in blocks) < -85
            assert 85 < max(b.hi[2] for b in blocks) < 100
            print('MOTIF', name, len(blocks), 'tapered open spiral', min(radii), max(radii))
            continue
        if name == 'Mail':
            # A spinning warning must survive the half-turn. Each stripe is
            # one continuous solid from the front face to the rear face.
            assert tuple(meshes[name].dimensions) == (9,46,32)
            assert all(b.lo[0] == -4.5 and b.hi[0] == 4.5 for b in blocks)
            rows = {(b.lo[1], b.hi[1], b.lo[2], b.rgb) for b in blocks}
            assert all((-y1,-y0,z,tint) in rows for y0,y1,z,tint in rows)
            stripe = {b.lo[2]:b.rgb for b in blocks if b.lo[1] < 0 < b.hi[1]}
            light = sorted(k for k,rgb in stripe.items() if rgb=='FFF3C8')
            assert light == [-10,-8,-2,0,2,4,6,8], light
            print('MOTIF',name,len(blocks),'two matching warning faces and a detached dot')
            continue
        if name not in sizes:
            continue
        assert part['pivot'] == [0,0,0] and len({b.rgb for b in blocks}) >= 3
        assert all(b.lo[0] == -2 and b.hi[0] == 2 for b in blocks)
        assert tuple(meshes[name].dimensions) == sizes[name]
        if name == 'RushWing':
            assert all(b.hi[1] <= -6 or b.lo[1] >= 6 for b in blocks)
        if name == 'SunSeal':
            for b in blocks:
                # The nearest point on the YZ rectangle must leave the centre open.
                r2 = sum(max(0,b.lo[k],-b.hi[k])**2 for k in (1,2))
                assert r2 > 37**2, b.label
        print('MOTIF',name,len(blocks),'bounds',tuple(meshes[name].dimensions))
    print('PASS',len(items),'signals',count,'cuboids',count*8,'vertices')
    return meshes


def plate(meshes):
    # Frame the four authored motifs without changing the source .blend.
    for obj in meshes.values():
        obj.hide_render = True
    for name, y, scale in [('RushWing',-210,2.85),('SunSeal',-70,.91),
                           ('Vortex',70,.60),('Mail',210,2.42)]:
        obj = meshes[name]
        obj.hide_render = False
        obj.location = (0,-y,0)
        obj.scale = (scale,scale,scale)
        if name == 'Vortex':
            obj.rotation_euler.z = radians(33)
    camera = bpy.data.objects.new('Study', bpy.data.cameras.new('Study'))
    SCENE.collection.objects.link(camera)
    camera.location = (-1200,180,154)
    camera.rotation_euler = (-camera.location).to_track_quat('-Z','Y').to_euler()
    camera.data.type = 'ORTHO'
    camera.data.ortho_scale = 568
    camera.data.clip_end = 4000
    SCENE.camera = camera
    for loc, watt, color in [((-440,0,510),2800000,(1,.94,.79)),((80,-130,260),1100000,(.52,.82,1))]:
        spot = bpy.data.lights.new('Window','AREA')
        spot.shape = 'DISK'
        spot.energy,spot.color,spot.size = watt,color,410
        obj = bpy.data.objects.new('Window',spot)
        SCENE.collection.objects.link(obj)
        obj.location = Vector(loc)
        obj.rotation_euler = (-obj.location).to_track_quat('-Z','Y').to_euler()
    SCENE.world.use_nodes = True
    SCENE.world.node_tree.nodes.get('Background').inputs[0].default_value=(.009,.027,.059,1)
    SCENE.render.engine = 'CYCLES'
    SCENE.cycles.samples = 12
    SCENE.cycles.max_bounces = 2
    SCENE.cycles.use_denoising = True
    SCENE.render.threads_mode = 'FIXED'
    SCENE.render.threads = 4
    SCENE.render.image_settings.file_format = 'PNG'
    SCENE.render.image_settings.color_mode = 'RGB'
    SCENE.render.resolution_x,SCENE.render.resolution_y = 1800,464
    SCENE.render.resolution_percentage = 100
    SCENE.render.filepath = str(ROOT/'Docs'/'PixelShift'/'04-art'/'signals.png')
    bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    objects=check()
    export_fbx()
    if '--' in sys.argv and 'plate' in sys.argv[sys.argv.index('--')+1:]:
        plate(objects)
