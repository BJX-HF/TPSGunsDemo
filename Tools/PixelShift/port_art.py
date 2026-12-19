"""07 / Night Returns · original harbour kit for Blender 4.2 LTS.

blender --background --factory-startup --python-exit-code 1 --python Tools/PixelShift/port_art.py
Append -- --proof all to also render the photographic walkthrough in Docs/PixelShift/04-art.
All measurements in cm. The four decks and their two later act variants share an origin.
Enable one Zone at a time. Preview lamps, water and cameras stay in Blender.
"""
import sys
from pathlib import Path
from math import atan2, cos, degrees, dist, hypot, pi, radians, sin
from random import Random

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from vox import model, box, save

ROOT = Path(__file__).resolve().parents[2]
ICE, WHITE, SKY = "#77DEFF", "#F1FAEC", "#98BFCF"
INK, DARK, NAVY, IRON = "#101D34", "#233753", "#31506A", "#51748A"
STEEL, EDGE, RED, GOLD = "#7E9AA9", "#B6CCCE", "#DE6341", "#F6B64F"
COOL = "#B1E5FF"
PAINT = ("#42BFA4", "#47AEE6", "#E47547", "#986CD6")
LIGHT = ("#53EEC8", "#70D5FF", "#FF995C", "#BF91FF")
# Each replacement Zone supplies its own paint. Shared collision props stay untouched.
DISTRICTS = (
    {},
    {
        DARK:"#302B44", NAVY:"#51445F", IRON:"#816478", STEEL:"#AD8F91", EDGE:"#D4C0AE",
        PAINT[0]:"#CC8469", PAINT[1]:"#AE7266", PAINT[2]:"#D88D57", PAINT[3]:"#B87582",
        LIGHT[0]:"#FFC599", LIGHT[1]:"#FFCFAB", LIGHT[2]:"#FFD3A4", LIGHT[3]:"#FFC8B8",
        "#A5BDCC":"#BFA4A1", "#4C4F70":"#624158", "#7D84A9":"#9C727D",
        "#D35732":"#C06744", "#D3DFDD":"#E8D4C5", ICE:"#FFE4BB",
    },
    {
        DARK:"#142F43", NAVY:"#244557", IRON:"#346377", STEEL:"#629194", EDGE:"#A3C9C1",
        PAINT[0]:"#3E9D9B", PAINT[1]:"#448BAB", PAINT[2]:"#548CAD", PAINT[3]:"#43799A",
        LIGHT[0]:"#84EFE3", LIGHT[1]:"#90DDFF", LIGHT[2]:"#93E9DF", LIGHT[3]:"#8EDEFB",
        "#A5BDCC":"#82AAAB", "#4C4F70":"#23536A", "#7D84A9":"#45799A",
        "#D35732":"#257E81", "#553A42":"#1C3D56", RED:"#457B88", GOLD:"#9283BD",
        "#FFE4A7":"#A1DBE2", "#FAB780":"#83C0D9", "#D3DFDD":"#BDDAD7",
    },
)
# x, y, longitudinal footprint, transverse footprint, yaw
BOXES = (
    ((-260,-590,510,280,90), (400,520,550,290,-90)),
    ((-400,440,530,270,0), (385,-405,540,270,180), (700,750,340,260,90)),
    ((-420,0,570,290,90), (470,-900,380,250,180), (470,900,380,250,0)),
    ((-450,-865,380,230,180), (-450,865,380,230,0)),
)
# Legacy close-up props for the Blender turntable. In the game, supplies
# land at runtime and never have pre-painted landing spaces.
DISPLAY_CRATES = (
    ((-130,160),(365,-240)), ((-230,-520),(205,380),(-725,-895)),
    ((85,-445),(85,445),(860,0)), ((70,-690),(70,690)),
)
SIDES = (-1,1)


class Frame:
    """Local building axes. A front panel faces -X. Its writing goes along +Y."""
    def __init__(self, x=0, y=0, z=0, yaw=0, scale=1, depth=1, act=1):
        self.origin = x,y,z
        self.act = act
        self.yaw, self.s = yaw, scale
        self.c, self.d = cos(radians(yaw))*scale, sin(radians(yaw))*scale
        self.depth = depth

    def pos(self, x, y, z):
        a,b,h = self.origin
        return (a + x*self.depth*self.c - y*self.d, b + x*self.depth*self.d + y*self.c, h + z*self.s)

    def at(self, x, y, z=0, yaw=0, scale=1):
        return Frame(*self.pos(x,y,z), self.yaw+yaw, self.s*scale, act=self.act)

    def b(self, x,y,z, sx,sy,sz, color, glow=0, yaw=0, pitch=0, roll=0):
        assert min(sx,sy,sz)>0, (sx,sy,sz)
        color = DISTRICTS[self.act-1].get(color, color)
        box(self.pos(x,y,z), (sx*self.s*self.depth,sy*self.s,sz*self.s), color, glow=glow,
            rot=(roll,pitch,self.yaw+yaw))

    def rod(self, a, b, width, color, glow=0, height=None):
        x,y,z = [q-p for p,q in zip(a,b)]
        mid = [(p+q)*.5 for p,q in zip(a,b)]
        self.b(*mid, dist(a,b),width,height or width,color,glow,
               degrees(atan2(y,x)), -degrees(atan2(z,hypot(x,y))))

    def paint(self, x,y,sx,sy,color, top=.64, glow=0, yaw=0):
        self.b(x,y,top-.4, sx,sy,.8,color,glow,yaw)


F = Frame()
# Five by seven stencil glyphs. Each horizontal run is one solid inset.
FONT = {
    "0": (14,27,27,27,27,27,14), "1": (6,14,22,6,6,6,31),
    "2": (30,3,3,14,24,24,31), "3": (30,3,3,14,3,3,30),
    "4": (3,7,15,27,31,3,3), "7": (31,3,3,6,12,12,12),
    "P": (30,27,27,30,24,24,24), "S": (15,24,24,14,3,3,30),
    "R": (30,27,27,30,28,26,27), "T": (31,4,4,4,4,4,4),
    "O": (14,17,17,17,17,17,14), " ": (0,)*7,
    ">": (24,12,6,3,6,12,24), "<": (3,6,12,24,12,6,3),
}


def typeface(f, text, x,y,z, pixel, color, glow=0, depth=2, floor=False):
    w = len(text)*6-1
    for i,ch in enumerate(text):
        for j,row in enumerate(FONT[ch]):
            left = 0
            while left < 5:
                if not (row & (16>>left)):
                    left += 1
                    continue
                right = left+1
                while right<5 and row & (16>>right):
                    right += 1
                u = y+(6*i+(left+right-w)/2)*pixel
                v = (3-j)*pixel
                length = (right-left)*pixel
                if floor:
                    f.b(x+v,u,z, pixel,length,depth,color,glow)
                else:
                    f.b(x,u,z+v, depth,length,pixel,color,glow)
                left = right


def postal(f, x,y,z, size, color, glow=0):
    """Winged envelope used on gantry signs, crates and dock signage."""
    r = f.at(x,y,z,scale=size/100)
    for i in range(3):
        r.b(0,-56+i*5, 17-i*17, 3,30-i*10,9,color,glow)
    for h in SIDES:
        r.b(0,16+47*h,0, 3,10,65,color,glow)
        for i in range(5):
            r.b(0,16+h*(i*8+4),-3+6*i, 3,8,13,color,glow)
        r.b(0,16,28*h, 3,85,9,color,glow)


def vent(f, x,y,z, w,h, n, surround=DARK, slat=IRON):
    f.b(x,y,z, 4,w,h, surround)
    for i in range(n):
        f.b(x-3,y,z+(.5-(i+.5)/n)*h*.88, 4,w*.88,h*.46/n,slat)


def fan(f, x,y,z, size, depth=1):
    """Square radiator, inset octagonal trim and four labelled vanes."""
    q = f.at(x,y,z,scale=size/100)
    q.depth = depth
    q.b(2,0,0, 5,100,100,NAVY)
    for i,side in enumerate((92,82,74)):
        for angle in (0,45):
            q.b(-i*1.9,0,0, 2,side*.43,side,(STEEL,INK,DARK)[i],roll=angle)
            q.b(-i*1.9,0,0, 2,side,side*.43,(STEEL,INK,DARK)[i],roll=angle)
    for n in range(4):
        angle = radians(90*n)
        c,s=cos(angle),sin(angle)
        for u,v,w,h in ((1,21,15,20),(5,32,21,9),(-1,13,9,15)):
            q.b(-6,c*u-s*v,s*u+c*v, 3,w,h,IRON,roll=90*n)
        q.b(-10,c*32-s*17,s*32+c*17, 3,3,33,STEEL,roll=90*n)
        q.b(-1,c*42-s*42,s*42+c*42, 3,5,5,EDGE)
    q.b(-9,0,0, 7,22,22,INK,roll=45)
    q.b(-12,0,0, 4,14,14,EDGE)
    q.b(-14,0,0, 2,6,6,ICE,.19)


