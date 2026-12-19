"""Original boss telegraphs and contacts, PixelShift. Blender 4.2 LTS.

Run in background with --factory-startup --disable-autoexec.
+X is travel or the locked formation axis. Low bands use 100 cm of X.
No textures, billboards, particles, keyframes or duplicate material slots.
"""
from math import cos, sin, radians
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import vox
from vox import model, box, save

# Five steps plus a narrow hot core. M_ShiftProp reads sRGB and linear glow.
# The near-black steps frame highlights against the bright steel deck.
WING = (('40233C', .016), ('A32242', .054), ('F33240', .155),
        ('FF7036', .245), ('FFB45E', .32), ('FFF4B8', .54))
IRON = (('251E35', .012), ('783038', .042), ('D62B2E', .145),
        ('F96A14', .218), ('FFB826', .31), ('FFF0A6', .47))
FUSE = (('501B2B', .018), ('9C2538', .064), ('FF432B', .145),
        ('FF991C', .248), ('FFE367', .4), ('FFFAE0', .63))
CROWN = (('321A49', .016), ('79225B', .073), ('DA174B', .157),
         ('FF326A', .251), ('FF87AC', .315), ('FFE5DA', .53))
EDGE = (('542030', .016), ('942438', .051), ('DD2430', .141),
        ('FF422A', .213), ('FF7840', .30), ('FFDC91', .44))

