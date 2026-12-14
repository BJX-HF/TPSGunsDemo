"""Blender source for the port's original signalling and reactive pieces."""
from pathlib import Path
import math
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from vox import model, box, save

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
model('Alert',display=(0,720,0))
for i in range(4):
    for sign in (-1,1):
        box((0,(3-i)*sign*6,i*6),(4,6,6),'FFA657',.85)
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

# Film-facing motifs have coloured through-voxels. A turning slip or ring
# retains its artwork on the reverse side, with no translucent backplate.
def tiles(rows, palette, unit=2., depth=4., bottom=None):
    assert len({len(row) for row in rows}) == 1
    width = len(rows[0])
    z0 = -len(rows)*unit*.5 if bottom is None else bottom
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

model('ReturnSlip',display=(0,1080,0))
tiles([
    '.DDDDDDDDDDDDDDD.',
    'DDTTTTTTTTTTTTTDD',
    'DTMWPPPPPPPPPWMTD',
    'DTMMMWWWWWWWMMMTD',
    'DTPPTMMWWWMMTPPTD',
    'DTPPPTTMMMTTPPPTD',
    'DTPPPPTTMTTPPPPTD',
    'DTWWPPPTTTPPPWWTD',
    'DTWWWWWWWWWWWWWTD',
    'DDTTTTTTTTTTTTTDD',
    '.DDDDDDDDDDDDDDD.',
], {'D':('0B2B40',.018),'T':('097478',.04),'M':('23F2B6',.31),
    'W':('FFF9DD',.26),'P':('FFEAB5',.14)})

model('SunSeal',display=(0,1200,0))
def sun(y,z):
    # Four pores cut through the diagonal sectors. The open centre remains
    # transparent at every phase so the face and its stamps are visible.
    a,b=sorted((abs(y),abs(z)))
    r=math.hypot(a,b)
    if 25 <= b <= 32 and a <= (2 if b<29 else 1):
        return 'Y' if a<1 or b<27 else 'G'
    if a>0 and b-a<3: return '.'
    if 19.5 <= r < 25:
        if r>=24: return 'B'
        if r>=22: return 'G'
        if r>=20.7: return 'Y'
        return 'W'
    return '.'

tiles([''.join(sun(y,z) for y in range(-32,33)) for z in range(32,-33,-1)],
    {'B':('B44F0D',.024),'G':('FF811C',.20),'Y':('FFCA39',.36),'W':('FFF5C5',.54)})

model('RushWing',display=(0,1350,0))
wing=[
    '....DDD',
    '...DDIW',
    '..DIWWI',
    '.DIWICD',
    'DIWWDD.',
    'DIICD..',
    'DCCD...',
    '.DD....',
]
tiles([half[::-1]+'......'+half for half in wing],
    {'D':('143C6D',.035),'I':('72DDFD',.26),'W':('E8F9FF',.50),'C':('FF6A54',.16)})

model('TideCrest',display=(0,1470,0))
def crest(y,z):
    # One crest lives above the pivot. Instances can turn independently
    # around local X and keep clear gaps between adjacent arcs.
    d=abs(y)
    if (d,z) in {(19,50),(18,50),(14,53),(13,53),(6,54),(6,55)}: return 'W'
    if (d,z) in {(19,49),(14,52),(5,54)}: return 'M'
    h=round(math.sqrt(50**2-d*d))
    lip=2 if d in (8,9,16,17) else 1 if d in (7,10,15,18) else 0
    if z>h+lip or z<h-2: return '.'
    if z==h-2: return 'D'
    if z==h-1 or (lip and z==h): return 'M'
    return 'W'

tiles([''.join(crest(y,z) for y in range(-21,22)) for z in range(55,42,-1)],
    {'D':('08718C',.065),'M':('36EAC7',.28),'W':('CAFFF2',.50)},bottom=85.)


# One rigid spiral in Blender, with its pivot on the eye. A rendered instance
# spins about local Z. All corners stay inside a radius of 100 cm, so both
# smaller forks and enlarged currents can scale directly from the game.
model('Vortex', display=(0,1650,0))


def current(angle, radius, height, dims, tint, light):
    theta = math.radians(angle)
    box((radius*math.cos(theta), radius*math.sin(theta), height),
        dims, tint, light, rot=(0, 0, angle))


# The dark undersides of the broken water sheets also read over a bright deck.
# Keep real air between turns and through the eye rather than adding a shell.
for i in range(37):
    t = i / 36
    angle = i * 22.5 + 12.
    z = -83 + 162*t
    radius = 17 + 66*t**1.44 + 2*math.sin(i*.78)
    width = .427*radius
    depth = 7.4 + 3*t
    body = 9.5 + 3.5*t
    under = '164771' if i % 7 in (3, 4, 5) else '075485'
    fill = ['068CAF', '0EA4BD', '21CACB', '25DFCE', '42EBCA', '25DFCE',
            '0EA4BD', '068CAF'][(i + i//8) % 8]
    current(angle, radius, z-body*.5-2, (depth, width, 4), under, .032)
    current(angle, radius, z, (depth, width, body), fill, .17)
    if i % 8 in (1, 2, 3, 4) or i >= 33:
        current(angle, radius+1, z+body*.5+2.25, (depth-1, width*.93, 4.5),
                'C4FFF3' if i % 8 in (2, 3) or i == 36 else '58F3E0', .35)
    if i in (10, 11, 19, 23, 27, 28, 34):
        current(angle+3, radius+6, z+body*.5+10, (6, 7, 6), 'CBFFF5', .36)

# A second short torn edge balances the wide open lip. Its gaps are deliberate.
for i in range(7):
    angle = 117 + i * 18
    z = 53 + i*5
    radius = 78 + i*1.7
    current(angle, radius, z, (8, 26, 8), '167B9E' if i < 2 else '12CFC3', .17)
    if i in (2, 3, 4):
        current(angle, radius, z+6, (6, 23, 4), 'BEFFF1', .34)

save('Signals')