def cargo(n):
    """ISO handling points touch the precise 500 x 270 x 255 collision envelope."""
    model(f"Cargo{n}", display=(0, (n-2.5)*415, 0))
    body, panel, lip, strip = (
        ("#24566C", "#396F81", "#69939B", "#70D4C7"),
        ("#7296AE", "#AAC6CA", "#D1DFD9", "#56B8F5"),
        ("#673744", "#A24E42", "#BB7161", "#FFC57F"),
        ("#373756", "#545579", "#7A81A0", "#B69AEC"),
    )[n-1]
    b = F.b
    b(0,0,128, 472,243,234, body)
    # Four socket castings per end. Solid corner pads, hollow-looking insets.
    for a in SIDES:
        for s in SIDES:
            b(239*a,124*s,128, 17,17,225, DARK)
            b(239*a,131*s,128, 12,5,196, lip)
            for z in (10,245):
                b(238*a,124*s,z, 23,21,20,NAVY)
                b(249*a,124*s,z, 2,10,7, INK)
                b(238*a,134*s,z, 12,2,6, INK)
        b(0,125*a,14, 454,15,24,DARK)
        b(0,126*a,241, 454,15,18,lip)
        b(0,128*a,229, 453,7,6,DARK)
        for z in (14,240):
            b(239*a,0,z, 19,228,20, NAVY if z==14 else lip)
    for i in range(-10,11):
        b(21*i,0,247, 13,229,6, panel)
    for a in SIDES:
        # Long faces
        f = F.at(0,0,0,90*a)
        q=f.b
        for i in range(-9,10):
            q(-123,23*i,126, 6,14,201,panel)
        for y in (-173,173):
            q(-131,y,15, 6,52,11,INK)
            q(-132,y,29, 4,53,4,STEEL)
        for y in (-214,214):
            q(-131,y,211, 5,22,9,strip,.11)
            q(-131,y,44, 5,22,6,lip)
        # Smaller barcode and serial plaques live below the main brand.
        q(-127.8,159,62, 4.2,66,36,EDGE)
        for i,width in enumerate((4,2,2,6,4,3,6)):
            q(-130,136+i*7,67, 2,width,15,DARK)
        q(-130,149,52, 2,37,4,IRON)
        if n==1:
            q(-127,-81,151, 5,224,99,body)
            q(-130,-187,152, 4,8,94,strip)
            postal(f,-131,-112,152,78,EDGE)
            typeface(f,"07",-131,-16,153,7,EDGE)
            q(-130,-110,116, 3,96,4,strip)
            for i in range(3):
                q(-129,97+i*31,180, 5,21,57,lip)
                q(-131,97+i*31,198, 3,20,8,strip)
        elif n==2:
            q(-126.7,-89,147, 3.8,237,141,lip)
            for y in (-145,-33):
                fan(f,-127.5,y,149,100,.48)
            q(-127,113,160, 5,140,99,body)
            typeface(f,"02",-130,113,160,9,WHITE)
            q(-128,-88,56, 7,223,13,strip)
        elif n==3:
            q(-127,-24,138, 4,351,118,body)
            for j in range(3):
                typeface(f,">",-130,-143+65*j,138,13,strip if j==2 else lip)
            q(-129,93,138, 5,106,92,panel)
            postal(f,-132,88,138,68,EDGE)
        else:
            q(-126,0,138, 6,390,123,body)
            for y in (-143,143):
                vent(f,-129,y,139,84,98,7)
            q(-128,0,139, 5,153,111,DARK)
            typeface(f,"07",-132,0,139,11,lip)
            for y in (-90,90):
                q(-131,y,140, 4,6,91,strip,.08)
    for a in SIDES:
        # Split rear doors, compression locks and gaskets.
        f=F.at(0,0,0,0 if a<0 else 180)
        q=f.b
        for s in SIDES:
            q(-237,s*56,127, 7,108,208,panel)
            for z in (68,125,182):
                q(-241,s*54,z, 4,86,45,body)
            for y in (21,89):
                q(-244,s*y,129, 5,6,204,NAVY)
                q(-246,s*y,131, 3,3,177,STEEL)
                for z in (39,107,217):
                    q(-246,s*y,z, 6,10,9,DARK)
            for z in (58,125,192):
                q(-246,109*s,z, 7,17,12,STEEL)
            q(-247,s*35,99, 4.5,36,6,EDGE)
            q(-246,s*55,157, 4,32,13,strip)
        q(-246,-53,190, 5,53,32,DARK)
        typeface(f,"0"+str(n),-249,-53,190,3.65,EDGE,depth=1)


def seal():
    """The only amber handleable in the set. Diamond seal and luminous corner pads."""
    model("SealCrate", display=(0,1000,0))
    leather, orange, honey, tape = "#854329", "#E98326", "#FFB442", "#FFDB78"
    plate, lamp = "#482E31", "#FFF099"
    b=F.b
    b(0,0,94, 170,170,170,leather)
    b(0,0,99, 174,174,124,orange)
    b(0,0,170, 177,177,21,honey)
    b(0,0,21, 177,177,17,leather)
    for a in SIDES:
        b(0,69*a,7, 164,31,14,plate)
        for s in SIDES:
            b(83*a,83*s,92, 17,17,143,plate)
            b(39*a,39*s,181, 60,60,6,orange)
            for z in (17,173):
                b(78*a,78*s,z, 32,32,32,plate)
                b(79*a,79*s,z, 31,31,19,honey)
            b(78*a,78*s,189, 15,15,2,lamp,.5)
    for k in range(4):
        f=F.at(0,0,0,k*90)
        q=f.b
        q(-88,0,154, 4,145,11,plate)
        q(-88,0,41, 5,154,11,leather)
        q(-88,0,103, 4.6,25,156,tape)
        q(-88,0,184, 7,26,7,tape)
        for s in SIDES:
            q(-87,47*s,101, 5,49,86,honey)
            q(-91,70*s,99, 5,6,114,leather)
            q(-89,35*s,131, 2,30,6,tape)
            for z,way in ((17,1),(173,-1)):
                q(-91,66*s,z+2*way, 6,46,28,plate)
                q(-92,81*s,z+20*way, 4,21,35,plate)
                q(-94,67*s,z+2*way, 2,36,11,lamp,.65)
                q(-94,79*s,z+18*way, 2,11,30,lamp,.65)
        q(-91,0,96, 5,76,76,leather,roll=45)
        q(-92,0,96, 4,64,64,plate,roll=45)
        # Pixel lightning through the tamper seal.
        for i,(a,w) in enumerate(((5,17),(0,19),(-5,19),(0,32),(5,18),(0,15),(-6,10))):
            q(-94.5,a,120-i*8, 1,w,8,lamp,.48)
        for i in range(3):
            q(-91,41+i*7,69, 3,3,14,leather)
    b(0,0,183, 31,174,7,tape)
    b(0,0,184, 174,31,7,tape)
    b(0,0,187, 43,43,4,plate,yaw=45)
    b(0,0,189, 24,24,2,lamp,.42,yaw=45)


def boundaries(root=F):
    for yaw, x, span in ((0,1800,3200), (90,1600,3600), (180,1800,3200), (-90,1600,3600)):
        yield root.at(x*cos(radians(yaw)),x*sin(radians(yaw)),0,yaw),span


def deck():
    """Brushed panels in the traffic lane, darker steel beneath the rail lamps."""
    model("Deck")
    r=Random(70517)
    b=F.b
    b(0,0,-32, 3600,3200,60, "#384D5E")
    # Three values at the same colour temperature. The surface catches the
    # local lamps. The centre is neutral underneath moving colour and shadows.
    panels=(
        ("#607B8F","#668193","#637C90","#627D8E","#607D90"),
        ("#728C9E","#748F9E","#708B9C","#758D9B","#708A9D"),
        ("#7D95A4","#8098A5","#7A93A3","#7F96A3","#7C95A1"),
    )
    rain=(("#526F85","#58768B"),("#617F93","#628296"),("#6A879A","#708E9F"))
    for i in range(-6,6):
        for j in range(-5,5):
            x,y = i*300+150, j*320+160
            inset=min(i+6,5-i,j+5,4-j,2)
            b(x,y,-6, 297,317,12,r.choice(panels[inset]))
            if (i+j)%3==0:
                for t in SIDES:
                    F.paint(x+t*130,y+t*140,14,10,"#4E677B",.13)
                    F.paint(x+t*130,y+t*140,7,5,"#91A9B4",.21)
            if r.random()<(.58,.34,.12)[inset]:
                # Connected pixel edges, no tilted cards above the walking plane.
                p=F.at(x+r.randrange(-25,26),y+r.randrange(-25,26),yaw=r.choice((0,90)))
                length=r.randrange(94,177)
                color=r.choice(rain[inset])
                y0=0
                steps=r.choice((3,4,5,6))
                for k in range(steps):
                    reach=.34+.65*sin(pi*(k+.4)/steps)
                    y0=max(-25,min(25,y0+r.randrange(-18,19)))
                    p.paint(17*(k-steps/2),y0,17,length*reach,color,.16)
                    if k==steps//2:
                        p.paint(17*(k-steps/2),y0+length*reach*.5-4,17,8,
                                ("#718DA0","#809CAC","#89A2AF")[inset],.24)
                p.paint(17*(steps/2)+20,y0-12,11,37,color,.16)
    for f,span in boundaries():
        f.paint(-39,0,77,span-157,DARK,.33)
        f.paint(-82,0,8,span-164,EDGE,.37)
        f.paint(-138,0,3,span-276,"#526E7F",.36)
        for i in range(-4,5):
            y=i*(span-320)/9
            f.paint(-46,y,44,233,IRON,.44)
            f.paint(-46,y,33,216,INK,.49)
            # Fewer, wider vanes preserve the grate pattern at shallow angles.
            for j in range(-5,6):
                f.paint(-46,y+j*19,36,9,"#6D879A",.58)
            f.paint(-106,y+116,17,6,"#D4D8C6",.58)
            f.paint(-106,y+129,17,6,"#D4D8C6",.58)
        for i in (-1,1):
            # Service hatch in each half of the loop.
            q=f.at(-284,span*.29*i)
            q.paint(0,0,158,188,"#4C6375",.34)
            q.paint(0,0,150,180,"#748B9A",.42)
            q.paint(0,0,4,177,"#546B7B",.53)
            for side in SIDES:
                q.paint(12*side,0,8,26,"#354F64",.56)
                for j in (-65,65):
                    q.paint(75*side,j,14,24,"#9AAEB8",.6)
    for a in SIDES:
        for s in SIDES:
            f=F.at(1740*a,1540*s)
            f.paint(0,0,120,120,IRON,.45)
            for i in range(-2,3):
                f.paint(i*17,0,9,74,"#D3B266",.52,yaw=a*s*30)


def flood(f):
    """A double head, ladder and ballast box on a piled dolphin."""
    b=f.b
    b(0,0,-89, 202,198,228,NAVY)
    b(0,0,12, 216,208,35,IRON)
    b(0,0,48, 107,112,56,DARK)
    b(0,0,88, 83,84,32,STEEL)
    b(0,0,360, 39,40,527,IRON)
    b(-20,0,360, 6,15,520,NAVY)
    b(-25,0,438, 6,10,314,ICE,.39)
    for a in SIDES:
        b(19,29*a,347, 8,9,475,DARK)
    for z in (128,160,589):
        b(0,0,z, 52,55,15,EDGE)
    b(-43,0,630, 137,236,20,NAVY)
    b(-83,0,641, 45,238,12,STEEL)
    for s in SIDES:
        b(-72,59*s,680, 88,100,73,DARK)
        b(-76,59*s,709, 100,109,21,IRON)
        b(-97,59*s,676, 53,90,52,NAVY,pitch=-15)
        b(-121,59*s,671, 9,80,42,COOL,.8,pitch=-15)
        b(-81,59*s,639, 51,84,9,WHITE,.68)
        b(-127,59*s,670, 7,5,44,STEEL,pitch=-15)
        f.rod((-92,95*s,626),(0,12*s,535),12,IRON)
    b(0,0,680, 36,36,109,DARK)
    b(0,0,739, 24,24,28,"#FF8961",.64)
    b(0,0,755, 30,30,7,NAVY)
    # Low transfer girder joins to the wharf well beneath the camera.
    b(-309,0,-88, 502,99,43,NAVY)
    for s in SIDES:
        b(-309,51*s,-65, 485,15,20,STEEL)
        b(-50,65*s,64, 67,10,43,RED)


