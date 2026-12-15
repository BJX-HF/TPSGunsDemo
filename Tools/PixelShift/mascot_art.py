"""Night Shift Returns • original character & courier props, measured in cm.

Build in Blender 4.2 with --background --factory-startup --python-exit-code 1
--python Tools/PixelShift/mascot_art.py.  Use -- draft to iterate without
touching the exported geometry.  No textures, external models or generated
images. Only the objects made through part() enter the exchange file.
"""
import sys
from pathlib import Path
from math import radians, degrees, cos, sin
from contextlib import contextmanager

sys.path.insert(0, str(Path(__file__).resolve().parent))
from vox import model, box, save
import bpy
from mathutils import Vector, Matrix, Euler

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / 'Docs' / 'PixelShift' / '04-art'
TEMP = ROOT / 'Saved' / 'PixelShift' / 'Cast'
OPTIONS = sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
DRAFT = 'draft' in OPTIONS
DEST = TEMP if DRAFT else ART
DEST.mkdir(exist_ok=True, parents=True)
SIDES = [(-1, 'L'), (1, 'R')]
# The source scene is a physical-scale line-up, separate from the turntable shots.
HOME = dict(Runner=(214,207,0), Bee=(0,474,266), Rush=(0,-474,286),
            Whale=(0,475,0), Crab=(0,-475,0), Boss=(-180,0,48),
            Falcon=(380,113,12), Gemini=(380,39,12),
            Tide=(380,-38,12), Coin=(397,-118,23), Shot=(372,-118,23))
CAST = {}
_transform = Matrix.Identity(4)

# Common pads, scanner glass, ceramics, phosphors and warning lights.
INK = '10132B'
EDGE = '252542'
NAVY = '37385E'
SLATE = '55577A'
STEEL = '8CA4BE'
ICE = 'D6F7FF'
CREAM = 'FFF3D5'
IVORY = 'FFFDF5'
BONE = 'E3D7C2'
PINK = 'FF627E'
RED = 'F52A48'
RUBY = 'BB1838'
MAROON = '6D1E3D'
CORAL = 'FF634D'
GOLD = 'FFBB28'
SUN = 'FFE35C'
SKY = '3BDDEB'
MINT = '77FFE6'
TEAL = '13899D'
CYAN = '5CBFFF'
BLUE = '2B66C6'

def part(name, pivot=(0,0,0)):
    group = name.partition('_')[0]
    ob = model(name, pivot=pivot, display=HOME[group])
    CAST.setdefault(group, []).append(ob)
    return ob

@contextmanager
def turn(pivot, rx=0, ry=0, rz=0):
    global _transform
    old = _transform
    r = Euler(tuple(radians(a) for a in (rx,ry,rz)), 'XYZ')
    t = Matrix.Translation(pivot)
    _transform = old @ t @ r.to_matrix().to_4x4() @ t.inverted()
    try:
        yield
    finally:
        _transform = old

def b(x,y,z, dx,dy,dz, c, g=.022):
    """Every shape, including type, is editable box geometry."""
    p = _transform @ Vector((x,y,z))
    rot = tuple(degrees(a) for a in _transform.to_euler('XYZ'))
    box(tuple(p), (dx,dy,dz), c, glow=g, rot=rot)

def rect(x,y,z, dx,dy,dz, c, cut, axis=0, g=.022):
    """Extrude a chamfered pixel silhouette along X, Y or Z.

    cut can be a single square cut, or a sequence of (row height, inset)
    from the top/bottom towards the middle. Bands share no painted faces.
    """
    a = [x,y,z]
    d = [dx,dy,dz]
    u,v = ((1,2), (0,2), (0,1))[axis]
    cuts = [(cut,cut)] if isinstance(cut,(int,float)) else cut
    for height,inset in cuts:
        if height <= 0: continue
        for sign in (-1,1):
            centre, size = a[:], d[:]
            centre[v] += sign*(size[v]-height)/2
            size[v] = height
            size[u] -= inset*2
            b(*centre, *size, c, g)
        d[v] -= 2*height
    if d[v] > .001:
        b(*a, *d, c, g)

def disc(x,y,z, depth,r,c, axis=0, g=.022, steps=2):
    """Stepped bearings and hubs."""
    dim = [r*2]*3
    dim[axis] = depth
    profile = ([(.33*r,.33*r)] if steps == 1 else
               [(.19*r,.53*r),(.28*r,.2*r)] if steps == 2 else
               [(.10*r,.6*r),(.16*r,.34*r),(.23*r,.14*r)])
    rect(x,y,z,*dim,c,profile,axis,g)

def pixels(x,y,z, grid, palette, unit, depth, axis=0, flip=1, g=.022):
    """Merge equal colour runs of an original pixel drawing into relief."""
    cols = max(map(len, grid))
    rows = len(grid)
    u,v = ((1,2), (0,2), (0,1))[axis]
    done = set()
    for j,line in enumerate(grid):
        for i,code in enumerate(line):
            if (i,j) in done or code not in palette:
                continue
            w = 1
            while i+w < len(line) and line[i+w] == code and (i+w,j) not in done:
                w += 1
            h = 1
            while j+h < rows and grid[j+h][i:i+w] == code*w:
                h += 1
            for a in range(i,i+w):
                for k in range(j,j+h):
                    done.add((a,k))
            centre = [x,y,z]
            size = [depth]*3
            size[u],size[v] = w*unit,h*unit
            centre[u] += flip*(i + (w-cols)*.5)*unit
            centre[v] -= (j + (h-rows)*.5)*unit
            colour = palette[code]
            col,light = colour if isinstance(colour,tuple) else (colour,g)
            b(*centre,*size,col,light)

def post(x,y,z, u,axis=0,c=CREAM,fold=CORAL,light=.025):
    """Decorative envelope on the courier props."""
    pixels(x,y,z, ('WWWWWWWWW','WHWWWWWHW','WWHWWWHWW','WWWHWHWWW',
                   'WWWWHWWWW','WWWWWWWWW'), {'W':(c,light),'H':(fold,.038)},u,.55*u,axis)

def label(x,y,z, u,axis=0,colour=CREAM):
    """Shipping sticker and uneven barcode."""
    dims = [u*11,u*11,u*7]
    dims[axis] = u*.6
    b(x,y,z,*dims,colour)
    p = [x,y,z]
    p[axis] += (1 if p[axis] > 0 else -1)*u*.35
    pixels(*p, ('KKKK...RR','.......RR','K.KK.K.KK','K.KK.K.KK','K.KK.K.KK'),
          {'K':EDGE,'R':RED}, u,.22*u,axis)

