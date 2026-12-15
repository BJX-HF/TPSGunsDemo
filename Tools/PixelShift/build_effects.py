"""Original rigid effects for PixelShift. Coordinates in game centimetres."""
from math import cos, hypot, radians, sin

NAMES = {"OrbitBlade", "WingBot", "Ember", "SkySpark"}


def make_effects(model, box):
    """Use the caller's vox session. Never reset the scene on import."""
    def block(x, y, z, dx, dy, dz, rgb, glow=.025, yaw=0, roll=0):
        box((x,y,z), (dx,dy,dz), rgb, glow, rot=(roll,0,yaw))

    def slab(x, y, z, dx, dy, dz, cut, rgb, glow=.025):
        # A solid stepped rectangle seen from above, with no hidden centre.
        block(x,y,z,dx-2*cut,dy,dz,rgb,glow)
        for s in (-1,1):
            block(x+s*(dx-cut)*.5,y,z,cut,dy-2*cut,dz,rgb,glow)

    def face(x, y, z, dx, dy, dz, cut, rgb, glow=.025):
        block(x,y,z,dx,dy,dz-2*cut,rgb,glow)
        for s in (-1,1):
            block(x,y,z+s*(dz-cut)*.5,dx,dy-2*cut,cut,rgb,glow)

    navy, steel, silver, pearl = '102341','365777','A7C9D6','E7FAFC'
    deep, sea, cyan, ice = '074968','0B95AD','1EE3DE','94FFF0'
    ochre, amber, gold, lemon = 'A64916','F28C13','FFC633','FFEC8C'

    model("OrbitBlade", display=(0,1840,0))
    # The bright cutting edge leads into a silver spine and a hooked tip.
    # Narrow stair steps on the trailing edge preserve the pinwheel gaps.
    for deg in range(0,360,90):
        c, s = round(cos(radians(deg))), round(sin(radians(deg)))

        def vane(a, b, lo, hi, z, thick, colour, light):
            x, y = (a+b)*.5, (lo+hi)*.5
            block(x*c-y*s,x*s+y*c,z,b-a,hi-lo,thick,colour,light,deg)

        for a,b,lo,hi in [(6,14,-4,6),(14,20,-4,10),(20,26,-3,10),
                          (26,31,-6,7),(31,35,-10,3),(35,37,-8,-3)]:
            vane(a,b,lo,hi,-1.4,2.8,deep,.04)
            vane(a,b,lo,hi-3,1.1,2.2,silver if a<31 else sea,.045)
            vane(a,b,hi-3,hi,1.35,2.7,cyan if a<26 else ice,.43)
        vane(11,19,-1,4,2.7,1,steel,.02)
        vane(13,17,0,3,3.55,.7,ice,.52)
        vane(20,25,-1,4,2.65,.9,pearl,.10)
    slab(0,0,0,20,20,7,4,navy)
    for s in (-1,1):
        slab(0,0,3.95*s,16,16,.9,4,steel)
        slab(0,0,5.1*s,12,12,1.4,3,amber,.19)
        slab(0,0,6.55*s,9,9,1.5,2,gold,.35)
        block(0,0,7.65*s,5,5,.7,lemon,.49)

    model("WingBot", display=(0,1950,0))
    # A broad amber hood above a single cyan eye. Lights on the back and
    # underneath identify the same companion from the shoulder camera.
    face(2,0,-1,35,28,25,5,navy)
    face(6,0,1,24,30,26,5,ochre)
    face(7,0,2,24,31,24,5,gold,.045)
    slab(3,0,13,29,24,5,4,amber)
    slab(4,0,15.8,26,21,3,4,gold,.06)
    block(6,0,18.15,12,6,1.7,pearl,.08)
    face(18.5,0,.5,5,28,23,5,amber,.06)
    face(21.5,0,.5,3,25,20,4,lemon,.085)
    face(23.7,0,.5,2.4,23,18,4,navy)
    face(25.2,0,.5,1.8,15,14,3,deep,.06)
    face(26.5,0,.5,1.6,12,11,3,cyan,.40)
    face(27.9,0,.5,1.4,7,7,1.5,'067797',.1)
    block(28.8,-1.4,1.9,.4,3.4,3.4,'FFFFFF',.65)
    block(28.8,1.6,-1,.4,1.6,1.6,ice,.38)
    slab(2,0,-13.5,23,19,4,4,steel)
    slab(2,0,-16.5,18,14,2,3,navy)
    slab(2,0,-18.25,12,10,1.5,2,cyan,.34)
    face(-15.5,0,0,6,25,18,4,steel)
    face(-18.7,0,0,2,22,14,3,navy)
    face(-20,0,0,1.8,15,8,2,deep,.06)
    block(-21.1,0,0,.7,10,3,ice,.42)
    for s in (-1,1):
        # Tail feathers, recessed stripes and two caged lift fans.
        block(-20,9*s,4,13,4,7,navy)
        block(-22,9*s,7,14,4,5,gold,.07)
        block(-26,9*s,10,6,4,2.4,lemon,.12)
        block(-28,9*s,5.4,2,4,3.2,cyan,.35)
        block(-7,13*s,0,5,3,12,amber)
        block(0,16*s,4,9,7,6,steel)
        block(0,16*s,7.4,6,6,1.2,pearl)
        block(0,21.5*s,6,19,2,2,navy)
        block(0,21.5*s,6,2,19,2,navy)
        for deg in range(0,360,45):
            c, d = cos(radians(deg)), sin(radians(deg))
            block(9.5*c,22*s+9.5*d,8,2,8.4,6,navy,yaw=deg)
            block(9.5*c,22*s+9.5*d,11.8,2,8.4,1.6,
                  gold if deg%90==0 else amber,.075,yaw=deg)
            if deg%90==0:
                block(9.5*c,22*s+9.5*d,4.25,2,6.5,1.5,cyan,.34,yaw=deg)
        for deg in range(0,360,120):
            a = deg+22*s
            block(4.9*cos(radians(a)),22*s+4.9*sin(radians(a)),9.3,
                  5.6,2.5,1.5,pearl,.11,yaw=a)
        block(0,22*s,8.7,5,5,4.4,steel)
        block(0,22*s,11.7,3.8,3.8,1.6,ice,.42)

    model("Ember", display=(0,2050,0))
    # Ground pivot. Three uneven tongues with real gaps and a bright foot
    # read in profile as well as from a raised camera. Small sparks lift off.
    coal, red, fire, hot, flash = '742337','E73221','FF671E','FFB027','FFF297'
    block(0,0,.85,50,8,1.7,coal,.025)
    block(1,9,1,28,8,2,coal,.025)
    block(-3,-10,.8,26,8,1.6,coal,.025)
    block(-4,-4,2,37,10,2.2,red,.18)
    block(6,5,2.5,31,10,2,red,.16)
    block(10,-15,2,5,6,2,fire,.2)
    block(-9,15,2,6,6,2,fire,.2)
    # Tilt each tongue and pull the tip back, away from the main streak.
    for x,y,h,side in [(-15,1,17,-1),(1,-4,26,1),(15,4,19,-1)]:
        block(x,y,5,14,11,6,'BF241B',.14)
        box((x+1,y,h*.42+.6),(8,9,h*.67),fire,.25,rot=(side*11,19,0))
        box((x+2,y-side*1.8,h*.67),(5.5,6,h*.49),hot,.29,rot=(side*8,-22,0))
        box((x+1,y-side*2.6,h*.90),(3.4,4,h*.30),fire,.27,rot=(side*8,19,0))
        box((x-4,y+side*3,h*.43),(4,4,h*.50),red,.19,rot=(-side*14,-20,0))
        for s in (-1,1):
            box((x,y+5*s,h*.30+1),(6.5,3,h*.45),hot,.31,rot=(0,23,0))
            box((x-1,y+6*s,h*.21+1),(3.8,2.3,h*.26),flash,.52,rot=(0,23,0))
    for x,y,z,c in [(-19,5,25,fire),(5,-7,30,hot),(21,0,20,fire),(-8,3,18,hot)]:
        block(x,y,z,2.9,2.9,4,c,.4)

    model("SkySpark", display=(0,2130,0))
    # Face-on YZ burst. The zig-zag is solid through the rear face.
    # Leave spaces between the centre and the four detached shards.
    purple, violet, lilac, white = '5232B5','9460FF','D6ADFF','FFF8FF'
    for y,z,dy,dz,tilt in [(2,6.5,3.7,11,-24),(-.5,11,12,3.5,-5),(-2,17,4,15,-30)]:
        block(0,y,z,4,dy+4,dz+2,purple,.12,roll=tilt)
        block(0,y,z,5,dy+2,dz+1,violet,.24,roll=tilt)
        block(0,y,z,6,dy,dz,white,.80,roll=tilt)
    block(0,0,0,8,10,10,purple,.13,roll=45)
    block(0,0,0,9,7,7,white,.95,roll=45)
    for s in (-1,1):
        block(0,s*9,0,7,9,2.5,lilac,.40)
        block(0,s*14,0,5,4,2,violet,.21)
        block(0,s*9,-8,4,2.5,7,lilac,.36,roll=s*43)
        block(0,s*14,-13,3,2.7,4,violet,.25,roll=s*43)
        block(0,s*13,7,3,2.6,5,lilac,.38,roll=-s*47)
    block(0,0,-8.5,7,3.5,7,white,.63)
    block(0,0,-14,4,2.4,4,violet,.25)