def lifering(f):
    q=f.b
    for a in SIDES:
        q(0,a*23,0, 11,13,29,RED)
        q(0,0,a*23, 11,29,13,RED)
        for t in SIDES:
            q(0,a*17,t*17, 13,13,12,WHITE)


def wharf():
    model("Wharf")
    b=F.b
    b(0,0,-115,3600,3198,114,NAVY)
    for f,span in boundaries():
        q=f.b
        q(16,0,-59, 38,span-13,163,DARK)
        q(15,0,17, 35,span-12,9,STEEL)
        q(32,0,-127, 19,span-29,28,INK)
        q(16,0,41, 9,span-34,10,IRON)
        q(13,0,66, 18,span-31,12,STEEL)
        q(7,0,60, 9,span-20,6,NAVY)
        count=10 if span==3200 else 12
        step=(span-84)/count
        for i in range(count+1):
            y=(i-count/2)*step
            q(17,y,32, 32,29,85,NAVY)
            q(16,y,73, 39,38,12,DARK)
            q(16,y,81, 35,31,7,EDGE)
            q(1,y,57, 6,16,9,COOL,.12)
            if i==count:
                continue
            mid=y+step/2
            q(44,mid,-75, 52,89,153,INK)
            q(56,mid,-60, 48,61,172,DARK)
            q(47,mid,-2, 43,76,19,IRON)
            q(1,mid,9, 9,79,17,INK)
            # Frame each life ring. Between them the rail recedes, leaving
            # a gap in the line of light at the feet of the distant actors.
            near_ring=i in (2,count-3)
            q(-3,mid,9, 6,69 if near_ring else 46,7,ICE if near_ring else "#77ADCF",
              .26 if near_ring else .11)
            if near_ring:
                q(14,mid,42, 19,89,62,NAVY)
                lifering(f.at(-4,mid,45))
            if i in (0,count-1):
                q(10,mid,45, 23,161,45,INK)
                for j in range(-2,3):
                    q(-4,mid+28*j,44, 6,15,32,"#D7AB56",roll=-25)
        # Marine service connections and mooring cleats.
        for s in SIDES:
            y=span*.26*s
            q(71,y,-32, 125,177,78,NAVY)
            q(90,y,11,84,152,19,STEEL)
            for u in SIDES:
                q(96,y+34*u,34, 32,32,39,INK)
                q(96,y+34*u,53, 46,47,12,DARK)
                q(96,y+34*u,61, 30,29,6,GOLD)
    for a in SIDES:
        for s in SIDES:
            b(1810*a,1610*s,-51, 118,116,221,DARK)
            b(1810*a,1610*s,56, 117,118,27,IRON)
            b(1810*a,1610*s,81, 82,81,29,NAVY)
            for z in (43,81):
                b(1810*a,1610*s,z, 99,99,11,ICE,.41)
            flood(F.at(2200*a,2000*s,0,degrees(atan2(s,a))))


def radial(angle,r,z=0):
    return F.at(r*cos(radians(angle)),r*sin(radians(angle)),z,angle)


def tower(f, w, d, h, r, front, style):
    """A thin hierarchy of crown, service spine, grouped floors and dark setbacks."""
    b=f.b
    # A lighter, less saturated far tier preserves aerial perspective on
    # machines with fog disabled. Keep the warm windows grouped, never white.
    body=r.choice(("#1D3150","#252F51","#213756","#2A4162","#2A4064") if front else
                  ("#384D73","#3B5479","#3A5274","#414B73"))
    trim=r.choice(("#314D72","#325979","#425A82","#414E76") if front else
                  ("#475C86","#485F81","#47587C","#4B5B81"))
    glass=r.choice(("#649AC6","#5989AE","#70ADCB","#648BBC","#888FC6"))
    glow=.155 if front else .072
    b(0,0,.495*h,d,w,h*1.01,body)
    b(d*.12,w*.222,h*.61,d*.85,w*.58,h*.87,trim)
    b(0,0,h*1.015,d*.77,w*.76,h*.07,body)
    if style==0:
        b(0,0,h*1.06,d*.32,w*.46,h*.17,trim)
        for s in SIDES:
            b(0,w*.14*s,h*1.155,39,42,h*.11,trim)
            b(0,w*.14*s,h*1.21,54,55,49,"#D48E97",.17 if front else .09)
            b(-.5*d,.41*w*s,h*.66,60,.055*w,.63*h,glass,glow)
    elif style==1:
        b(0,.39*w,h*.57,d*.54,w*.31,h*1.13,trim)
        for i in range(3):
            b(-.51*d,0,h-112*i,55,w*.93,59,glass,glow*.73)
    elif style==2:
        for n in range(3):
            b(d*.1,w*(-.33+.29*n),h*(.94+.055*n),d*.86,w*.35,h*.16,body)
        b(-.5*d,-.21*w,h*.91,42,w*.31,h*.1,glass,glow*.57)
    elif style==3:
        for n in range(4):
            b(-.505*d,w*(-.36+.25*n),h*.68,55,w*.034,h*.61,trim)
    else:
        b(-d*.499,0,h*.89,56,w*1.02,146,trim)
        b(-d*.515,0,h*.89,56,w*.9,54,glass,glow)
    rows=r.randint(5,9) if front else r.randint(3,6)
    for i in range(rows):
        z=h*(.18+.67*i/rows)
        if r.random()<.26:
            b(-d*.5,0,z,48,w*.91,59,glass,glow*.73)
        else:
            col=r.randrange(5)
            lit=r.randint(1,5-col)
            if r.random()<.7:
                b(-d*.5,w*(-.36+.18*(col+(lit-1)*.5)),z,50,w*(lit*.18-.05),78,
                  r.choice((glass,glass,"#DCAD87")),glow*r.uniform(.58,1.25))
            else:
                for j in range(col,col+lit):
                    b(-d*.5,w*(-.36+.18*j),z,50,w*.113,94,glass,glow)
        if front and r.random()>.54:
            b(-d*.12,w*.5,z, d*.54,55,75,glass,glow*.59)


def skyline():
    r=Random(7207)
    for front,count,radius in ((False,72,26800),(True,46,17200)):
        for i in range(count):
            angle=360*i/count+r.uniform(-.9,.9)
            x=radius+r.randint(-2200,2300)
            # Two valleys along sightlines to the pilot light and main bridge.
            mass=.55+.2*cos(radians(3*angle+17))+.2*cos(radians(7*angle-30))
            height=(1480+mass*6880)*r.uniform(.5,1.34)
            if front:
                height*=.51
            if i in (3,17,26,40,67):
                height*=1.35
            width=r.randrange(930,1940) if front else r.randrange(1370,2250)
            tower(radial(angle,x), width, r.randrange(950,1920),height,r,front,r.randrange(5))
    for i,(a,w,h) in enumerate(((-21,995,6970),(19,1340,7450),(86,1230,7300),
                                (147,1750,5860),(189,990,7220),(250,1570,6030),(296,1220,6200))):
        f=radial(a,21300)
        b=f.b
        neon=("#78A4E2","#A49AD6","#5ABCBF")[i%3]
        b(0,0,.45*h,w,w,.9*h,DARK)
        b(0,0,.89*h,w*.81,w*.84,.18*h,NAVY)
        for s in SIDES:
            b(-.49*w,.46*w*s,h*.56,93,78,h*.67,neon,.17)
            b(-.47*w,.3*w*s,h*.66,105,43,h*.41,neon,.12)
        for j in range(4):
            b(0,0,h*(.9+.021*j),w*.87,w*.93,56,neon,.16)
        b(0,0,h,w*.56,w*.42,.13*h,IRON)
        b(0,0,h*1.09,74,75,h*.18,neon,.29)
        b(0,0,h*1.184,88,88,95,"#F7B19D",.21)
    # A low waterfront ribbon leaves open water before each urban block.
    for i in range(32):
        f=radial(i*11.25,14100)
        h=r.randrange(490,1180)
        f.b(0,0,-90,2300,3030,320,DARK)
        f.b(0,0,h*.5,1750,2600,h,NAVY)
        f.b(0,0,h,1800,2700,87,IRON)
        # A full-width luminous stripe here cuts through the enemy silhouettes.
        # Recessed warehouse doors alternate with short office windows.
        f.b(-910,0,h*.46,87,2380,h*.60,"#21364F")
        for j in (-1,0,1):
            office=(i+j)%4==0
            f.b(-965,775*j,h*.65,43,418 if office else 546,63,
                "#EFB891" if office else "#73ABD1",.13 if office else .075)
        for s in SIDES:
            f.b(-990,s*1100,119,64,51,227,IRON)
            f.b(-990,s*1100,224,74,78,52,"#EAB27A",.16)
        if i%3==1:
            for u in (-630,0,630):
                f.b(91,u,h+508,262,249,1105,IRON)
                f.b(91,u,h+917,270,256,128,RED)
                f.b(91,u,h+1067,125,121,40,"#FF9270",.3)