def runner():
    """An express parcel that has grown two overlong packing-tape ears."""
    O,TOP,LIP,SHADE,CUT = 'FF7927','FFAB40','FFCB67','E24922','94283D'
    part('Runner')
    # Wrapped cube. The broad sealing tape continues over the lid and down the back.
    rect(-1,0,55,68,86,65,SHADE,6)
    rect(-1,0,58,66,90,56,O,5)
    rect(-2,0,28,60,71,16,CUT,5,2)
    rect(-3,0,29,58,73,9,TOP,4,2)
    rect(-2,0,83,72,92,14,CUT,5,2)
    rect(-2,0,87,75,94,12,O,6,2)
    rect(-2,0,94,67,84,6,TOP,5,2)
    b(-3,0,97.5,68,16,2,CREAM)
    b(-3,0,98.6,67,2,.6,BONE)
    b(-37,0,79,7,16,37,CREAM)
    b(-35.5,0,49,3,16,23,BONE)
    b(34,0,88,5,16,17,CREAM)
    b(35,0,93,6,9,4,IVORY)
    label(-36,-22,58,2.2)
    # A round folded-paper tail and sky blue courier scarf, visible in a turn.
    disc(-40,0,39,12,14,CREAM)
    disc(-47,0,40,6,10,IVORY,steps=1)
    rect(2,0,31,75,84,11,BLUE,6,2)
    rect(3,0,34,74,87,8,SKY,5,2)
    rect(5,0,38,72,85,3,MINT,5,2)
    b(-30,-42,33,17,12,14,CYAN)
    with turn((-34,-43,34),ry=17,rz=20):
        b(-62,-43,34,54,9,12,BLUE)
        b(-62,-48,37,50,2,7,SKY)
        b(-80,-48,34,5,3,12.8,CREAM)
        b(-90,-43,38,10,8,5,SKY)
    # Inset chocolate visor with pointed brows. The nose is a white scanning lamp.
    rect(34,0,61,9,85,53,CUT,[(5,10),(5,5)])
    rect(38,0,62,5,81,48,EDGE,7)
    rect(40,0,63,4,76,41,INK,6)
    rect(41.7,0,77,1,58,5,NAVY,2)
    for s,_ in SIDES:
        pixels(42.6,s*21,65, ('WW...','WWW..','WWWWW','.WWWW','.WWWW','.CCC.'),
              {'W':(IVORY,.62),'C':(MINT,.35)},3.55,2,flip=-s)
        b(42.6,s*27,50,2,9,4,PINK,.17)
        b(42.8,s*32.5,72,2,3,6,SLATE)
        # Stitched side tape with a bent packing arrow.
        b(5,s*45,62,17,2,27,TOP)
        pixels(6,s*46.2,68, ('..W..','.WWW.','WWWWW','..W..','..W..'),
              {'W':CREAM},2.6,1,1)
        b(-18,s*45.4,76,13,1.4,4,LIP)
        # Tiny angular sleeves and white paws poised for the next landing.
        disc(9,s*46,47,12,11,SHADE,1,steps=1)
        with turn((12,s*47,46),ry=24):
            rect(19,s*47,46,23,15,16,O,3)
            b(28,s*47,46,7,17.8,18.8,CUT)
            rect(36,s*47,46,12,17,18,CREAM,4)
            b(41,s*48,47,5,11,11,IVORY)
            b(40,s*41,50,6,6,6,BONE)
        b(-7,s*22,23,17,18,15,EDGE)
    pixels(43.4,0,60, ('.WWW.','WWWWW','.WWW.','..W..'),
          {'W':(IVORY,.96)},3.25,3.3)
    pixels(42.8,0,49, ('..C..','CC.CC'),{'C':(SKY,.5)},2.6,2.3)
    for s,name in SIDES:
        ear = (-8,s*24,94)
        part('Runner_Ear'+name,ear)
        with turn(ear,rx=-s*(12 if s==1 else 17),ry=-13 if s==1 else -21):
            disc(-8,s*24,98,19,9.5,CUT,1,steps=1)
            rect(-8,s*24,125,18,23,57,SHADE,5)
            rect(-6,s*24,127,17,24,56,O,5)
            rect(-4,s*24,129,15,22,55,TOP,5)
            rect(3.5,s*24,129,3,14,44,CREAM,3)
            rect(5,s*24,128,2,9,35,PINK,2,0,.18)
            b(6,s*24,136,1.7,5,13,'FFC6BA',.17)
            b(-5,s*24,106,19,25,6,O)
            b(5.5,s*24,106,3,17,5,GOLD,.18)
            if s < 0:
                b(-5,s*24,144,20,25,6,CREAM)
                b(6,s*24,144,3,17,6,RED)
            b(-12,s*24,140,5,15,11,LIP)
        foot = (-4,s*22,22)
        part('Runner_Foot'+name,foot)
        with turn(foot, rz=10*s):
            rect(3,s*22,4,43,30,8,EDGE,5,2)
            rect(3,s*22,7,45,32,6,CREAM,5,2)
            rect(2,s*22,13,42,31,10,RED,4,2)
            rect(-4,s*22,18,28,28,7,O,4,2)
            rect(18,s*22,12,17,31.5,9,IVORY,2,2)
            b(6,s*22,20,6,19,3,CREAM)
            b(-9,s*37,14,11,3,6,GOLD)
            b(21,s*22,17,7,19,2,RED)
            b(-4,s*15,2,31,5,3,SLATE)


