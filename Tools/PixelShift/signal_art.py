"""Blender source for the port's original signalling and reactive pieces."""
from pathlib import Path
import math
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from vox import model, box, save
from build_effects import make_effects

# Unit-size primitives are scaled to world dimensions by each effect.
model("Chip")
box((0,0,0),(1,1,1),'FFFAD7',.5)
model("DottedRing", display=(0,270,0))
model_n = 40
for i in range(model_n):
    theta = i * 360 / model_n
    x, y = math.cos(math.radians(theta)), math.sin(math.radians(theta))
    box((x*98,y*98,0),(3.6,12.7,1.6),'5FFFEF',.65,rot=(0,0,theta))
    if i % 5 == 0:
        box((x*91,y*91,0),(6,3,1.6),'FFFFFF',.6,rot=(0,0,theta))
model("Radius", display=(0,550,0))
for i in range(56):
    theta = i * 360 / 56
    x, y = math.cos(math.radians(theta)), math.sin(math.radians(theta))
    box((x*98,y*98,0),(3,11.15,1.0),'FF7435',.8,rot=(0,0,theta))
model('Glint',display=(0,830,0))
box((0,0,0),(7,7,7),'FFFFFF',1)
for i in range(3):
    for sign in (-1,1):
        pos=[0,0,0]
        pos[i]=sign*7
        size=[2.8,2.8,2.8]
        size[i]=7
        box(pos,size,'A4F3FE',.7)
model('Bolt',display=(0,930,0))
box((0,0,0),(23,20,20),'FF4059',.75,rot=(45,0,0))
box((10,0,0),(14,14,14),'FFF6C2',.95,rot=(45,0,0))
for angle in range(0,360,90):
    y, z=math.cos(math.radians(angle)), math.sin(math.radians(angle))
    box((-10,14*y,14*z),(24,5,5),'FF6837',.65)

# Through-voxels keep the rotating warning visible from either side.
def tiles(rows, palette, unit=2., depth=4.):
    assert len({len(row) for row in rows}) == 1
    width = len(rows[0])
    z0 = -len(rows)*unit*.5
    for iy,row in enumerate(reversed(rows)):
        left = 0
        while left < width:
            key = row[left]
            end = left+1
            while end<width and row[end]==key:
                end += 1
            if key!='.':
                rgb, light = palette[key]
                box((0,(left+end-width)*unit*.5,z0+(iy+.5)*unit),
                    (depth,(end-left)*unit,unit),rgb,light)
            left = end


# The hostile drop spins through both faces. Keep the fold and warning
# symmetric, with two warm bands on the edge when the face is out of view.
model('Mail',display=(0,1000,0))
tiles([
    '.DDDDDDDDDDDDDDDDDDDDD.',
    'DGGGGOOOOOGGGOOOOOGGGGD',
    'DWWORRRDDDDDDDDDRRROWWD',
    'RRWWORRDWWWWWWWDRROWWRR',
    'RRRWWORDDWWWWWDDROWWRRR',
    'RRRRWWODDWWWWWDDOWWRRRR',
    'ORRRRWWDDWWWWWDDWWRRRRO',
    'GRRRRRWDDWWWWWDDWRRRRRG',
    'GRRRRRSRDDWWWDDRSRRRRRG',
    'ORRRRSSRDDDDDDDRSSRRRRO',
    'RRRRSSRRDDDDDDDRRSSRRRR',
    'RRRSSRRRDDWWWDDRRRSSRRR',
    'RRSSRRRRDDWWWDDRRRRSSRR',
    'DSSRRRRRDDDDDDDRRRRRSSD',
    'DRRRRRRRRRRRRRRRRRRRRRD',
    '.DDDDDDDDDDDDDDDDDDDDD.',
], {'D':('421B31',.027), 'R':('EE273D',.33), 'O':('FF672D',.28),
    'G':('FFC441',.34), 'W':('FFF3C8',.36), 'S':('981D39',.10)},depth=9.)

from impact_fx import main_forms, make_impact

main_forms(model,box,tiles)
make_effects(model,box)
make_impact(model,box)
save('Signals')