def bridge(f):
    """Twin ivory pylons over a low tidal road, sagging cables and suspension rods."""
    b=f.b
    b(0,0,1015,904,22300,156,DARK)
    # One shared foundation and crossbeam set for the two suspension faces.
    for y in (-10300,-5700,5700,10300):
        b(0,y,443,871,398,1246,NAVY)
        b(0,y,100,995,652,513,DARK)
    for y in (-4300,4300):
        b(0,y,-27,1940,1070,406,NAVY)
        b(0,y,155,1520,967,236,IRON)
        b(0,y,2277,1107,275,195,STEEL)
        b(0,y,3515,1055,270,134,STEEL)
        b(0,y,3630,1055,270,78,STEEL)
    for s in SIDES:
        b(s*427,0,1070,104,22300,106,IRON)
        b(s*469,0,1098,58,22300,27,"#78BCD9",.11)
        for y in (-4300,4300):
            b(s*538,y,1990,245,358,3980,STEEL)
            b(s*539,y,4019,239,325,183,IRON)
            b(s*539,y,4126,76,84,91,"#FA9876",.64)
            b(s*665,y,3223,36,96,1450,ICE,.38)
            b(s*665,y,1675,36,96,991,ICE,.28)
        for a,stop,n in ((-10600,-4300,13),(-4300,4300,22),(4300,10600,13)):
            last=None
            for j in range(n+1):
                t=j/n
                y=a+t*(stop-a)
                v=2*t-1 if a==-4300 else (t if a<0 else 1-t)
                z=1297+2633*v*v
                p=(521*s,y,z)
                if last:
                    f.rod(last,p,51,STEEL)
                    if s==-1:
                        rise=(z-last[2])/(y-last[1])
                        f.rod((521*s-26,last[1]+2,last[2]+2*rise),
                              (521*s-26,y-2,z-2*rise),17,COOL,.26)
                if j<n:
                    b(521*s,y,(z+1103)/2,24,24,z-1103,IRON)
                last=p
    for j in range(-14,15):
        b(-406,730*j,1227,24,22,248,IRON)
        b(-402,730*j,1350,67,58,29,"#FFD195",.49)


def cargo_ship(f):
    """Banded freighter with a raked bow, bridge, cargo stacks and registration plate."""
    r=Random(711)
    b=f.b
    for x,y,z,l,h,col in ((1140,0,-124,3940,158,"#863D48"),
                          (1280,63,-11,4100,147,INK),
                          (1340,92,147,4190,186,DARK),
                          (1390,139,246,4280,54,IRON)):
        b(0,y,z,x,l,h,col)
        for j in range(4):
            b(0,y+l/2+77+j*154,z,x*(.84-.22*j),154,h,col)
    b(-682,30,206,29,3950,47,SKY)
    b(-666,1645,91,44,289,161,INK)
    b(-697,-1628,206,12,107,18,ICE,.19)
    typeface(f,"07",-693,1655,90,17,EDGE,.12,12)
    for i in range(5):
        for j in (-1,0,1):
            n=r.randint(1,3)
            x,y=j*362, -706+i*572
            for k in range(n):
                z=406+k*266
                c=r.choice(("#326676","#645369","#416B99","#9D5543","#64778D","#6D8798"))
                b(x,y,z,346,560,266,c)
                if j==-1:
                    b(x-178,y,z+111,12,550,19,IRON)
                    for a in range(5):
                        b(x-176,y-218+a*104,z,9,38,209,DARK)
    b(0,-1521,609,999,758,752,STEEL)
    for i in range(3):
        b(0,-1530,675+i*197,1056,771,67,NAVY)
        for j in range(-2,3):
            b(-534,-1530+135*j,675+i*197,27,79,44,COOL,.24)
    b(0,-1527,1013,1271,950,98,IRON)
    b(0,-1557,1169,1141,710,172,NAVY)
    b(0,-1521,1281,1212,872,82,EDGE)
    for j in range(-2,3):
        b(-573,-1560+136*j,1179,16,116,104,ICE,.26)
    b(0,-1770,1463,297,268,277,RED)
    b(0,-1770,1600,311,286,95,DARK)
    b(0,-1363,1556,42,43,691,EDGE)
    b(0,-1363,1735,610,42,47,STEEL)
    b(0,-1363,1893,56,55,54,"#FD875F",.61)
    for s in SIDES:
        b(s*265,-1363,1800,26,28,164,STEEL)
        b(s*265,-1363,1883,47,43,46,ICE,.56)
    b(0,2360,382,23,25,339,EDGE)
    b(0,2360,543,35,36,36,ICE,.57)


def pilot(f):
    """Stepped daymark, gallery, lantern room and tiered cap."""
    b=f.b
    for i in range(4):
        b(0,0,-78+97*i,1470-180*i,1670-231*i,134,(DARK,NAVY,IRON,NAVY)[i])
    for i in range(7):
        color=("#97ABBA" if i%2==0 else "#A64F50")
        for a in (0,90):
            b(0,0,421+i*240,679-43*i,461-29*i,240,color,yaw=a)
        b(-341+i*21.5,0,446+i*240,12,65,118,NAVY)
        b(-346+i*21.5,0,446+i*240,13,41,89,"#FFD99B",.34)
    for z,w,h,c in ((2000,568,93,DARK),(2084,748,89,IRON),(2174,454,98,NAVY),
                    (2345,382,242,"#FFE6A7"),(2473,536,68,DARK),
                    (2549,439,92,RED),(2616,321,87,RED),(2682,175,71,RED)):
        b(0,0,z,w,w,h,c,.78 if z==2345 else 0)
    for a in range(4):
        q=f.at(0,0,0,90*a)
        q.b(-188,189,2356,44,43,322,DARK)
        q.b(-347,0,2220,23,699,19,STEEL)
        for j in (-347,0):
            q.b(-347,j,2173,15,16,129,IRON)
    b(0,0,2753,32,32,142,STEEL)
    b(0,0,2822,49,51,38,"#FF8761",.62)


def windmill(f,phase):
    b=f.b
    b(0,0,-72,687,679,302,NAVY)
    b(0,0,300,316,311,562,GOLD)
    for i in range(4):
        b(0,0,868+788*i,267-39*i,258-39*i,803,SKY)
    b(0,0,3697,562,287,251,IRON)
    b(-295,0,3697,219,188,190,EDGE)
    b(140,0,3863,49,52,56,"#FE936A",.59)
    for i in range(3):
        a=radians(phase+120*i)
        for radius,w,l,colour in ((310,112,529,STEEL),(859,179,573,EDGE),
                                   (1370,124,472,EDGE),(1734,78,286,SKY),(1923,67,99,RED)):
            b(-295,radius*cos(a),3697+radius*sin(a),96-radius*.015,l,w,colour,roll=degrees(a))


def horizon():
    model("Horizon")
    skyline()
    bridge(F.at(140,-8870,0,-88))
    pilot(F.at(-4790,-4860,0,-135))
    cargo_ship(F.at(-6130,1579,0,166))
    for i in range(3):
        windmill(radial(69+24*i,9540 if i!=1 else 10900),19+84*i)
    # Buoys between the berths, well below the danger readout.
    for i in range(13):
        f=radial(i*360/13+8, 4700 if i%2==0 else 5400)
        for z,w,h,c in ((-146,109,93,NAVY),(-98,121,37,RED),(-44,26,85,STEEL),(5,33,32,COOL)):
            f.b(0,0,z,w,w,h,c,.36 if z==5 else 0)


def district_sign(f,x,y,z,pixel,color,floor=False):
    """The same stencil appears on the fascia and at the perimeter of the deck."""
    rows = (
        ("....###....", "....#.#....", "..#######..", ".....#.....",
         ".#...#...#.", ".###.#.###.", "...#####..."),
        ("...#####...", "#.########.", "###########", "#.########.",
         "....#..#...", "....####...", ".....##...."),
        (".....###...", "....###....", ".##..#.....", ".####.####.",
         ".....#..##.", "....###....", "...###....."),
    )[f.act-1]
    for row,stencil in enumerate(rows):
        first=0
        for segment in stencil.split("."):
            count=len(segment)
            if count:
                v=(3-row)*pixel
                u=y+(first+count*.5-5.5)*pixel
                if floor:
                    f.b(x+v,u,z,pixel,count*pixel,.35,color)
                else:
                    f.b(x,u,z+v,10,count*pixel,pixel,color,.31)
            first+=count+1


def apron(n,root):
    """Keep the central line of fire free from bright paint, frame the outer loop."""
    c,t=PAINT[n-1],LIGHT[n-1]
    line="#D3DFDD"
    for k,(f,span) in enumerate(boundaries(root)):
        w=span/2-231
        for s in SIDES:
            f.paint(-210,s*(w+137)/2,9,w-137,line,.74)
            f.paint(-229,s*(w+137)/2,13,w-137,c,.76)
            f.paint(-227,s*139,45,16,line,.81)
            f.paint(-247,s*(w-11),41,17,c,.8)
            for i in range(8):
                f.paint(-174,s*(w-346+i*43),23,17,"#C3CDCA",.78,yaw=-32*s)
            # Colour band on the outer edge. Low enough for the spring arm to pass over.
            for i in range(3):
                f.b(6,s*(370+(w-405)*i/2),71,18,134,7,c)
                f.b(-4,s*(370+(w-405)*i/2),70,4,87,4,t,.32)
        f.paint(-191,0,24,232,c,.75)
        f.paint(-210,0,8,232,line,.76)
        district_sign(f,-319,0,.68,19,line,floor=True)
        for s in SIDES:
            f.paint(-309,s*150,134,17,c,.77)
            f.paint(-309,s*173,134,6,line,.76)
            for j in range(4):
                f.paint(-341,s*(425+j*315),9,77,line,.75)
        if k%2:
            for s in SIDES:
                for j in range(2):
                    typeface(f,">" if s>0 else "<",-327,s*(754+86*j),.68,12,
                             "#ADBEC2",depth=.33,floor=True)
    # Triangle chevrons are deliberately broken into strips with a dark lateral key.
    for a in SIDES:
        f=root.at(-a*1020,0,0,0 if a>0 else 180)
        if n==3:
            for s in SIDES:
                branch=f.at(0,90*s,0,43*s)
                for i in range(-4,5):
                    x=39-abs(i)*11
                    branch.paint(x,i*11,21,11,c,.77)
                    branch.paint(x-36,i*11,17,11,line,.76)
        else:
            for i in range(-6,7):
                x=42-abs(i)*12
                f.paint(x,i*13,20,13,c,.77)
                f.paint(x-46,i*13,21,13,line,.76)
        for s in SIDES:
            f.paint(-39,s*208,451,10,line,.71)
            f.paint(157,s*191,59,12,c,.72)
            for k in range(3):
                f.paint(117-k*32,172*s,16,17,line,.71)
            if root.act==2:
                for i in range(3):
                    f.paint(31-i*41,(284-11*i)*s,21,111-22*i,c,.74)
                f.paint(35,363*s,22,14,line,.71)
            elif root.act==3:
                for i in range(5):
                    f.paint(73-29*i,(263+abs(2-i)*23)*s,29,19,c,.74)
                    f.paint(73-29*i,(305+abs(2-i)*23)*s,29,11,line,.71)
    # Permanent gantry bays only. Empty golden corners looked like a real
    # drop marker after supplies switched to airborne deliveries.
    for x,y,dx,dy,yaw in BOXES[n-1]:
        f=root.at(x,y,0,yaw)
        for sx in SIDES:
            for sy in SIDES:
                u,v=(dx*.5+17)*sx,(dy*.5+17)*sy
                f.paint(u-23*sx,v,61,15,"#526D82",.92)
                f.paint(u,v-28*sy,15,42,"#526D82",.92)
                f.paint(u-65*sx,v,12,15,"#526D82",.92)
            for j in range(-3,4):
                f.paint((dx*.5+14)*sx,j*23,19,11,line,.9,yaw=-28)