def bee(rush=False):
    """Twin-wing CRT, addressable lens and a stepped, banded abdomen."""
    name = 'Rush' if rush else 'Bee'
    C,LO,HI,EDGE2 = ((RED, RUBY, 'FF725C', MAROON) if rush else
                      ('FFCA19','ED8420','FFE766','9E4C29'))
    lit = PINK if rush else SKY
    part(name)
    # The dark bands continue behind the TV. The little arrow tail points backwards.
    for x,r,w,c in [(-41,37,31,EDGE),(-57,33,18,C),(-70,27,12,INK),
                     (-82,21,13,LO),(-90,14,8,EDGE),(-96,7,8,STEEL)]:
        disc(x,0,42,w,r,c)
    rect(-95,0,42,12,27,9,CREAM,3,2)
    b(-103,0,42,7,9,7,CREAM)
    rect(0,0,46,64,102,75,EDGE2,10)
    rect(2,0,49,64,110,74,C,[(6,13),(7,5)])
    rect(1,0,85,53,85.5,6,HI,5,2)
    # The feet under the screen stay visible on a banked turn.
    for s,_ in SIDES:
        rect(1,s*27,8,22,17,16,EDGE,4)
        b(11,s*27,7,8,14,7,SLATE)
        disc(-4,s*55,46,9,22,EDGE2,1)
        disc(-4,s*59,46,8,19,EDGE,1)
        disc(-4,s*63,46,4,14,LO,1,steps=1)
        disc(-4,s*66,46,4,10,HI,1,steps=1)
        b(-4,s*68,46,11,3,5,EDGE)
        for i in (-1,0,1):
            b(19,s*55,37+i*7,12,2.8,3,EDGE)
        b(-3,s*54.8,68,29,2.8,4,HI)
        # Small feelers are a different colour from the larger flight vanes.
        with turn((8,s*24,87),rx=-s*31,ry=-12):
            b(8,s*24,93,7,8,19,EDGE)
            rect(8,s*24,103,13,15,14,EDGE,3)
            b(14,s*24,104,4,10,9,lit,.25)
            b(6,s*24,110,8,8,3,STEEL)
        b(-13,s*34,87.5,22,5,3,IVORY if rush else LO)
    rect(30,0,45,11,109,69,LO,9)
    rect(34,0,49,9,105,66,CREAM,10)
    rect(38,0,49,7,97,60,NAVY,9)
    rect(41,0,49,5,90,54,INK,8)
    # Smoked-glass lens. Four focus marks and an illuminated centre.
    disc(43.9,0,48,1.8,24,EDGE)
    disc(44.8,0,48,2,20,lit,g=.21)
    disc(45.6,0,48,2.8,16,INK)
    disc(47,0,48,2.5,11,IVORY,g=.93,steps=1)
    b(48.4,5,54,2,7,7,ICE,.92)
    b(47,12,62,3,6,6,IVORY,.54)
    for s,_ in SIDES:
        b(44.5,s*34,48,2.6,6,11,lit,.30)
        for k in (-1,1):
            b(44,s*30,48+k*15,2.5,10,3,CREAM,.18)
            b(44,s*34,48+k*12,2.5,3,6,CREAM,.18)
        b(29,s*44,76,15,10,9,HI)
    # The rush variant wears a real clipped shipping tab and a double racing stripe.
    if rush:
        for y in (11,23):
            b(2,y,88.3,52,6,1.5,IVORY)
            b(-24.6,y,82,3,6,10,IVORY)
        with turn((32,-46,69),rx=-13):
            b(33,-48,68,13,16,9,EDGE)
            rect(42,-53,53,6,25,41,MAROON,4)
            rect(45,-53,53,4,21,37,RED,3)
            b(47.7,-53,67,2,6,4,STEEL)
            pixels(47.9,-53,51, ('WW','WW','WW','..','..','WW'),
                  {'W':(IVORY,.4)},3.7,2)
    else:
        b(27,-32,85,20,10,5,GOLD)
        b(29,-32,88,12,6,3,IVORY)
    for s,side in SIDES:
        pivot=(-23, s*43, 63)
        part(name+'_Wing'+side,pivot)
        # Paired leaf-shaped flight panels with dark torn notches in between.
        with turn(pivot,ry=-10,rz=s*19):
            disc(-24,s*50,66,12,11,EDGE)
            disc(-17,s*50,66,6,8,HI,steps=1)
            upper = (
                '.........BBBBB..',
                '.......BBWWWWWB.',
                '......BWWWWWWWBB',
                '.....BWWWWWGGGGB',
                '....BWWWWGGGGGGB',
                '...BWWWGGGGGGGB.',
                '..BWWWGGGGGCCB..',
                '..BWWGGGGCCBB...',
                '.BWWGGGCCBB.....',
                '.BWGGCCBB.......',
                'BWGGCCB.........',
                'BGCCBB..........',
                'CBBB............')
            lower = ( '.....BBBBB.', '...BBWWWWWB', '.BBWWWWGGGB',
                      'BGGGGGGCCCB', '.BBCCCCBBB.', '...BBBB....')
            colours = {'B': ('B44970' if rush else '24729D',.05),
                       'C': (PINK if rush else SKY,.12),
                       'G': ('FFC3BE' if rush else '86EEFE',.12), 'W':(ICE,.19)}
            pixels(-25,s*83,90,upper,colours,4.6,6.5,flip=s)
            pixels(-25,s*75,54,lower,colours,4.8,6.5,flip=s)


# ---------------------------------------------------------------------------
def whale():
    """A sleepy rolling postbox. The rear fluke and side fins are folded mail."""
    V,LD,H,MID,LO = '8154E9','AF83FF','C69DFF','613DC6','422780'
    P,W = 'F6E9FF','CFBEEA'
    part('Whale')
    # A layered belly and the continuous purple arc around the drop slot.
    for z,h,x,l,w,cut,col in (
        (7,10,-6,77,102,16,LO), (15,10,-4,94,119,18,MID),
        (25,10,2,118,138,19,W), (36,12,3,131,152,22,P),
        (48,12,2,138,161,20,CREAM), (60,13,1,141,166,18,LD),
        (79,25,0,144,170,17,V), (107,31,0,139,166,16,V),
        (129,13,-2,132,157,16,MID),(138,6,-3,127,146,13,LO)):
        rect(x,0,z,l,w,h,col,cut,2)
    # The cyan inner tray becomes visible only when the lid lifts.
    rect(-2,0,142,114,128,5,INK,16,2)
    rect(1,0,144,92,104,4,TEAL,11,2)
    rect(1,0,146,84,93,3,INK,10,2)
    b(24,0,148,17,65,3,H)
    b(10,0,148,6,70,3,P)
    b(-58,0,145,19,118,13,NAVY)
    for x,z,l,w,h,col in [(-79,68,35,62,38,MID),(-100,75,24,46,26,V),
                          (-114,87,19,32,26,V),(-120,104,17,29,21,LD)]:
        rect(x,0,z,l,w,h,col,5)
    for s,_ in SIDES:
        with turn((-119,0,106),rx=s*24,rz=-s*11):
            rect(-122,s*26,109,24,56,24,V,6)
            rect(-124,s*32,117,21,59,15,LD,6)
            rect(-121,s*51,125,16,22,11,H,4)
            b(-134,s*32,112,6,31,6,P)
        rect(-24,s*81,106,54,6,34,LO,6,1)
        post(-24,s*85,106,4,1,P,MID)
        b(-20,s*83,83,41,5,5,LD)
        for i in range(3):
            b(-37+i*17,s*80,47,5,5,15,W)
        disc(8,s*82,63,18,20.5,MID,1)
        disc(8,s*88,63,10,16,LO,1,steps=1)
        rect(-5,s*40,7,72,21,14,EDGE,5,1)
        b(-7,s*51,9,40,3,6,LD)
    label(-70,33,109,3.3)
    # Inset windshield with sleepy eyes and red cheeks.
    rect(63,0,98,12,144,72,MID,[(6,17),(8,7)])
    rect(67,0,98,11,137,68,LD,[(6,16),(8,7)])
    rect(69,0,98,10,132,61,LO,[(7,16),(8,7)])
    rect(71,0,99,9,126,53,INK,[(6,14),(6,6)])
    b(75.6,0,121,1.6,83,5,NAVY)
    for s,_ in SIDES:
        pixels(76,s*38,102, ('.WWWWWW','WWWWWW.','WWWWWW.','.CCCC..'),
              {'W':(IVORY,.55),'C':(MINT,.39)},4.1,3.2,flip=s)
        b(77,s*46,86,4,16,6,PINK,.17)
        b(77,s*46,118,3,14,4,SLATE)
    b(75.6,0,96,1.6,32,20,MID)
    post(77,0,96,4,0,IVORY,MID,.84)
    # Lower mail slot with a letter sticking out, folded into a smile.
    rect(69,0,63,9,97,20,LO,5)
    rect(73,0,63,8,86,13,INK,4)
    with turn((76,0,60),ry=-28):
        rect(77,-5,51,5,48,21,P,4)
        b(80,11,55,2,10,7,CORAL)
        b(80,-15,53,2,17,3,MID)
        b(80,-15,48,2,11,2,SLATE)
    rect(72,0,71,12,96,7,H,3)
    for s,side in SIDES:
        pivot=(8,s*81,64)
        part('Whale_Fin'+side,pivot)
        with turn(pivot,rx=-s*37,rz=s*11):
            rect(10,s*102,63,35,46,19,MID,6,2)
            rect(10,s*116,61,38,37,16,V,6,2)
            rect(10,s*133,61,31,23,13,LD,6,2)
            b(10,s*128,62,34,7,17,P)
            b(10,s*117,70,26,7,4,H)
            b(6,s*108,72,20,7,4,LD)
    part('Whale_Lid',(-58,0,145))
    # A negative seam runs between the tray and the raised lip.
    rect(-1,0,148,136,157,11,MID,12,2)
    for z,h,l,w,cut,col in ((157,11,128,148,12,V),(167,10,119,132,11,V),
                            (176,8,110,111,10,LD),(183,6,100,88,8,LD),
                            (189,6,88,61,7,H)):
        rect(-4,0,z,l,w,h,col,cut,2)
    # A pick-up flag in lieu of a dorsal fin.
    disc(-9,-72,158,17,12,LO,1,steps=1)
    disc(-9,-80,158,10,8,CORAL,1,steps=1)
    b(-9,-81,176,8,6,39,RED)
    rect(4,-81,192,34,8,19,RED,3,1)
    b(10,-85,193,14,2,5,CREAM)
    b(4,-81,199,30,9,4,PINK)
    for s,_ in SIDES:
        disc(-56,s*69,146,12,10,LO,1,steps=1)
        disc(-56,s*75,146,6,7,GOLD,1,steps=1)
        b(55,s*46,156,14,15,8,H)
    rect(63,0,154,10,52,13,LO,4)
    rect(69,0,157,9,41,11,CREAM,4)
    b(74,0,157,3,20,5,GOLD)
    for x in (-18,-5,8):
        b(x,0,192,6,29,2,MID)
    b(-4,37,186,44,6,3,P)

