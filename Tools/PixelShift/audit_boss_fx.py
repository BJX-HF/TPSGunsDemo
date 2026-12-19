"""Validate BossFX.blend against the UE voxel exchange, including in-world bounds.
Run in background from Blender 4.2 with BossFX.blend open. Does not render or save.
"""
import json
import math
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'SourceArt' / 'PixelShift'
EXPECTED = frozenset("""
BXWing BXRivet BXFuse BXStar BXWingRay BXRivetRay BXFuseRay BXStarRay BXCock BXFin BXMaul BXMeteor BXFinAim BXMaulAim BXMeteorAim BXLimit BXBlade BXBladeGuide BXBreaker BXBreakerGuide BXGate BXWingBreak BXRivetBreak BXFuseBreak BXStarBreak BXFinBreak BXMaulBreak BXMeteorBreak BXBladeBreak BXBreakerBreak
""".split())
FACES = ((0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2),
         (2, 6, 7, 3), (3, 7, 4, 0))
SHOTS = {'BXWing', 'BXRivet', 'BXFuse', 'BXStar'}
DROPS = {'BXFin', 'BXMaul', 'BXMeteor'}


def require(condition, *why):
    if not condition:
        raise ValueError(why)


def linear(c):
    v = c / 255.
    return v/12.92 if v <= .04045 else ((v+.055)/1.055)**2.4


def check(key, entry):
    item = bpy.data.objects[key]
    mesh = item.data
    blocks = entry['blocks']
    require(0 < len(blocks) <= 150, key, 'mesh cells')
    require(len(mesh.vertices) == len(blocks)*8 and len(mesh.polygons) == len(blocks)*6, key, 'topology')
    require(entry['pivot'] == [0,0,0] == list(item['shift_pivot']), key, 'pivot')
    require(tuple(item.scale) == (1,1,1) and tuple(item.rotation_euler) == (0,0,0), key, 'transform')
    require(len(mesh.materials)==1 and mesh.color_attributes.active_color.name=='ParcelRGB', key, 'surface')
    colour = mesh.color_attributes['ParcelRGB']
    require(colour.domain=='POINT' and colour.data_type=='FLOAT_COLOR', key, 'colour format')
    points = []
    unique = set()
    for i, b in enumerate(blocks):
        require(len(b)==26 and all(math.isfinite(v) for v in b[1:]), key, i, 'bad payload')
        require(0<=b[1]<=255 and len(b[0])==6, key, i, 'bad colour')
        require(tuple(b[2:]) not in unique, key, i, 'duplicated cell')
        unique.add(tuple(b[2:]))
        rgba = [linear(v) for v in bytes.fromhex(b[0])] + [b[1]/255.]
        cell = [Vector(b[j:j+3]) for j in range(2,26,3)]
        points.extend(cell)
        for j, p in enumerate(cell):
            v = mesh.vertices[i*8+j].co
            require(max(abs(k) for k in p-Vector((v.x,-v.y,v.z)))<.00053, key,i,j,'vertex')
            require(max(abs(k-a) for k,a in zip(colour.data[i*8+j].color,rgba))<1.e-5, key,i,j,'vertex colour')
        center = sum(cell,Vector())/8
        for j, face in enumerate(FACES):
            require(tuple(x-i*8 for x in mesh.polygons[i*6+j].vertices)==face, key,i,j,'winding')
            a,b1,c,d = (cell[k] for k in face)
            n = (d-a).cross(b1-a)
            require(n.length>.01 and n.normalized().dot(a-center)>.02, key,i,j,'normal/volume')
            require((a+c-b1-d).length<.004, key,i,j,'skewed face')
    x0,x1 = min(p.x for p in points),max(p.x for p in points)
    y0,y1 = min(p.y for p in points),max(p.y for p in points)
    z0,z1 = min(p.z for p in points),max(p.z for p in points)
    r = max(math.hypot(p.x,p.y) for p in points)
    if key in SHOTS:
        require(x1<=8.001 and x0>=-75 and max(abs(y0),y1,-z0,z1)<=27, key, 'cover clearance')
    if key.endswith('Ray') or key.endswith('Guide'):
        require(x0>=-50 and x1<=50,key,'unclipped ray')
    if key in DROPS:
        require(z0==0 and z1<150 and r<65,key,'landing plane')
    if key.endswith('Aim'):
        require(r*2.10<260 and z0>=0 and z1<=10,key,'formation inset')
    if key=='BXLimit':
        require(99.95<r<=100 and z0>-1 and z1<=2,key,'danger edge')
    if key in {'BXBlade','BXBreaker'}:
        require((x0,x1,y0,y1)==(-50,50,-50,50) and z0>=-2 and z1<60,key,'width/height')
        require(any(min(p.z for p in points[i:i+8])<=36<=max(p.z for p in points[i:i+8])
                    for i in range(0,len(points),8)),key,'no raised edge')
    if key=='BXGate':
        require(0<x0<x1<=44 and z0==0,key,'gate crossed into safe opening')
    if key.endswith('Break'):
        if key[:-5] in DROPS:
            require(r*1.25 < 260 and z0>=0,key,'impact outside footprint')
        else:
            require(x1<=0,key,'contact extended through wall')
    return len(blocks)


def main():
    require(Path(bpy.data.filepath).resolve()==(OUT/'BossFX.blend').resolve(),'wrong source file')
    raw=json.loads((OUT/'BossFX.json').read_bytes())
    require(raw['version']==1 and len(raw['meshes'])==len(EXPECTED)==30,'transfer schema')
    parts={e['name']:e for e in raw['meshes']}
    require(set(parts)==set(bpy.data.objects.keys())==EXPECTED,'missing or renamed FX')
    require(len({n.casefold() for n in parts})==len(parts),'case collision')
    require(len({json.dumps(e['blocks']) for e in parts.values()})==len(parts),'duplicated geometry')
    folders={OUT}
    for parent in ROOT.parents:
        if any(parent.glob('*.uproject')):
            folders.add(parent/'SourceArt'/'PixelShift')
            break
    for folder in folders:
        for f in folder.glob('*.json'):
            if f.stem=='BossFX':
                continue
            other={m['name'].casefold() for m in json.loads(f.read_bytes()).get('meshes',[])}
            require(not other.intersection(n.casefold() for n in parts),f,'key clash')
    sizes={n:check(n,e) for n,e in parts.items()}
    print('BossFX PASS | %d meshes | %d cuboids | %d triangles | %d largest mesh triangles' %
          (len(sizes),sum(sizes.values()),sum(sizes.values())*12,max(sizes.values())*12))


if __name__=='__main__':
    main()