def pier(f,w,d):
    b=f.b
    b(0,0,-59,d,w,257,NAVY)
    b(0,0,65,d+46,w+37,78,IRON)
    b(0,0,104,d+31,w+21,33,STEEL)
    for i in range(5):
        y=(i-2)*(w-172)/4
        b(-d*.5-8,y,-43,75,123,286,DARK)
        b(-d*.5-41,y,51,46,98,37,INK)
        b(-d*.5-56,y,51,27,71,21,COOL,.37)
        b(-d*.5-41,y,-47,52,84,136,INK)


def board(f,x,y,z,n,scale=1):
    """Backlit district symbol, flanked by an equipment stripe and a cantilever lip."""
    q=f.at(x,y,z,scale=scale)
    b=q.b
    b(0,0,0,78,523,326,IRON)
    b(-34,0,0,31,479,291,INK)
    b(-26,0,171,168,555,37,DARK)
    b(-32,0,-157,104,515,26,DARK)
    b(-55,-223,0,13,26,249,PAINT[n-1])
    for s in SIDES:
        b(-57,s*197,106,16,16,16,STEEL)
        b(-57,s*197,-106,16,16,16,STEEL)
    district_sign(q,-56,5,0,31,LIGHT[n-1])


def stack(f,w,h,r):
    """Secondary traffic only. Dark, thin corrugations and no glowing corner pieces."""
    for i in range(w):
        for j in range(r.randint(1,h)):
            c=r.choice(("#336384","#486C87","#995945","#634F6E","#36596E","#35646C"))
            q=f.at(0,540*i,j*276)
            q.b(0,0,136,267,526,269,c)
            for z in (24,247):
                q.b(-131,0,z,17,517,34,DARK)
            for k in range(7):
                q.b(-134,(k-3)*70,135,12,22,185,NAVY)
            for s in SIDES:
                q.b(0,259*s,140,260,17,227,NAVY)


def gatehouse(f,n):
    """The duty station at the rear berth. The orange twin ducts are a shared motif."""
    c,t=PAINT[n-1],LIGHT[n-1]
    pier(f,1750,892)
    b=f.b
    b(0,-141,384,687,862,542,NAVY)
    b(0,-141,574,714,912,116,DARK)
    b(-356,-141,365,48,827,309,IRON)
    for i in (-1,0,1):
        y=-190+i*204
        b(-382,y,373,32,186,284,DARK)
        b(-401,y,357,18,162,214,"#4B768F")
        b(-404,y,440,21,169,57,COOL,.22)
        for k in range(3):
            b(-419,y,319+k*32,11,171,11,STEEL)
    b(0,-141,657,846,1033,86,STEEL)
    b(-431,-141,647,22,891,38,c)
    for s in SIDES:
        b(-377,-151+s*421,383,46,49,459,DARK)
        b(-403,-151+s*421,466,24,21,205,t,.32)
    b(-364,-141,573,39,622,103,INK)
    postal(f,-392,-238,581,108,t,.29)
    typeface(f,"PORT",-393,-16,577,9,SKY,.21,9)
    b(-56,-238,792,423,477,231,IRON)
    vent(f,-271,-247,791,385,174,6)
    b(-84,161,936,59,51,554,DARK)
    for i in range(4):
        b(-84,161,1103-i*71,49,315,22,STEEL)
    b(-84,161,1237,39,31,50,"#FF9C72",.56)
    # Steel staircase, railings and an access console.
    for i in range(9):
        b(0,735-46*i,132+24*i,346,48,32,IRON)
    for s in SIDES:
        f.rod((176*s,762,224),(176*s,337,448),13,EDGE)
        for i in range(0,9,2):
            b(176*s,735-46*i,193+24*i,16,16,107,NAVY)
    b(-315,551,223,154,242,207,IRON)
    b(-387,549,250,37,208,84,DARK)
    b(-409,514,255,19,86,43,t,.21)
    for i in range(3):
        b(-407,589+17*i,255,16,8,17,EDGE)
    for s in SIDES:
        b(-114,-731+s*46,313,212,71,354,RED)
        b(-93,-731+s*46,503,99,61,28,EDGE)


def crane(f,n=1):
    """Cantilever gantry. A parcel is held between a narrow pair of slings."""
    c,t=PAINT[n-1],LIGHT[n-1]
    b=f.b
    pier(f,3530,1310)
    b(0,0,174,718,2965,108,NAVY)
    for x in (-350,350):
        b(x,0,214,74,3090,59,STEEL)
        for s in SIDES:
            y=1030*s
            b(x,y,268,257,563,131,DARK)
            b(x,y,346,203,515,95,IRON)
            for j in (-1,0,1):
                b(x-127,y+j*171,271,33,97,87,STEEL)
            f.rod((x,y,376),(x,559*s,1340),142,IRON,height=166)
            f.rod((x-79,y*.991,395),(x-79,569*s,1320),29,c,height=79)
            f.rod((x,635*s,1230),(x,1032*s,1190),78,NAVY)
            f.rod((x,790*s,891),(x,1032*s,1190),47,STEEL)
        # Open lattice truss with a long overhang and a short heel.
        b(x,-515,1420,138,4490,192,DARK)
        b(x,-514,1491,163,4534,57,c)
        b(x,-509,1327,151,4514,41,IRON)
        b(x,-520,1745,108,4427,80,STEEL)
        for j in range(15):
            y=-2690+j*291
            h0,h1=(1507,1719) if j%2==0 else (1719,1507)
            f.rod((x,y,h0),(x,y+291,h1),58,IRON)
            if j%3==0:
                b(x-91,y,1417,33,153,42,t,.37)
        for s in SIDES:
            f.rod((x,s*478,1757),(x,141,2443),94,STEEL,height=84)
        b(x,141,2452,132,222,105,c)
        b(x,141,2535,49,52,81,"#FC8560",.54)
        f.rod((x,151,2452),(x,-2660,1752),19,EDGE)
        f.rod((x,151,2452),(x,-1290,1752),18,EDGE)
        f.rod((x,151,2452),(x,1613,1752),19,EDGE)
    b(0,141,2452,795,171,92,STEEL)
    for y in (-2675,-600,619,1610):
        b(0,y,1450,849,155,213,IRON)
    b(0,1369,1665,919,761,486,NAVY)
    b(-409,1369,1738,151,735,98,c)
    b(0,1369,1930,948,797,62,IRON)
    vent(f,-492,1373,1566,651,127,4)
    # Driver's cab and raised catwalk on the backstay.
    b(-398,514,1128,386,462,345,STEEL)
    b(-430,514,1175,408,501,138,DARK)
    for j in (-1,0,1):
        b(-635,514+j*142,1175,19,123,110,"#83CADA",.22)
    b(-423,514,970,434,499,77,NAVY)
    b(-403,518,1307,514,520,65,c)
    b(-539,1113,943,197,796,56,DARK)
    for i in range(6):
        b(-618,763+i*142,1026,19,21,139,STEEL)
    b(-618,1116,1107,21,782,27,c)
    board(f,-539,-297,1573,n,1.27)
    b(-455,-298,1486,142,763,204,DARK)
    # The trolley has a believable crossbeam above both hangers. Below is a blue ISO load.
    y=-1880
    b(0,y,1286,877,483,132,STEEL)
    b(-433,y,1301,61,387,74,NAVY)
    for i in range(5):
        b(-474,y+(i-2)*57,1306,25,31,61,GOLD,roll=-25)
    for x in SIDES:
        for s in SIDES:
            f.rod((129*x,y+95*s,1245),(129*x,y+252*s,751),19,STEEL)
    b(0,y,755,382,791,95,DARK)
    b(0,y,721,358,775,59,GOLD)
    stack(f.at(0,y,337,scale=1.35),1,1,Random(13))
    # Delivery apron and guide beacon, visible through the legs.
    for k in (-1,1):
        stack(f.at(-181,k*519,125),1,2,Random(k+3))
        b(-587,k*1531,397,64,61,565,NAVY)
        b(-587,k*1531,681,74,71,116,t,.61)


def tank(f,tint):
    """Cryogenic tank assembled from stepped steel courses, service ladder and relief line."""
    b=f.b
    # Cross-sections use three aspect ratios to form stepped shoulders.
    for z,w,h,c in ((108,876,216,DARK),(273,777,131,STEEL),
                    (769,861,891,"#A5BDCC"),(1263,858,96,NAVY),
                    (1387,861,152,EDGE),(1500,713,86,STEEL),(1577,540,87,EDGE),
                    (1654,326,94,IRON)):
        b(0,0,z,w,w*.53,h,c)
        b(0,0,z,w*.53,w,h,c)
        b(0,0,z,w*.795,w*.795,h,c)
    for z,c in ((346,IRON),(484,IRON),(1038,IRON),(1201,DARK),(1263,tint),(1458,IRON)):
        for dx,dy in ((1,.56),(.56,1),(.81,.81)):
            b(0,0,z,889*dx,889*dy,31,c,.34 if c==tint else 0)
    for u in (-46,46):
        b(-394,265+u,886,23,24,1459,DARK)
    for i in range(16):
        b(-400,265,207+i*91,27,128,15,IRON)
    b(-447,-134,777,49,55,481,NAVY)
    for i in range(6):
        b(-471,-134,613+i*67,19,31,35,ICE,.3)
    for y in (-115,102):
        b(0,y,1784,92,93,266,IRON)
        b(0,y,1907,128,142,54,DARK)
        b(0,y,1952,86,85,52,ICE,.21)
    b(62,-499,746,146,116,1376,IRON)
    b(62,-378,1448,151,363,114,STEEL)
    for z in (293,1172):
        b(62,-498,z,194,173,82,NAVY)
    for i in range(3):
        b(-454,-19+i*54,759,26,27,201,STEEL)