def crab():
    """A shopping cart whose brakes have two opinions about right of way."""
    T,H,L,DEEP,SH = '11C6B7','69F9D2','228AA6','1A476A','285F84'
    part('Crab')
    # Split chassis. A transverse axle carries the two off-centre marked wheels.
    b(0,0,35,41,150,24,EDGE)
    rect(-5,0,52,128,118,44,DEEP,13,2)
    rect(-5,0,66,141,126,21,NAVY,11,2)
    rect(-4,0,72,142,136,15,L,12,2)
    rect(-6,0,92,133,130,33,T,10,2)
    rect(-6,0,112,135,137,12,H,9,2)
    rect(-5,0,119,119,119,7,DEEP,9,2)
    for s,_ in SIDES:
        # The angled cart handle leaves a large opening behind the two eyes.
        with turn((-53,s*52,95),ry=-24):
            b(-53,s*52,135,11,11,89,STEEL)
            b(-53,s*52,153,14,14,10,DEEP)
            b(-53,s*52,177,16,15,17,EDGE)
        b(-85,s*52,171,16,15,14,T)
        b(-85,s*43,171,17,8,16,RUBY)
        # Side rails, vertical slats and a folded gate.
        b(-20,s*59,123,76,7,20,DEEP)
        b(-17,s*61,138,91,10,9,H)
        b(-17,s*63,122,91,10,7,L)
        for x in (-52,-35,-18,-1,16):
            b(x,s*66,129,6,6,16,T)
        disc(22,s*68,88,14,19,DEEP,1)
        disc(22,s*74,88,10,14,GOLD,1,steps=1)
        disc(-44,s*67,93,6,12,L,1,steps=1)
        b(-45,s*70,93,13,3,5,H)
        # Raised periscopic eyes with squinting, overhanging top edges.
        b(38,s*34,122,18,17,31,DEEP)
        rect(38,s*34,128,24,23,11,GOLD,5,2)
        rect(40,s*34,149,36,44,40,L,7)
        rect(47,s*34,151,31,42,39,T,7)
        rect(58,s*34,151,15,39,36,EDGE,5)
        rect(63,s*34,151,9,34,29,INK,5)
        pixels(68,s*34,150, ('..WWW','.WWWW','WWWWW','WWWWW','.CCC.'),
              {'W':(IVORY,.55),'C':(MINT,.37)},4.3,3.5,flip=s)
        with turn((60,s*34,164),rx=s*12):
            rect(57,s*34,164,31,45,11,H,4)
            b(67,s*48,167,10,10,6,CREAM)
        # Low mudguard and the suspension shoe.
        rect(0,s*69,75,66,39,12,DEEP,6,2)
        rect(-1,s*69,80,67,41,10,T,6,2)
    b(-85,0,171,15,87,15,CORAL)
    b(-83,0,178,10,72,4,'FF9D52')
    b(-85,0,171,16,26,16,RED)
    # Basket carries an actual parcel.
    b(-35,0,131,42,62,27,'EC814A')
    b(-35,0,145,43,16,3,CREAM)
    b(-56,0,133,2,16,25,CREAM)
    b(-58,0,130,8,122,8,T)
    label(-74,0,94,4.6)
    b(-75,0,67,8,88,8,H)
    # Heavy ram-shaped chin, reflectors, exposed mail scanner and fangs.
    rect(58,0,93,17,116,60,L,10)
    rect(63,0,95,10,105,54,H,9)
    rect(67,0,94,9,98,48,DEEP,8)
    rect(70,0,94,8,90,42,INK,7)
    b(74.3,0,95,1.8,37,24,TEAL)
    post(76,0,95,4.6,0,IVORY,TEAL,.9)
    for s,_ in SIDES:
        for i in range(2):
            b(75,s*34,90+i*10,5,12,5,GOLD,.21)
        b(58,s*48,59,23,14,23,L)
        b(68,s*48,59,8,13,17,CREAM)
    rect(62,0,55,22,93,22,DEEP,7)
    rect(70,0,56,13,86,17,EDGE,5)
    for y in (-28,-14,0,14,28):
        with turn((78,y,56),rx=23):
            b(78,y,56,4,7,15,GOLD)
    for s,side in SIDES:
        # Pixel-circular tyres; rotational marks remain visible from the side.
        part('Crab_Wheel'+side,(0,s*71,34))
        disc(0,s*71,34,31,33.5,INK,1,steps=3)
        disc(0,s*86,34,8,27,EDGE,1)
        disc(0,s*91,34,7,22,L,1)
        disc(0,s*95,34,8,18,T,1)
        disc(0,s*99,34,8,11,DEEP,1,steps=1)
        disc(0,s*103,34,5,7,GOLD,1,steps=1)
        for i in range(8):
            with turn((0,s*71,34),ry=i*45):
                b(0,s*71,66,12,34,4,NAVY)
                if i%2 == 0:
                    b(0,s*99,49,6,4,5,CREAM if i==0 else H)
        # The upper and lower pincers share a rigid silhouette and swing together
        # at the shoulder. Their open negative space is visible head-on.
        joint = (22,s*69,88)
        part('Crab_Claw'+side,joint)
        with turn(joint,rz=s*7):
            rect(34,s*83,88,45,32,33,DEEP,6)
            b(48,s*89,89,18,29,36,GOLD)
            rect(53,s*91,94,18,34,43,EDGE,6)
            # Lobster palm, long outer hook, inner thumb.
            for x,y,z,dx,dy,dz,col,cut in [
                (65,96,100,37,60,47,DEEP,10),
                (69,96,105,37,59,47,T,9),
                (68,111,129,31,33,36,L,6),
                (74,111,130,29,30,35,T,5),
                (72,104,148,27,31,18,H,4),
                (69,96,154,24,27,16,T,4),
                (69,84,155,22,14,13,CREAM,3),
                (68,76,118,29,22,20,L,4),
                (75,76,118,28,21,19,H,4),
                (73,71,128,20,14,12,CREAM,3)]:
                rect(x,s*y,z,dx,dy,dz,col,cut)
            b(75,s*100,134,23,9,10,CREAM)
            rect(87,s*95,106,9,45,32,L,7)
            rect(91,s*95,107,7,38,28,H,6)
            b(95,s*95,106,4,14,7,T)
            b(87,s*114,138,5,12,9,H)