_NAMES = []
def part(key, family):
    global paint
    paint = family
    # Organise related pieces into rows. Display offsets never enter the game.
    i = len(_NAMES)
    _NAMES.append(key)
    model('BX'+key, display=(0, (i % 5 - 2)*625, (2.5-i//5)*410))


def block(c, dims, tone, rot=(0, 0, 0)):
    box(c, dims, *paint[tone], rot=rot)


def polar(deg, r, z, dims, tone, tangent=0, spin=0):
    """A box whose local X points away from the vertical axis."""
    a = radians(deg)
    block((r*cos(a)-tangent*sin(a), r*sin(a)+tangent*cos(a), z),
          dims, tone, (0, 0, deg+spin))


def radial(deg, x, r, dims, tone, tangent=0, spin=0):
    """A box whose local Y points away from the flight axis."""
    a = radians(deg)
    block((x, r*cos(a)-tangent*sin(a), r*sin(a)+tangent*cos(a)),
          dims, tone, (deg+spin, 0, 0))


def volleys():
    # Lead tips stay inside the simulation's 8 cm sweep against cover.
    # Seen head-on, a split swallow tail, a square piston, a hot II and a star.
    part('Wing', WING)
    block((-7, 0, 0), (22, 21, 21), 1, (45, 0, 0))
    block((5, 0, 0), (4, 17, 17), 3, (45, 0, 0))
    block((7.5, 0, 0), (1, 10, 10), 5, (45, 0, 0))
    for s in (-1, 1):
        for i in range(3):
            y = s*(11+6*i)
            block((-12-i*5, y, 3*i), (20, 6, 10), 2)
            block((-1.5-i*5, y, 2+3*i), (1, 6, 6), 4 if i<2 else 5)
        block((-28, s*7, -3), (20, 5, 6), 3)
        block((-42, s*7, -3), (4, 4, 4), 2)
    block((-26, 0, 0), (16, 5, 5), 4)

    part('Rivet', IRON)
    block((-8, 0, 0), (23, 28, 28), 0)
    block((5, 0, 0), (3, 21, 20), 2)
    for s in (-1,1):
        block((7.25, 0, 4*s), (1.5, 18, 5), 5)
        block((-8, s*16, 0), (18, 4, 20), 3)
        block((-8, 0, s*16), (18, 31, 4), 4)
        block((-8, 0, s*16), (18.4, 7, 4.4), 0)
        block((-26, 0, s*8), (13, 22, 5), 2)
    block((-36, 0, 0), (31, 8, 8), 3)
    block((-56, 0, 0), (4, 5, 5), 4)

    part('Fuse', FUSE)
    # The second salvo exposes two hot vertical dies, no dark casing.
    block((-5, 0, 0), (18, 34, 13), 2)
    for s in (-1, 1):
        block((-13, s*8, 0), (31, 11, 34), 3)
        block((4, s*8, 0), (3, 11, 29), 4)
        block((6.75, s*8, 0), (2.5, 6, 23), 5)
        block((-36, s*8, 0), (15, 7, 10), 4)
        block((-51, s*8, 0), (7, 4, 6), 3)
    block((-21, 0, 0), (14, 5, 5), 1)

    part('Star', CROWN)
    block((-11, 0, 0), (28, 18, 18), 1, (45,0,0))
    block((4, 0, 0), (2, 14, 14), 4, (45,0,0))
    block((6.5, 0, 0), (3, 9, 9), 5, (45,0,0))
    for a in range(0, 360, 90):
        radial(a, -12, 13, (24, 9, 8), 2)
        radial(a, -16, 20, (17, 5, 4), 3)
        radial(a, 1, 13, (2, 9, 4), 4)
    block((-43, 0, 0), (36, 6, 6), 3, (45,0,0))
    block((-69, 0, 0), (7, 4, 4), 2, (45,0,0))

    # Interrupted sights. Each 100-unit track is scaled once between the
    # muzzle and the actual clipped endpoint. No full-screen solid laser.
    # A pulse moves into the muzzle separately as the warning winds up.
    for name, pal in [('Wing', WING), ('Rivet', IRON), ('Fuse', FUSE), ('Star', CROWN)]:
        part(name+'Ray', pal)
        for i in range(6):
            x = (i+.5)*(100/6)-50
            if name == 'Wing':
                block((x-2,0,0), (8,4,3.5), 3)
                block((x+3.5,0,0), (3,7,5), 4)
            elif name == 'Rivet':
                for s in (-1,1):
                    block((x,s*3.75,0), (9.25,3,3), 3 if i%2 else 4)
            elif name == 'Fuse':
                for j in (-3, 2):
                    block((x+j,0,0), (2.5,7,6), 4)
            else:
                block((x-2,0,0),(7,4,4),3,(45,0,0))
                block((x+3,0,0),(3,7,7),4,(45,0,0))
    # A hollow sleeve held in front of the core. Paired vertical bars match
    # the centre volley. The aperture is clear even at the end of the tell.
    part('Cock', FUSE)
    for s in (-1,1):
        block((0,12*s,0),(10,6,26),3)
        block((6.5,12*s,0),(3,4,20),5)
        for k in (-1,1):
            block((0,9*s,14*k),(10,12,4),2)
            block((6,9*s,14*k),(2,11,4),4)


def falling():
    # The contact plane of each falling head is z=0. Its lower face touches
    # the centre at landing, and the game can squash it without burying it.
    part('Fin', WING)
    block((0,0,23), (46,38,36),1)
    block((0,0,6), (30,34,12),3)
    block((0,0,46), (38,24,10),3)
    block((0,0,54), (18,18,6),5)
    for s in (-1,1):
        for k in range(3):
            block(((29+12*k)*s,0,25+k*9),(12,24-4*k,21),2)
            block(((29+12*k)*s,0,39+k*9),(12,24-4*k,7),4)
        for k in range(3):
            block((s*(4+8*k),0,17+6*k),(8,42,10),4 if k==2 else 5)
        block((28*s,0,65),(6,10,21),3)
        block((28*s,0,84),(5,6,9),2)

    part('Maul', IRON)
    # Squared piston and caution stripe, +X is the longitudinal lane.
    for z, w, h, step in [(4,70,8,5),(12,79,8,3),(29,76,26,0),(46,81,8,4),
                           (56,52,12,1),(70,35,16,2),(82,41,8,4),(92,18,12,5)]:
        block((0,0,z),(w,w,h),step)
    for a in range(0,360,90):
        for i in (-1,0,1):
            for j in (-1,0,1):
                polar(a,39,29+j*8,(2,11,8),4,21*i+j*5)
        polar(a,21,65,(6,9,20),0)
        polar(a,21,88,(5,8,8),3)

    part('Meteor', CROWN)
    block((0,0,38),(39,39,42),1,(0,0,45))
    block((0,0,10),(24,24,20),3,(0,0,45))
    block((0,0,68),(27,27,18),3,(0,0,45))
    block((0,0,98),(10,10,42),4)
    block((0,0,134),(7,7,12),3)
    for a in range(0,360,90):
        for i in range(3):
            polar(a,20+11*i,31+i*12,(11,18-4*i,32-i*5),2)
            polar(a,20+11*i,50+i*9.5,(11,18-4*i,6),4)
        polar(a,32,36,(15,20,11),5)
        polar(a,43,93,(5,5,17),3)

    # These are NOT area boundaries. Locked formation badges, within 100 cm
    # of each actual drop centre, point out the row, column or rotated cross.
    part('FinAim', WING)
    for a in (0,180):
        for i in range(3):
            for s in (-1,1):
                polar(a,35+i*11,2,(13,13,4),4 if i else 5,s*(6.5+i*12))
        polar(a,72,2,(11,34,4),3)
        polar(a,88,2,(10,22,4),2)
        polar(a,9,3,(7,30,6),3)
    part('MaulAim', IRON)
    for a in (0,180):
        polar(a,66,2,(36,66,4),0)
        for j in (-1,0,1):
            for i in (-1,0,1):
                polar(a,66+i*10,5,(10,11,2),4,19*j+5*i)
        polar(a,90,3,(12,76,6),3)
        polar(a,41,4,(12,68,8),5)
        polar(a,16,3,(13,28,6),4)
    part('MeteorAim', CROWN)
    for a in range(0,360,90):
        polar(a,74,2,(40,11,4),2)
        polar(a,68,4,(24,5,2),4)
        for d in (-1,1):
            polar(a,45,2,(16,10,4),4,d*11)
            polar(a,33,2,(11,10,4),5,d*5)
        polar(a,13,2,(9,9,4),3,0,45)

    # Outer corners lie on the exact radius, not on the bounding square.
    # The dark rim stays readable on the brightest plates in Act 2.
    part('Limit', EDGE)
    count = 64
    for i in range(count):
        a = i*360/count
        polar(a,96.83,0,(6.08,9.65,1.3),0)
        polar(a,97.65,1,(3.7,9.65,.7),3)
        if i%4==0:
            polar(a,92,1.1,(6.4,3,1),4)


def low_attacks():
    # Ground ribbon goes from -50 to +50 in X and Y, while a second raised
    # edge at Z=36 is 40 cm above the deck with the 4 cm ground bias.
    # +Y points into the sweep, regardless of the chosen direction.
    part('Blade', IRON)
    block((0,0,0),(100,100,3),1)
    block((0,4,2.5),(100,82,2),2)
    block((0,41,4.5),(100,16,2),4)
    block((0,0,36),(100,13,14),0)
    block((0,7,36),(100,5,10),4)
    block((0,0,45),(100,12,4),5)
    for i in range(12):
        x=-50+(i+.5)*100/12
        block((x,18,29),(5,17,22),3)
        block((x,30,24),(2.75,7,12),4)
        block((x,-7,36),(4,4,14),4)
        block((x,-15,5),(5,43,3),0)
        block((x,-18,7),(2.8,27,1),4)
    part('BladeGuide', IRON)
    # Interrupted arrows point across the sweep, not forward along the ray.
    # X is a percentage, Y is the unscaled width in centimetres.
    for i in range(7):
        x = (i+.5)*100/7-50
        block((x,-22,0),(10,6,3),3)
        for j in range(3):
            if j==0:
                block((x,22,1),(2,8,4),5)
            else:
                for s in (-1,1):
                    block((x+s*2*j,22-j*11,1),(2,11,4),4)

    # Arc tile. X runs along the clipped chord; -Y is radial outward.
    # Keep it lean: one component and nine cells per tile at full radius.
    part('Breaker', CROWN)
    block((0,0,0),(100,100,3),1)
    block((0,-5,2.5),(100,82,2),2)
    block((0,-39,4.5),(100,14,2),4)
    block((0,0,28),(100,13,21),2)
    block((0,0,40),(100,10,5),5)
    block((0,-11,25),(43,10,29),3)
    block((0,-11,44),(21,9,9),4)
    block((0,-11,53),(10,8,9),5)
    block((0,14,16),(60,5,9),3)
    part('BreakerGuide', CROWN)
    # An outward hollow spear, along a single cut radial tick.
    block((-27,0,0),(46,5,3),3)
    for s in (-1,1):
        block((13,11*s,0),(26,7,3),3)
        block((30,6*s,0),(13,6,3),4)
    block((43,0,0),(13,6,3),5)

    # One open comb at each of the two real gap limits. Origin at the safe
    # edge, extending into danger only (+X). Never draw a bar across the gap.
    part('Gate', CROWN)
    for i in range(3):
        h=85-22*i
        block((7+15*i,0,h*.5),(12,15,h),1)
        block((7+15*i,0,h*.5),(6,17,h-8),3)
        block((7+15*i,0,h+4),(12,15,8),5 if not i else 4)


def contacts():
    # Positive X is into the contact surface, so debris stays at X<=0.
    # Folded wing, split housing, twin yellow dies, four-point fracture.
    part('WingBreak', WING)
    for a in (0,180):
        for i in range(4):
            radial(a,-9-i*8,23+i*13,(17,12,10-i),3 if i else 5,6*i)
        radial(a,-9,34,(9,14,6),4,-14)
        radial(a,-30,60,(7,7,7),2,-17)
    for a in (90,270):
        radial(a,-6,21,(9,15,7),4)
    part('RivetBreak', IRON)
    for a in range(0,360,90):
        radial(a,-9,28,(16,9,36),3)
        radial(a,-5,34,(9,8,28),5)
        radial(a,-23,48,(11,12,13),2,18)
        radial(a,-38,56,(15,8,10),4,-15)
    part('FuseBreak', FUSE)
    for s in (-1,1):
        for d in (-1,1):
            block((-11,14*s,36*d),(21,11,37),4)
            block((-6,14*s,24*d),(11,7,22),5)
            block((-34,28*s,57*d),(13,7,8),3)
        block((-15,s*42,0),(16,32,9),3)
    part('StarBreak', CROWN)
    for a in range(0,360,90):
        radial(a,-10,29,(13,27,12),3)
        radial(a,-4,24,(7,25,7),5)
        radial(a,-22,54,(11,17,7),4)
        radial(a+45,-30,31,(10,9,10),2)

    # Ground fragments scale to less than DangerRadius. Never emit an
    # expanding second attack ring after the true instantaneous landing.
    part('FinBreak', WING)
    for a in (0,180):
        for i in range(4):
            polar(a,33+i*43,10+i*12,(36-4*i,26-i*4,18),4 if i<2 else 3)
            polar(a,34+i*43,21+i*12,(25-4*i,19-i*4,4),5)
            for s in (-1,1):
                polar(a,52+i*38,17+i*9,(16,12,14),3 if i%2 else 2,s*(28+i*14))
        for s in (-1,1):
            polar(a,117,92,(14,10,12),4,s*19)
    part('MaulBreak', IRON)
    # Teeth buckle upward in two opposing banks. A central cut exposes deck.
    for a in (0,180):
        for j in range(-2,3):
            h=105-18*abs(j)
            polar(a,49,h*.5,(21,21,h),2 if j%2 else 3,j*26)
            polar(a,49,h+6,(21,21,12),5 if j%2 else 4,j*26)
            polar(a,128,7,(62,14,11),3 if j%2 else 4,j*31)
        for s in (-1,1):
            polar(a,159,61,(20,18,15),0,s*43)
            polar(a,167,82,(14,12,12),4,s*54)
    part('MeteorBreak', CROWN)
    for a in range(0,360,90):
        polar(a,78,9,(106,19,16),3)
        polar(a,75,19,(76,9,6),5)
        polar(a,161,12,(40,10,11),4)
        polar(a,44,71,(19,17,95),2)
        polar(a,44,122,(10,10,14),4)
        for s in (-1,1):
            polar(a,93,54,(13,13,16),3,s*27)
            polar(a,133,88,(10,10,10),4,s*42)

    # Low contacts use small broken sparks around the real touch. They
    # deliberately have neither a solid red surface nor a continuing trail.
    part('BladeBreak', IRON)
    for i in range(5):
        h=62-9*i
        block((-6-i*12, 0, h*.5), (8,9,h),3)
        block((-6-i*12, 0, h+4), (8,9,8),5)
        block((-6-i*12, (1 if i%2 else -1)*(22+i*6),24), (7,9,7),4)
    part('BreakerBreak', CROWN)
    for s in (-1,1):
        for i in range(3):
            block((-12-i*11,s*(11+i*16),20+i*9),(16,13,22),3)
            block((-12-i*11,s*(11+i*16),36+i*9),(8,9,10),5)
        block((-27,s*41,10),(8,11,10),2)


if __name__ == '__main__':
    volleys()
    falling()
    low_attacks()
    contacts()
    assert len(set(_NAMES)) == len(_NAMES) == 30
    save('BossFX')