def snow(f,x,y,z,h,t):
    for i in range(4):
        a=i*pi/2
        for u,v,w,l in ((0,23,7,58),(-8,29,9,11),(8,29,9,11),
                        (-16,37,9,11),(16,37,9,11),(25,23,7,7)):
            f.b(x,y+(cos(a)*u-sin(a)*v)*h,z+(sin(a)*u+cos(a)*v)*h,
                4*h,w*h,l*h,t,.22,roll=90*i)


def coldstore(f):
    t=LIGHT[1]
    b=f.b
    pier(f,5300,1680)
    tank(f.at(-183,-1950,121,scale=1.14),t)
    tank(f.at(-136,-937,121,scale=.84),t)
    tank(f.at(125,2134,121,scale=.915),t)
    b(0,584,632,1200,2128,1042,IRON)
    b(0,584,1151,1323,2236,123,EDGE)
    b(-602,584,745,187,2130,724,NAVY)
    b(-710,584,1110,48,2049,46,t,.36)
    for y in (-87,568,1226):
        fan(f,-722,y,761,616,.77)
    for y in (-329,309,946,1539):
        b(-706,y,243,119,85,294,STEEL)
    for j in range(3):
        b(15,244,1271+j*143,188,2035,102,STEEL)
        for y in (-693,-120,748,1185):
            b(15,y,1271+j*143,207,104,129,NAVY)
        f.rod((15,1241,1271+j*143),(15,1551,1138+j*77),92,IRON)
        b(15,1551,899+j*77,107,112,530,IRON)
    # Two distinct silhouettes. A flake face and the district plate are visible from spawn.
    b(-172,-123,1541,444,561,668,IRON)
    board(f,-434,-123,1582,2,1.29)
    b(-166,642,1510,483,798,528,STEEL)
    b(-407,642,1510,78,688,452,NAVY)
    snow(f,-462,642,1510,3.7,t)
    for i in SIDES:
        b(-438,642+i*275,1502,63,33,326,t,.29)
    for i in range(4):
        y=-2118+i*333
        b(-652,y,176,175,295,117,DARK)
        b(-685,y,261,105,219,115,STEEL)
        b(-748,y,277,23,157,39,ICE,.26)
    for y in (-2484,2497):
        b(-730,y,272,61,59,315,DARK)
        b(-730,y,443,68,67,81,t,.48)


def post_tug(f):
    """A small transfer launch waiting for the first sacks from the intake ramp."""
    b=f.b
    b(0,0,-91,828,2232,196,INK)
    b(0,0,16,901,2240,175,NAVY)
    b(0,0,104,954,2290,63,STEEL)
    b(0,0,43,926,2256,58,PAINT[0])
    for i in range(4):
        b(0,1184+i*116,4,876-i*191,117,230,NAVY)
        b(0,1184+i*116,107,899-i*191,121,61,EDGE)
    for i in range(8):
        b(-468,(i-3.5)*276,22,98,160,214,INK)
        b(-469,(i-3.5)*276,75,107,161,47,IRON)
    # Cab, registration, intake hatch, open roof rail.
    b(0,346,317,683,785,397,EDGE)
    b(-347,346,381,57,765,169,DARK)
    for i in range(4):
        b(-373,84+i*172,377,26,141,121,"#90CCD3",.21)
    b(-379,319,215,63,533,105,NAVY)
    postal(f,-418,230,215,108,LIGHT[0],.32)
    typeface(f,"07",-418,442,215,13,WHITE,.25,8)
    b(0,352,528,825,910,92,PAINT[0])
    b(0,352,576,753,890,52,STEEL)
    b(128,346,815,47,54,463,IRON)
    b(128,346,965,79,431,51,SKY)
    for s in SIDES:
        b(128,346+s*166,1014,47,41,135,IRON)
        b(128,346+s*166,1094,68,65,65,LIGHT[0],.54)
        b(s*318,-235,429,143,182,647,RED)
        b(s*318,-235,746,185,208,124,DARK)
        b(s*318,-235,621,164,197,94,EDGE)
        for k in range(4):
            b(s*378,856+76*k,212,21,24,181,IRON)
        b(s*378,970,311,32,297,31,STEEL)
    stack(f.at(-122,-765,137,scale=.86),1,1,Random(7))
    b(0,1329,183,242,196,106,IRON)
    b(0,1329,286,42,42,127,STEEL)
    b(0,1329,365,66,69,95,COOL,.46)


def train(f):
    """Clockwise courier service on a raised guideway. The cab points towards +Y."""
    b=f.b
    dark="#553A42"
    red="#D35732"
    t=LIGHT[2]
    b(0,0,655,616,10680,189,NAVY)
    b(0,0,743,776,10698,83,STEEL)
    for x in SIDES:
        b(307*x,0,808,39,10680,76,DARK)
        b(316*x,0,860,61,10695,37,IRON)
        b(345*x,0,665,42,10686,43,RED)
        b(348*x,0,596,33,10674,29,GOLD,.21)
    for j in range(-2,3):
        y=j*2380
        b(0,y,34,1030,744,441,DARK)
        b(0,y,298,553,410,533,IRON)
        b(0,y,530,778,562,144,STEEL)
        for a in SIDES:
            f.rod((0,y+a*190,195),(0,y+a*692,566),174,IRON)
            b(-321,y+132*a,326,115,65,361,NAVY)
            b(-352,y+132*a,348,79,48,236,GOLD,.22)
        b(-442,y,679,138,213,193,DARK)
        b(-467,y,726,135,172,31,EDGE)
        b(-488,y,718,101,108,35,t,.29)
    for j in range(-10,11):
        y=477*j
        b(-377,y,843,32,53,176,DARK)
        b(-378,y,957,48,49,55,RED)
    b(-379,0,934,37,10686,24,STEEL)
    # Coach bogies and passenger windows.
    for i in range(3):
        y=976-i*1693
        q=f.at(0,y)
        m=q.b
        m(0,0,933,554,1637,128,DARK)
        m(0,0,1038,652,1639,171,red)
        m(0,0,1175,609,1641,116,EDGE)
        m(0,0,1290,561,1614,163,"#AEB9BD")
        m(0,0,1400,549,1538,96,red)
        m(0,0,1454,337,968,49,IRON)
        for s in SIDES:
            m(0,s*579,879,618,261,152,INK)
            for a in SIDES:
                m(a*308,s*579,904,47,201,67,IRON)
                m(a*311,s*576,904,57,119,38,DARK)
            m(-302,s*659,1273,85,178,357,IRON)
            m(-342,s*659,1305,34,117,137,INK)
            m(-361,s*659,1313,17,85,96,"#FAB780",.21)
        m(-318,0,1298,97,1055,154,DARK)
        for k in range(-3,4):
            m(-361,k*144,1304,29,121,99,"#FFE4A7",.23)
        m(-332,0,1040,21,1079,87,dark)
        for j in range(3):
            typeface(q,">",-357,166+j*145,1042,17,WHITE,.13,26)
        postal(q,-365,-271,1041,110,WHITE,.11)
        if i>0:
            m(0,840,1135,484,141,407,DARK)
            for j in (-1,0,1):
                m(0,843+29*j,1135,515,15,371,STEEL)
    # A stepped, raked cab shell and three headlamps.
    q=f.at(0,1802)
    m=q.b
    for j in range(5):
        h=370-j*53
        m(0,74+j*138,973+h*.5,665-j*55,143,h,EDGE)
        m(0,74+j*138,1014,683-j*55,149,139,red)
        m(0,74+j*138,933,611-j*55,147,95,DARK)
    m(0,117,1370,549,279,131,red)
    m(0,261,1289,641,175,201,NAVY,pitch=0,roll=-36)
    m(-309,224,1294,48,154,114,"#93C4D8",.17,roll=-36)
    m(0,679,1060,433,97,119,DARK)
    m(0,721,1072,356,42,51,WHITE,.63)
    for s in SIDES:
        m(220*s,642,1062,79,181,38,WHITE,.49)
    # Overhead switch frames and power pickups.
    for i in (-1,0,1):
        y=i*3440+294
        for s in SIDES:
            b(513*s,y,1281,107,135,1230,IRON)
            b(516*s,y,1830,117,149,92,red)
            f.rod((514*s,y,1545),(285*s,y,1830),71,NAVY)
        b(0,y,1849,1212,137,133,DARK)
        for u in range(3):
            b((u-1)*200,y,1744,75,131,121,RED)
        if i==0:
            board(f,-585,y,1740,3,1.19)
        else:
            b(-588,y,1756,114,212,261,RED)
            b(-646,y,1756,42,126,193,t,.37)
    for s in SIDES:
        b(s*177,0,1683,21,10674,19,STEEL)
    for i in range(3):
        y=976-i*1693
        f.rod((0,y+200,1464),(0,y+417,1571),26,DARK)
        f.rod((0,y+417,1571),(0,y+279,1669),26,DARK)
        b(0,y+279,1667,448,41,34,IRON)
    # Both ends run into enclosed transfer stations, visible from the side aisles.
    for s in SIDES:
        y=5550*s
        b(0,y,36,1953,1380,455,NAVY)
        b(0,y,578,1600,1040,1006,IRON)
        b(0,y,1257,1637,1042,879,DARK)
        b(0,y,1588,1643,1152,124,red)
        b(0,y,1746,1889,1298,127,STEEL)
        b(0,y,1900,1090,938,192,IRON)
        vent(f,-588,y,1900,796,137,4)
        b(-824,y,1186,75,732,328,NAVY)
        typeface(f,"07",-866,y,1186,36,SKY,.17,23)
        b(-809,y,687,132,1098,106,DARK)
        b(-862,y,708,82,876,39,t,.26)
        for x in SIDES:
            b(x*636,y-s*526,1108,268,379,1139,IRON)
            b(x*649,y-s*723,1183,111,57,462,t,.29)
        b(0,y-s*539,1641,1634,388,77,red)
        b(0,y-s*531,777,992,358,81,NAVY)