def boss():
    """The entire night shift answers to a crooked, crowned return kiosk."""
    R,HI,SH,LOW,CH = 'F53548','FF675A','C3163D','84213C','491C39'
    part('Boss')
    # Hover pad, four short outriggers and a floating light under the fuselage.
    disc(-3,0,7,14,48,SKY,2,.16)
    disc(-3,0,21,16,66,TEAL,2)
    disc(-3,0,36,15,74,INK,2)
    disc(-3,0,46,9,77,MINT,2,.22)
    rect(-4,0,59,154,194,21,NAVY,24,2)
    rect(-5,0,76,162,215,21,EDGE,24,2)
    for s,_ in SIDES:
        rect(-8,s*90,61,106,61,49,CH,12,2)
        rect(-8,s*94,63,116,59,43,LOW,10,2)
        rect(-8,s*96,69,115,62,29,SH,11,2)
        rect(-8,s*97,77,125,65,16,HI,13,2)
        rect(-8,s*102,41,91,39,12,INK,9,2)
        rect(-8,s*104,34,80,31,10,MINT,7,2,.26)
        b(48,s*100,58,9,29,10,CREAM)
    # Rounded red cabinet. Cold ceramic side shells protect a stacked receipt tray.
    rect(-6,0,213,155,275,252,CH,29)
    rect(-5,0,219,167,272,252,SH,24)
    rect(-9,0,231,145,291,238,LOW,[(12,28),(17,12)])
    rect(-2,0,223,151,299,223,BONE,[(17,31),(19,13)])
    rect(10,0,232,140,303,216,CREAM,[(18,28),(17,14)])
    rect(-7,0,103,165,242,39,R,18,2)
    rect(2,0,117,172,257,17,HI,16,2)
    rect(0,0,348,184,284,32,R,20,2)
    rect(-4,0,361,175,267,17,HI,21,2)
    rect(-8,0,369,160,241,10,CH,16,2)
    # Side reels. The bright trim runs over the upper and lower seams.
    for s,_ in SIDES:
        rect(-57,s*144,206,51,23,161,SH,10,1)
        rect(-52,s*153,199,39,18,144,R,8,1)
        b(-54,s*162,242,23,6,39,HI)
        b(-54,s*162,210,23,6,10,BONE)
        for i in range(3):
            b(-54,s*162,154+i*14,23,6,6,LOW)
        rect(31,s*147,186,72,15,88,BONE,8,1)
        rect(31,s*154,186,56,10,76,CREAM,7,1)
        for i in range(3): b(31,s*158,167+i*15,35,6,7,SLATE)
        disc(-5,s*153,297,37,45,CH,1)
        disc(-5,s*166,297,26,41,EDGE,1)
        disc(-5,s*175,297,21,35,GOLD,1)
        disc(-5,s*184,297,14,27,STEEL,1)
        disc(-5,s*192,297,12,23,INK,1,steps=1)
    # Thermal-paper printer on the reverse. The receipt curls over a red lip.
    rect(-89,0,226,26,228,205,CH,25)
    rect(-100,0,225,17,203,179,R,20)
    rect(-109,0,263,13,180,58,LOW,12)
    rect(-119,0,264,14,159,36,EDGE,9)
    rect(-126,0,261,8,133,20,INK,6)
    b(-127,0,202,11,110,119,BONE)
    b(-133,0,208,4,102,112,CREAM)
    b(-130,0,155,14,105,22,CREAM)
    for n in range(6):
        b(-130,-45+n*18,141,12,10,10,CREAM)
    post(-136,0,235,5.4,0,SH,CREAM)
    for z,w in [(204,64),(190,79),(177,48)]:
        b(-136,40-w/2,z,6,w,6,SLATE)
    for s,_ in SIDES:
        rect(-105,s*108,174,19,28,74,LOW,6)
        for i in range(3): b(-115,s*108,152+i*21,9,13,9,GOLD if i==2 else HI)
    # Porcelain shirt front and two red lapels.
    rect(74,0,188,24,261,163,BONE,24)
    rect(84,0,194,17,239,148,CREAM,21)
    rect(76,0,131,23,242,37,SH,12)
    rect(85,0,137,13,224,28,R,8)
    for s,_ in SIDES:
        rect(86,s*118,193,28,40,108,SH,8)
        rect(94,s*120,202,23,39,92,R,7)
        b(106,s*121,198,8,22,41,HI)
        b(109,s*121,199,8,11,30,GOLD,.19)
        b(99,s*85,146,19,20,10,CREAM)
    # Heavy dark display, oversized angry eyes and stepped white scanner teeth.
    rect(78,0,301,34,291,122,LOW,[(14,29),(13,14)])
    rect(91,0,303,26,279,115,R,[(13,25),(15,10)])
    rect(100,0,302,21,261,104,CH,[(12,26),(14,12)])
    rect(108,0,301,15,251,96,NAVY,[(12,25),(12,11)])
    rect(114,0,302,13,240,89,INK,[(11,25),(12,11)])
    b(121,0,339,5,153,7,EDGE)
    for s,_ in SIDES:
        pixels(123,s*62,307, ('.......RRR','.....RRRRR','...RRRWWWW','.RRRWWWWWW',
                              'RRWWWWWWW.','.WWWWWWWW.','..WWWWWW..','...GGGG...'),
              {'W':(IVORY,.7),'G':(GOLD,.39),'R':(CORAL,.34)},7.55,6.4,flip=s)
        b(124,s*97,284,8,20,7,RED,.29)
        b(124,s*89,273,8,21,6,RED,.24)
        # Red brows break the silhouette and set the expression from overhead.
        with turn((100,s*69,352),rx=s*10):
            rect(108,s*73,353,37,128,24,SH,8)
            rect(116,s*73,360,35,122,17,R,6)
            b(120,s*84,368,24,71,6,HI)
        b(99,s*135,294,25,25,40,CREAM)
        b(109,s*139,294,11,15,24,SH)
    pixels(122,0,278, ('WW..WW..WW..WW','.W..WW..WW..W.','.W...W..W...W.'),
          {'W':(CREAM,.24)},5.25,6)
    # Dark socket surrounding the physical, independently pulsing white core.
    rect(99,0,206,27,182,99,SH,18)
    rect(110,0,208,16,165,96,CH,15)
    rect(117,0,208,14,153,86,EDGE,14)
    rect(123,0,208,14,141,74,INK,12)
    for s,_ in SIDES:
        b(131,s*63,208,8,10,32,SKY,.3)
    rect(93,0,130,17,116,34,CH,7)
    rect(102,0,129,15,102,23,INK,7)
    b(111,0,128,8,72,7,HI,.2)
    part('Boss_Core',(134,0,208))
    rect(130,0,208,9,112,69,TEAL,9)
    rect(135,0,208,8,105,66,SKY,7,0,.24)
    post(141,0,208,9.6,0,IVORY,TEAL,1)
    # The crown is five postal scanner teeth. Outer two lean towards the arms.
    part('Boss_Crown',(-8,0,370))
    rect(-5,0,378,157,248,19,LOW,16,2)
    rect(-4,0,390,148,261,14,GOLD,14,2)
    rect(-4,0,400,133,244,10,SUN,11,2)
    rect(62,0,388,20,232,23,SH,7)
    b(73,0,389,9,201,7,HI)
    for s,_ in SIDES:
        for idx,(y,tall) in enumerate([(56,59),(100,84)]):
            with turn((0,s*y,398),rx=-s*(9 if idx==0 else 18)):
                z = 395+tall*.5
                rect(-5,s*y,z,88,39,tall,SH,8)
                rect(30,s*y,z+3,58,35,tall-1,R,7)
                b(60,s*y,z,8,22,tall-17,CREAM)
                b(65,s*y,z,5,7,tall-30,GOLD,.19)
                rect(1,s*y,395+tall-4,111,43,14,GOLD,4,2)
                rect(4,s*y,395+tall+5,90,32,8,SUN,5,2)
                rect(4,s*y,395+tall+11,64,17,7,IVORY,3,2,.3)
    rect(-2,0,446,104,61,110,SH,11)
    rect(28,0,452,71,54,104,R,8)
    rect(0,0,497,114,65,15,GOLD,6,2)
    rect(3,0,507,93,48,9,SUN,6,2)
    rect(8,0,514,64,28,7,IVORY,4,2,.36)
    # Central insignia with a folded return arrow, readable as a shape.
    disc(57,0,432,26,46,GOLD,steps=2)
    disc(71,0,432,15,39,SH,steps=2)
    pixels(81,0,432, ('......W..','......WW.','.WWWWWWWW','WW....WW.',
                      'WW....W..','WW.......','.WWWWWW..'),
          {'W':(IVORY,.21)},6.7,7)
    for s,side in SIDES:
        # Separate shoulder and suspended claw permit counter-rotation at the wrist.
        shoulder=(-5,s*162,297)
        part('Boss_Arm'+side,shoulder)
        rect(-4,s*207,297,62,113,51,EDGE,11)
        rect(-3,s*207,307,77,101,45,LOW,9)
        rect(-2,s*209,315,82,114,38,R,11)
        rect(-3,s*211,330,67,106,21,HI,7)
        b(38,s*195,310,11,18,23,CREAM)
        b(36,s*197,331,10,17,14,BONE)
        # Round pennant joint.
        disc(8,s*254,293,104,54,SH)
        disc(47,s*254,295,42,51,R)
        disc(66,s*254,295,23,44,BONE)
        disc(77,s*254,295,17,39,CREAM)
        disc(86,s*254,295,11,29,INK)
        disc(91,s*254,295,12,22,RED,g=.12)
        disc(98,s*254,295,9,12,GOLD,g=.36,steps=1)
        disc(-44,s*254,293,17,39,LOW)
        disc(-53,s*254,293,10,24,EDGE,steps=1)
        b(-59,s*254,293,7,25,8,STEEL)
        # Two asymmetric telescopic strips route the eye down to the pincers.
        with turn((15,s*254,260),ry=-19):
            rect(15,s*254,225,57,62,78,NAVY,9,2)
            b(44,s*254,224,12,42,53,INK)
            b(51,s*254,224,7,18,51,GOLD,.15)
            for ss in (-1,1):
                b(13,s*254+ss*28,223,36,15,62,STEEL)
            rect(16,s*254,197,65,75,23,EDGE,9,2)
            rect(16,s*254,188,71,80,14,CREAM,9,2)
        wrist=(43,s*254,186)
        part('Boss_Claw'+side,wrist)
        disc(41,s*254,179,46,35,LOW,2)
        rect(46,s*254,163,86,107,37,SH,12,2)
        rect(47,s*254,158,93,111,32,R,12,2)
        rect(49,s*254,171,91,106,13,HI,12,2)
        rect(51,s*254,140,90,107,16,LOW,10,2)
        rect(59,s*254,134,76,89,20,CH,10,2)
        rect(92,s*254,152,14,81,38,CREAM,7)
        rect(101,s*254,151,11,71,26,INK,6)
        for i in (-2,-1,0,1,2):
            with turn((107,s*254+i*12,151),rx=s*24):
                b(107,s*254+i*12,151,5,7,20,GOLD)
        rect(60,s*254,122,43,41,18,TEAL,6,2)
        rect(60,s*254,114,34,29,13,SKY,6,2,.3)
        # Twin inward-turning ceramic tips leave a clear silhouette between them.
        for ss in (-1,1):
            y=s*254+ss*39
            disc(65,y,120,56,21,EDGE,steps=1)
            disc(96,y,120,11,13,STEEL,steps=1)
            b(102,y,120,7,10,6,CREAM)
            rect(56,y+ss*7,94,57,31,56,LOW,9)
            rect(69,y+ss*9,93,47,29,51,R,7)
            rect(73,y+ss*4,76,42,32,31,CREAM,6)
            rect(74,y-ss*6,64,39,28,22,BONE,5)
            rect(74,y-ss*15,62,37,19,17,IVORY,4)
            b(95,y+ss*9,92,8,9,18,HI)