def check_effect(name, part, blocks):
    """Additional geometry checks after audit_cast.verify_part()."""
    if name not in NAMES:
        return
    assert part['pivot'] == [0,0,0]
    assert len({b.rgb for b in blocks}) >= 4 and len(part['blocks']) == len(blocks)
    points = [p for b in blocks for p in b.points]
    lo, hi = [list(map(fn,zip(*points))) for fn in (min,max)]
    span = [round(b-a,2) for a,b in zip(lo,hi)]
    if name == 'OrbitBlade':
        assert 37 < max(hypot(p.x,p.y) for p in points) <= 38.1
        assert span[0] == span[1] and 70 <= span[0] <= 76
        assert len(blocks) <= 116
    elif name == 'WingBot':
        assert span == [58,65,38] and len(blocks) <= 135
        assert any(b.rgb=='1EE3DE' and b.hi[0]>27 for b in blocks)
    elif name == 'Ember':
        assert lo[2] == 0 and span == [50,36,32] and len(blocks) <= 42
    elif name == 'SkySpark':
        assert lo[2] < 0 < hi[2] and span[0] <= 10 and len(blocks) <= 30
        assert any(b.rgb=='FFF8FF' and all(a<0<z for a,z in zip(b.lo,b.hi)) for b in blocks)
    print('EFFECT',name,len(blocks),'blocks',span,'cm')