def return_lock(f):
    """The split flood gate hides the lower skyline behind the final encounter."""
    b=f.b
    c,t=PAINT[3],LIGHT[3]
    shell="#4C4F70"
    steel="#7D84A9"
    pier(f,5340,1370)
    b(27,0,715,368,3560,1230,INK)
    for s in SIDES:
        # Lower louvred shutters are dark enough for a legible boss silhouette.
        b(-162,s*680,598,73,1264,944,DARK)
        for j in range(8):
            b(-196,s*676,229+j*109,46,1173,66,"#314360")
        b(-203,49*s,611,94,73,974,IRON)
        b(-238,101*s,611,21,23,926,c,.15)
        for u in range(3):
            b(-225,s*(188+u*456),611,124,49,988,NAVY)
        y=1573*s
        # Counterweights, switchgear and service ladders.
        b(0,y,925,851,911,1619,shell)
        b(0,y,1827,777,785,255,steel)
        b(0,y,2027,563,569,163,IRON)
        b(0,y,2192,304,431,205,DARK)
        for u in SIDES:
            b(-413,y+u*349,1013,182,164,1737,DARK)
            b(-490,y+u*354,1223,57,48,1135,t,.34)
            b(-475,y+u*354,452,92,85,201,c)
            b(-64,y+111*u,2431,52,65,488,steel)
            b(-64,y+111*u,2689,67,71,98,t,.45)
        for z in (304,904,1607):
            b(-436,y,z,111,572,107,steel)
        vent(f,-461,y,582,394,353,6)
        # Large square service reels.
        for x,w,col,light in ((-426,538,INK,0),(-477,461,steel,0),
                              (-513,380,c,.16),(-539,301,DARK,0),(-570,163,t,.32)):
            b(x,y,1231,89,w*.48,w,col,light)
            b(x,y,1231,89,w,w*.48,col,light)
            b(x,y,1231,89,w*.79,w*.79,col,light)
        f.rod((0,y+434*s,1764),(0,y+986*s,857),223,shell)
        b(0,y+854*s,546,622,339,860,shell)
        for j in range(3):
            b(-321,y+854*s,412+j*167,77,328,93,DARK)
            b(-352,y+854*s,425+j*167,42,226,36,c,.27)
        b(0,y+835*s,1154,131,197,416,steel)
        b(0,y+835*s,1381,128,196,81,t,.46)
    b(0,0,1260,662,2488,449,IRON)
    b(-239,0,1285,239,2456,282,DARK)
    b(-308,0,1091,116,2378,75,shell)
    b(-362,0,1087,52,2221,31,t,.21)
    b(0,0,1524,734,2388,99,shell)
    b(0,0,1646,633,1687,157,steel)
    b(0,0,1757,484,1487,104,DARK)
    for s in SIDES:
        f.rod((0,1211*s,2013),(0,470*s,1647),141,steel)
        f.rod((-104,1211*s,2013),(-104,470*s,1647),46,c)
        for i in range(3):
            typeface(f,">" if s<0 else "<",-381,s*(471+i*202),1296,32,
                     t if i==0 else steel,.28 if i==0 else .06,33)
        b(-321,s*439,1590,132,135,313,NAVY)
    board(f,-434,0,1450,4,1.46)
    b(-258,0,1447,313,483,368,DARK)
    b(-245,0,1757,148,916,58,t,.35)
    for j in range(-5,6):
        b(0,89*j,1848,334,46,121,IRON)


def airship(f):
    """Stepped fabric envelope, tail vanes, cable cradle and glazed observation car."""
    b=f.b
    peach, cream, trim = "#DC8864", "#ECC6A7", "#974859"
    # Each course wraps the nose and tail in one band, keeping the silhouette legible at distance.
    for z,width,depth,tone in (
        (335,1090,237,cream),(268,1630,404,cream),(194,2010,561,peach),
        (115,2240,674,peach),(38,2380,723,peach),(-39,2380,723,trim),
        (-116,2260,669,cream),(-193,2020,551,STEEL),(-270,1650,399,IRON),
        (-338,1130,264,NAVY),
    ):
        b(0,0,z,depth,width,79,tone)
    for s in SIDES:
        b(0,s*702,-35,789,111,478,trim)
        b(0,s*702,217,531,110,124,trim)
        b(0,s*702,-248,469,108,110,trim)
        b(0,s*694,-41,803,29,432,peach)
        for k in range(3):
            b(0,-1012-109*k,s*(176+59*k),114,132,244,trim)
        b(0,-1226,s*294,124,71,191,cream)
        b(s*300,-1070,-42,485,281,54,trim)
        b(s*557,-1070,-42,49,238,62,"#FFDA9B",.23)
        # Cradle cables are angled in both axes. All four terminate in the cabin roof.
        for a in SIDES:
            f.rod((s*191,a*647,-248),(s*144,a*297,-559),32,DARK)
        b(s*238,0,74,285,551,97,peach)
    for w,z,x in ((504,193,-283),(319,115,-370),(162,38,-370)):
        b(x,0,z,44,w,59,cream)
    b(0,0,-562,439,933,77,DARK)
    b(0,0,-674,356,839,207,NAVY)
    b(0,0,-755,389,883,57,peach)
    b(0,0,-805,335,634,52,DARK)
    for k in range(-3,4):
        b(0,k*112,-659,373,77,88,"#FFDAA3",.19)
    for s in SIDES:
        b(0,477*s,-647,168,91,127,trim)
        b(0,526*s,-647,146,28,63,"#FFCA8F",.27)


def air_dock(f):
    """A mooring mast and passenger platform on the otherwise open side of the quay."""
    b=f.b
    pier(f,1970,883)
    b(0,0,305,578,1711,388,NAVY)
    b(0,0,503,779,1822,111,DARK)
    b(-394,0,498,21,1784,36,PAINT[0])
    b(0,0,611,407,390,158,IRON)
    for k in range(-4,5):
        b(-295,k*175,363,44,146,94,"#FFD1A9",.17)
    for s in SIDES:
        b(0,794*s,835,108,108,631,IRON)
        b(0,794*s,1107,188,196,73,PAINT[0])
        b(0,794*s,1173,123,135,68,LIGHT[0],.21)
        f.rod((0,794*s,1061),(0,s*416,628),51,STEEL)
    b(0,0,1161,179,166,1061,IRON)
    b(0,0,1390,268,245,119,NAVY)
    b(0,0,1709,296,355,156,DARK)
    b(0,0,1814,216,231,86,LIGHT[0],.24)
    for s in SIDES:
        f.rod((0,794*s,1106),(0,0,1692),19,STEEL)


def generator(f,phase):
    """Service tower with four vane groups and an interrupted cyan housing."""
    b=f.b
    pier(f,1080,774)
    b(0,0,467,608,697,712,NAVY)
    b(0,0,709,686,822,111,IRON)
    b(-343,0,708,37,694,33,"#7DCBC6",.16)
    vent(f,-311,0,414,451,302,5)
    for s in SIDES:
        b(0,406*s,391,258,176,562,DARK)
        b(-85,408*s,402,148,125,465,PAINT[0])
        b(-162,408*s,391,25,61,345,"#8176B3",.16)
        b(35,307*s,946,234,130,493,IRON)
        b(-33,314*s,851,152,153,103,DARK)
        b(49,231*s,1274,76,62,355,NAVY)
        b(49,224*s,1459,84,81,81,STEEL)
        b(49,224*s,1509,46,42,46,LIGHT[0],.22)
    # A dark backing plate separates the rotor from the skyline and HUD.
    for z,width in ((0,724),(-184,625),(184,625),(-286,431),(286,431)):
        b(0,0,1086+z,361,width,144,DARK)
    for j in range(12):
        a=30*j
        c,s=cos(radians(a)),sin(radians(a))
        b(-164,c*345,1086+s*345,137,87,190,NAVY,roll=a)
        b(-231,c*349,1086+s*349,39,39,151,
          "#9A88D2" if j%3==0 else "#71C7BE",.19,roll=a)
    for j in range(4):
        a=phase+90*j
        c,s=cos(radians(a)),sin(radians(a))
        for r,t,width,height,color in (
            (137,0,151,64,IRON),(217,39,132,86,STEEL),(266,96,54,87,"#79BAB5"),
        ):
            b(-208,r*c-t*s,1086+r*s+t*c,64,width,height,color,roll=a)
    for x,w,col in ((-248,164,INK),(-267,125,"#7785BC"),(-281,66,"#94C4D2")):
        b(x,0,1086,47,w,w,col,roll=phase)


def zone_name(n,act):
    return f"Zone{n}" if act==1 else f"Act{act}Zone{n}"


def zone(n,act):
    model(zone_name(n,act))
    root=Frame(act=act)
    apron(n,root)
    gatehouse(root.at(-3140,1750,0,156),n)
    if n==1:
        crane(root.at(5360,1450,0,8,scale=.94))
        f=root.at(4810,-2703,0,-22)
        pier(f,2090,1230)
        stack(f.at(-280,-767,122),4,3,Random(72))
        stack(f.at(209,-784,122),4,3,Random(56))
        post_tug(root.at(160,3615,0,82))
    elif n==2:
        coldstore(root.at(4930,-100,0,-7))
        f=root.at(270,3680,0,97)
        pier(f,2900,1215)
        for i in range(3):
            tank(f.at(67,(i-1)*829,117,scale=(.61,.81,.69)[i]),LIGHT[1])
    elif n==3:
        train(root.at(4860,-597,0,12))
        crane(root.at(-27,5630,0,99,scale=.8),n)
    else:
        return_lock(root.at(5220,0,0,0,.921))
        train(root.at(440,6830,0,86,scale=.76))
    if act==2:
        # Offset to the left of the combat readout. Clear the tallest cold-store roof.
        y=(-4820,-6530,-4050,-5250)[n-1]
        airship(root.at(9680,y,3420,-23,1.30))
        airship(root.at(-9960,1870,3170,169,1.04))
        air_dock(root.at(0,-3840,0,-90))
    elif act==3:
        for s in SIDES:
            generator(root.at(2630,2885*s,0,45*s),n*17+s*24)
        generator(root.at(-3190,-2570,0,-141,.92),13*n)


def _xyz(p):
    from mathutils import Vector
    return Vector((p[0],-p[1],p[2]))


def _aim(obj, p, target):
    obj.location=_xyz(p)
    obj.rotation_euler=(_xyz(target)-obj.location).to_track_quat("-Z","Y").to_euler()