# Photo studio. The source line-up keeps its real scale. The inspection plates
# arrange the same meshes on a turntable in memory after the source is saved.
# ---------------------------------------------------------------------------
def studio():
    scene = bpy.context.scene
    scene.render.engine='CYCLES'
    scene.cycles.samples = 6 if DRAFT else 24
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 5
    scene.cycles.diffuse_bounces = 2
    scene.cycles.glossy_bounces = 3
    scene.render.threads_mode = 'FIXED'
    scene.render.threads = 8
    scene.cycles.device = 'CPU'
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGB'
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.view_settings.exposure = -.6
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get('Background')
    bg.inputs[0].default_value = (.027,.06,.125,1)
    bg.inputs[1].default_value = .67
    cam = bpy.data.cameras.new('Portrait lens')
    camera = bpy.data.objects.new('Portrait lens',cam)
    bpy.context.collection.objects.link(camera)
    scene.camera = camera
    cam.type='ORTHO'
    cam.clip_end = 20000
    cam.ortho_scale=1480
    camera.location = (2500,-290,1230)
    camera.rotation_euler = (Vector((0,0,221))-camera.location).to_track_quat('-Z','Y').to_euler()
    for name,location,energy,size,colour in [
        ('Softbox / apricot',(610,-580,1060),19400000,740,(1,.79,.63)),
        ('Softbox / sky',(440,810,490),12300000,760,(.56,.77,1)),
        ('Rim / arctic',(-610,-160,810),24100000,560,(.34,.74,1)),
        ('Rim / petal',(-200,720,460),7100000,340,(1,.34,.37)),
    ]:
        data = bpy.data.lights.new(name,'AREA')
        data.shape = 'DISK'
        data.energy = energy
        data.size = size
        data.color = colour
        lamp = bpy.data.objects.new(name,data)
        bpy.context.collection.objects.link(lamp)
        lamp.location = location
        lamp.rotation_euler = (Vector((0,0,90))-lamp.location).to_track_quat('-Z','Y').to_euler()
    return scene

def report():
    """Validate part origins and report exact group bounds including moving parts."""
    for group,obs in CAST.items():
        assert obs[0].name == group
        assert tuple(obs[0]['shift_pivot']) == (0,0,0)
        pts = []
        for ob in obs:
            assert len(ob.data.vertices) and not len(ob.data.vertices)%8
            assert len(ob.data.polygons)*8 == len(ob.data.vertices)*6
            assert ob.data.color_attributes.get('ParcelRGB')
            x,y,z = ob['shift_pivot']
            pts += [(v.co.x+x,-v.co.y+y,v.co.z+z) for v in ob.data.vertices]
        bounds = [(round(min(d),2),round(max(d),2)) for d in zip(*pts)]
        print('BOUNDS', group, 'n=',len(pts)//8,'XYZ=',bounds)
        if group in ('Runner','Bee','Rush','Whale','Crab','Boss'):
            assert abs(bounds[2][0]) < .15, (group,bounds)
        if group in ('Falcon','Gemini','Tide'):
            assert bounds[0][0] < 0 < bounds[0][1] and bounds[2][0] < 0 < bounds[2][1]

def podium():
    """A narrow, reflective studio cyclorama for the family portrait only."""
    pieces=[]
    def slab(x,y,z,w,h,mat):
        data = bpy.data.meshes.new('Backdrop')
        data.from_pydata([(x-w/2,y-h/2,z),(x+w/2,y-h/2,z),
                           (x+w/2,y+h/2,z),(x-w/2,y+h/2,z)],[],[(0,1,2,3)])
        data.materials.append(mat)
        ob = bpy.data.objects.new('Backdrop',data)
        bpy.context.collection.objects.link(ob)
        pieces.append(ob)
    def surface(name,colour,rough,metal,light=0.):
        mat=bpy.data.materials.new(name)
        mat.use_nodes=True
        node=mat.node_tree.nodes.get('Principled BSDF')
        node.inputs['Base Color'].default_value=(*colour,1)
        node.inputs['Roughness'].default_value=rough
        node.inputs['Metallic'].default_value=metal
        node.inputs['Emission Color'].default_value=(*colour,1)
        node.inputs['Emission Strength'].default_value=light
        return mat
    navy=surface('Night glass',(.018,.041,.087),.27,.54)
    inset=surface('Deck seams',(.006,.018,.03),.5,.1)
    glow=surface('Ice line',(.08,.50,.61),.31,.2,.5)
    slab(-900,0,-.2,4600,2000,navy)
    for i in range(-5,6): slab(-900,160*i,-.1,4600,1.2,inset)
    for i in range(-12,8): slab(170*i,0,-.1,1.7,2000,inset)
    for s,_ in SIDES:
        for i in range(5):
            slab(237, s*(440+41*i),-.05,5,27,glow)
            slab(-600,s*(460+39*i),-.05,5,22,glow)
    return pieces

# Pose offsets are applied to copies of the evaluated part transforms after
# export. These are studies in Blender coordinates, not runtime animation data.
AWAKE = {
    'Whale_Lid':(0,-48,0),'Whale_FinL':(32,0,0),'Whale_FinR':(-32,0,0),
    'Crab_ClawL':(15,-16,-5),'Crab_ClawR':(-15,-16,5),
    'Boss_ArmL':(20,-15,-4),'Boss_ArmR':(-20,-15,4),
    'Boss_ClawL':(-20,0,0),'Boss_ClawR':(20,0,0),
    'Runner_EarL':(10,-9,0),'Runner_EarR':(-10,-7,0),
    'Runner_FootL':(0,-24,-8),'Runner_FootR':(0,26,0),
    'Bee_WingL':(21,0,0),'Bee_WingR':(-21,0,0),
    'Rush_WingL':(-16,0,0),'Rush_WingR':(16,0,0),
    'Falcon_Crest':(0,0,0,-4.2,0,1.64),
    # Blender Y is the mirror of the runtime Y axis. Hold the left end
    # steady while the remaining third of the light shrinks to its seat.
    'Falcon_Signal':(0,0,0,0,3.055*2/3,0,1,1/3,1),
    **{'Falcon_Bank'+str(i):(0,0,0,-4.2,0,1.64) for i in range(6)},
    'Tide_Halo':(180,0,0),**{'Tide_Charge'+str(i):(180,0,0) for i in range(6)},'Tide_Fin':(0,0,0,-4.9,0,0),
    'Gemini_Return':(0,0,0,-3.3,0,-2.35),'Gemini_SunL':(81,0,0,0,0,0,.94,.39,.39),
    'Gemini_SunR':(0,0,0,0,0,0)
}

def plate(name, frames, w, h, elev=12, floor=False, pose=None, hidden=()):
    """Frames = (mesh, yaw, centre x, centre y, width, height[, depth])."""
    scene = bpy.context.scene
    deg = radians(elev)
    scale = 1220.0/w
    for obs in CAST.values():
        for ob in obs: ob.hide_render = True
    view = Vector((cos(deg),0,sin(deg)))
    up = Vector((-sin(deg),0,cos(deg)))
    cam = scene.camera
    cam.data.ortho_scale=1220.
    cam.location=view*2600+up*((h*.5-(118 if floor else 0))*scale)
    cam.rotation_euler=(-view).to_track_quat('-Z','Y').to_euler()
    for group,angle,x,y,width,height,*offset in frames:
        rot = Matrix.Rotation(radians(angle),4,'Z')
        def local(ob):
            X,Y,Z = ob['shift_pivot']
            return Matrix.Translation((X,-Y,Z))
        def motion(ob):
            p = (pose or {}).get(ob.name,(0,0,0))
            turn = Euler(tuple(radians(a) for a in p[:3]),'XYZ').to_matrix().to_4x4()
            if len(p)>=6: turn.translation=Vector(p[3:6])
            if len(p)==9: turn=turn@Matrix.Diagonal(Vector((*p[6:9],1)))
            out=local(ob)@turn
            if ob.name.startswith('Boss_Claw'):
                parent=bpy.data.objects['Boss_Arm'+ob.name[-1]]
                out=motion(parent)@local(parent).inverted()@out
            return out
        pivots = {ob:rot@motion(ob) for ob in CAST[group] if ob.name not in hidden}
        pts = [m@v.co for ob,m in pivots.items() for v in ob.data.vertices]
        yl = min(p.y for p in pts)
        yh = max(p.y for p in pts)
        zl = min(p.dot(up) for p in pts)
        zh = max(p.dot(up) for p in pts)
        factor = scale*min(width/(yh-yl),height/(zh-zl))
        delta = Vector((0,(x-w/2)*scale-(yl+yh)*factor*.5,0))
        if floor:
            delta.z = y*scale-min(p.z for p in pts)*factor
            delta.x = (offset[0] if offset else 0)*scale
        else:
            delta += up*(y*scale-(zl+zh)*factor*.5)
        for ob,m in pivots.items():
            ob.hide_render = False
            ob.location = delta + m.translation*factor
            ob.rotation_euler = m.to_euler()
            ob.scale = m.to_scale()*factor
    scene.render.resolution_x = w
    scene.render.resolution_y = h
    scene.render.resolution_percentage = 72 if DRAFT else 100
    scene.render.filepath = str(DEST / (name+'.png'))
    scene.render.use_file_extension=True
    bpy.ops.render.render(write_still=True)

def gallery():
    if 'shot' in OPTIONS:
        for suffix,angle,elevation in [('rear',180,0),('side',90,0),('quarter',134,16)]:
            plate('shot-'+suffix,[('Shot',angle,240,144,384,216)],480,288,elevation)
        return
    if 'blind' in OPTIONS:
        for key,yaw,elev in [('A',57,16),('B',9,7),('C',139,18)]:
            plate('blind-'+key,[('Falcon',yaw,323,319,581,472),
                ('Gemini',yaw,950,318,562,466),('Tide',yaw,1570,321,573,461)],
                1890,638,elev)
        return
    if DRAFT and 'checks' in OPTIONS:
        for suffix,angle in [('front',0),('quarter',34),('reverse',-145)]:
            plate('cast-check-'+suffix,[('Runner',angle,240,700,400,395),
                ('Bee',angle,740,700,455,400),('Rush',angle,1240,700,455,400),
                ('Whale',angle,240,232,409,390),('Crab',angle,740,232,455,390),
                ('Boss',angle,1240,232,464,398)],1480,940,10)
    if 'kitonly' not in OPTIONS and (not DRAFT or 'family' in OPTIONS):
        floor=podium()
        for ob in bpy.data.objects:
            if ob.type=='LIGHT': ob.visible_glossy=False
        plate('cast-family',[
            ('Boss',-7,952,68,739,595,-80),('Whale',24,212,0,345,341,-90),
            ('Crab',-26,1549,0,408,341,-39),('Runner',27,500,0,207,259,196),
            ('Bee',17,310,402,454,278),('Rush',-20,1519,404,423,254)
            ],1800,906,13,True)
        for ob in floor: ob.hide_render=True
        for ob in bpy.data.objects:
            if ob.type=='LIGHT': ob.visible_glossy=True
    if 'kitonly' not in OPTIONS and (not DRAFT or 'field' in OPTIONS):
        for suffix,yaw in [('field',30),('turn',-140)]:
            plate('cast-'+suffix,[('Runner',yaw,220,743,350,450),
                    ('Bee',yaw,745,743,548,440),('Rush',yaw,1340,743,548,440),
                    ('Whale',yaw,417,262,677,427),('Crab',yaw,1217,262,716,438)],1640,1030,12)
        plate('cast-boss',[('Boss',31,900,598,1600,1055)],1800,1196,11)
        plate('cast-receipt',[('Boss',-140,600,458,1100,798)],1200,916,16)
    if ('serviceonly' not in OPTIONS) and (not DRAFT or 'tools' in OPTIONS):
        # Import the actual spiral after saving Cast. One authoritative mesh
        # serves the in-game effect and the three studio views.
        with bpy.data.libraries.load(str(ROOT/'SourceArt'/'PixelShift'/'Signals.blend')) as (_, target):
            target.objects = ['Vortex']
        bpy.context.scene.collection.objects.link(target.objects[0])
        CAST['Vortex'] = target.objects
        for suffix,angle in [('kit',57),('shoulder',139),('mouth',10)]:
            plate('cast-'+suffix,[('Falcon',angle,473,708,843,360),
                              ('Gemini',angle,1405,708,830,392),
                              ('Tide',angle,473,250,843,411),
                              ('Shot',angle,1077,245,224,185),('Coin',34,1362,245,228,216),
                              ('Vortex',25,1660,245,237,243)],1880,958,10 if suffix=='mouth' else 20)
        if 'kitplates' in OPTIONS:
            return
        if not DRAFT or 'singles' in OPTIONS:
            for i, group in enumerate(('Falcon','Gemini','Tide')):
                plate('cast-0'+str(i+1),[(group,58,800,414,1465,657)],1600,830,16)
    if 'kitonly' not in OPTIONS and (not DRAFT or 'motion' in OPTIONS):
        plate('cast-action',[('Whale',54,260,717,441,410),('Crab',30,795,717,483,410),
                        ('Boss',32,1375,717,595,444),('Runner',41,210,233,374,373),
                        ('Bee',26,755,233,545,406),('Rush',35,1363,233,541,390)],
                        1690,977,15,pose=AWAKE)
    if not DRAFT or 'motion' in OPTIONS or 'tools' in OPTIONS:
        # One study of the middle of three partial refills. The right-hand coin
        # remains unchanged, the left lamp is still dark until the commit.
        hide=['Falcon_Bank'+str(i) for i in range(2,6)]
        hide+=['Gemini_LampL']+['Tide_Charge'+str(i) for i in range(3,6)]
        hide+=['Tide_Back'+str(i) for i in range(3,6)]
        plate('cast-service',[('Falcon',133,286,254,522,411),('Gemini',44,821,254,495,411),
                        ('Tide',147,1360,254,503,411)],1640,489,19,pose=AWAKE,hidden=hide)

def main():
    runner()
    bee()
    bee(True)
    whale()
    crab()
    boss()
    from courier_art import make_kit
    make_kit(part,b,rect,turn,disc,pixels,post)
    studio()
    if DRAFT or 'renderonly' in OPTIONS:
        import vox
        vox._finish()
    else:
        save('Cast')
    report()
    if 'mesh' not in OPTIONS:
        gallery()

if __name__ == '__main__':
    main()