def stage():
    """Blender-only inspection rig. Geometry for UE is restricted to vox.model parts."""
    import bpy
    import vox
    vox._finish()
    scene=bpy.context.scene
    scene.render.engine='CYCLES'
    scene.cycles.use_denoising=True
    scene.cycles.use_adaptive_sampling=True
    scene.cycles.samples=20
    scene.cycles.max_bounces=3
    scene.cycles.diffuse_bounces=1
    scene.cycles.glossy_bounces=2
    scene.render.threads_mode='FIXED'
    scene.render.threads=8
    scene.render.image_settings.file_format='PNG'
    scene.render.image_settings.color_mode='RGB'
    scene.view_settings.look='AgX - Medium High Contrast'
    scene.render.resolution_percentage=100
    scene.render.resolution_x=1280
    scene.render.resolution_y=720
    rig=bpy.data.collections.new("Inspection | studio rig · Blender only")
    scene.collection.children.link(rig)
    def obj(name, data):
        o=bpy.data.objects.new(name,data)
        rig.objects.link(o)
        return o
    cam=obj("Inspection",bpy.data.cameras.new("Lens"))
    cam.data.clip_start=1
    cam.data.clip_end=98000
    cam.data.lens=23
    scene.camera=cam
    _aim(cam,(-1540,68,205),(870,8,34))

    def lamp(name, p, target, color, power, size, sun=False):
        data=bpy.data.lights.new(name,"SUN" if sun else "AREA")
        data.color=color
        data.energy=power
        if not sun:
            data.shape='DISK'
            data.size=size
        else:
            data.angle=radians(6)
        _aim(obj(name,data),p,target)
    lamp("Lunar",(-5700,-4330,6890),(0,0,0),(.68,.81,1),2.25,0,True)
    lamp("Coastal bounce",(5500,3670,3075),(0,0,0),(.57,.66,1),1.31,0,True)
    lamp("Apron sky",(-320,0,3150),(0,0,0),(.72,.89,1),4200000,4850)
    for a in SIDES:
        for s in SIDES:
            lamp("Ballast",(2070*a,1890*s,613),(873*a,697*s,0),(.53,.84,1),930000,263)
    world=scene.world
    world.use_nodes=True
    nt=world.node_tree
    nodes=nt.nodes
    link=nt.links.new
    bg=nodes.get('Background')
    ray=nodes.new('ShaderNodeLightPath')
    mix=nodes.new('ShaderNodeMixRGB')
    link(ray.outputs['Is Camera Ray'],mix.inputs[0])
    mix.inputs[1].default_value=(.105,.165,.3,1)
    coord=nodes.new("ShaderNodeTexCoord")
    sep=nodes.new("ShaderNodeSeparateXYZ")
    mapping=nodes.new("ShaderNodeMapRange")
    mapping.inputs[1].default_value=0
    mapping.inputs[2].default_value=-.55
    ramp=nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color=(.115,.24,.436,1)
    ramp.color_ramp.elements[1].color=(.005,.012,.041,1)
    ramp.color_ramp.elements.new(.36).color=(.034,.069,.18,1)
    link(coord.outputs['Normal'],sep.inputs[0])
    link(sep.outputs[2],mapping.inputs[0])
    link(mapping.outputs[0],ramp.inputs[0])
    link(ramp.outputs[0],mix.inputs[2])
    link(mix.outputs[0],bg.inputs[0])
    # Distance falloff is composited so geometry stays editable and uniform in the exchange.
    scene.use_nodes=True
    scene.view_layers[0].use_pass_mist=True
    world.mist_settings.start=2700
    world.mist_settings.depth=39500
    world.mist_settings.falloff='LINEAR'
    nt=scene.node_tree
    nodes=nt.nodes
    link=nt.links.new
    nodes.clear()
    render=nodes.new("CompositorNodeRLayers")
    render.location=(-780,10)
    mist=nodes.new("CompositorNodeValToRGB")
    mist.location=(-517,-87)
    mist.color_ramp.elements[0].color=(0,0,0,1)
    mist.color_ramp.elements[1].color=(0,0,0,1)
    mist.color_ramp.elements.new(.84).color=(.7,.7,.7,1)
    mist.color_ramp.elements.new(.995).color=(.7,.7,.7,1)
    mix=nodes.new('CompositorNodeMixRGB')
    mix.location=(-174,73)
    mix.inputs[2].default_value=(.078,.164,.384,1)
    glow=nodes.new("CompositorNodeGlare")
    glow.glare_type='FOG_GLOW'
    glow.quality='HIGH'
    glow.threshold=.84
    glow.mix=-.38
    glow.size=7
    glow.location=(45,82)
    out=nodes.new("CompositorNodeComposite")
    out.location=(265,84)
    link(render.outputs['Image'],mix.inputs[1])
    link(render.outputs['Mist'],mist.inputs[0])
    link(mist.outputs[0],mix.inputs[0])
    link(mix.outputs[0],glow.inputs[0])
    link(glow.outputs[0],out.inputs[0])
    # Water and wetness approximate the runtime treatment for inspection.
    sea=obj("Water · inspection plane",bpy.data.meshes.new("Tide"))
    sea.data.from_pydata([(-45000,-45000,-175),(45000,-45000,-175),
                          (45000,45000,-175),(-45000,45000,-175)],[],[(0,1,2,3)])
    m=bpy.data.materials.new("Water · inspection")
    m.use_nodes=True
    bsdf=m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value=(.015,.069,.117,1)
    bsdf.inputs["Metallic"].default_value=.54
    bsdf.inputs["Roughness"].default_value=.18
    sea.data.materials.append(m)
    deckmesh=bpy.data.objects['Deck'].data
    m=deckmesh.materials[0].copy()
    m.name="Deck · inspection"
    deckmesh.materials[0]=m
    bsdf=m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Metallic"].default_value=.12
    tex=m.node_tree.nodes.new("ShaderNodeTexNoise")
    tex.location=(-760,-531)
    tex.inputs["Scale"].default_value=6
    tex.inputs["Detail"].default_value=3.4
    tone=m.node_tree.nodes.new("ShaderNodeValToRGB")
    tone.location=(-491,-542)
    tone.color_ramp.elements[0].position=.36
    tone.color_ramp.elements[1].position=.64
    tone.color_ramp.elements[0].color=(.26,.26,.26,1)
    tone.color_ramp.elements[1].color=(.56,.56,.56,1)
    m.node_tree.links.new(tex.outputs[0],tone.inputs[0])
    m.node_tree.links.new(tone.outputs[0],bsdf.inputs["Roughness"])
    # Source meshes remain unscaled. Arrange instances and swap the active bay separately.
    for name in ("Cargo1","Cargo2","Cargo3","Cargo4","SealCrate"):
        o=bpy.data.objects[name]
        o.hide_viewport=o.hide_render=True
    return rig


def show_bay(rig,n,act=1,closeup=False):
    import bpy
    for o in list(rig.objects):
        if o.get('inspection_clone',False):
            bpy.data.objects.remove(o,do_unlink=True)
    for a in range(1,4):
        for j in range(1,5):
            o=bpy.data.objects[zone_name(j,a)]
            o.hide_render=o.hide_viewport=(act!=a or n!=j)
    def prop(name,p,yaw=0,scale=(1,1,1)):
        o=bpy.data.objects.new("Bay · "+name,bpy.data.objects[name].data)
        o.location=_xyz(p)
        o.rotation_euler[2]=-radians(yaw)
        o.scale=scale
        o['inspection_clone']=True
        rig.objects.link(o)
    for x,y,dx,dy,yaw in BOXES[n-1]:
        prop(f"Cargo{n}",(x,y,0),yaw,(dx/500,dy/270,1))
    if closeup:
        for x,y in DISPLAY_CRATES[n-1]:
            prop("SealCrate",(x,y,0))


def render(rig, names, draft=False):
    import bpy
    scene=bpy.context.scene
    path=ROOT/("Saved/PixelShift/Port" if draft else "Docs/PixelShift/04-art")
    path.mkdir(exist_ok=True,parents=True)
    if draft:
        scene.cycles.samples=4
        scene.render.resolution_x=816
        scene.render.resolution_y=459
    # Shoulder-height camera at the entrance, rear, shore and a cargo closeup.
    views={
        "01": (1,(-1540,68,205),(870,8,34),22),
        "02": (2,(-1540,68,205),(870,8,34),22),
        "03": (3,(-1540,68,205),(870,8,34),22),
        "04": (4,(-1540,68,205),(870,8,34),22),
        "west": (1,(240,1320,252),(-2350,-2240,286),23),
        "north": (2,(1023,770,282),(1580,3700,600),21),
        "detail": (1,(-550,590,202),(-145,145,95),39),
        "berth": (1,(3140,1800,3440),(0,0,18),18),
        "ship": (1,(-780,-877,370),(-4950,1720,444),23),
    }
    for name in names:
        # "2-01" uses the same camera as "01" with act two geometry.
        prefix,_,view=name.rpartition("-")
        bay,p,target,lens=views[view]
        show_bay(rig,bay,int(prefix) if prefix else 1,closeup=view=="detail")
        scene.camera.data.lens=lens
        _aim(scene.camera,p,target)
        scene.render.filepath=str(path/("port-"+name+".png"))
        bpy.ops.render.render(write_still=True)


def main():
    args=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    deck()
    wharf()
    horizon()
    seal()
    for n in range(1,5):
        cargo(n)
        zone(n,1)
    for act in (2,3):
        for n in range(1,5):
            zone(n,act)
    rig=stage()
    show_bay(rig,1)
    import vox
    total=0
    for name,(o,_pivot,pal) in vox._objects.items():
        total+=len(pal)
        size=(500,270,255) if name.startswith("Cargo") else ((190,)*3 if name=="SealCrate" else None)
        xyz=list(zip(*(v.co for v in o.data.vertices)))
        lo=[round(min(v),3) for v in xyz]
        hi=[round(max(v),3) for v in xyz]
        print("BOUNDS",name,len(pal),lo,hi)
        if size:
            assert lo==[-size[0]/2,-size[1]/2,0] and hi==[size[0]/2,size[1]/2,size[2]],name
        if name=="Deck":
            assert lo[:2]==[-1800,-1600] and hi[:2]==[1800,1600] and hi[2]<1
        if "Zone" in name:
            assert max(z for x,y,z in zip(*xyz) if abs(x)<1780 and abs(y)<1580)<1.1
        if name=="Horizon":
            assert max(v.co.length for v in o.data.vertices)<40000
        assert len(pal)<=5500
    print("TOTAL",total)
    assert total<=30000
    if "--draft" not in args:
        save("Port")
    if "--proof" in args:
        names=args[args.index("--proof")+1].split(",")
        if "all" in names:
            names=["01","02","03","04","west","north","detail","berth","ship"]
            names.extend(f"{act}-0{n}" for act in (2,3) for n in range(1,5))
        render(rig,names,"--draft" in args)


if __name__=="__main__":
    main()
