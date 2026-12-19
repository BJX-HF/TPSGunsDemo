"""PixelShift • original one-shot contact meshes. +X is normal to the contact plane.
The centimetre centre is the collision point. No cameras or baked movement.
"""
from math import cos, sin, radians, hypot

CONTACT = {'FalconSnap', 'GeminiChips', 'TideSpray', 'CoreBurst',
           'BreakShards', 'ArcFork', 'InterceptChip'}

# Dark break, shaded side, body, lit edge and hot edge. Alpha is emissivity.
EMBER = [('762444',.035), ('DA374C',.105), ('FF6543',.215), ('FFBC71',.36), ('FFF6DB',.56)]
BRASS = [('76334C',.035), ('BD561B',.10), ('F7971A',.19), ('FFD45A',.32), ('FFF8CB',.52)]
WATER = [('153E76',.05), ('116FA5',.115), ('0DBBBF',.17), ('66F4DB',.32), ('DEFFFA',.48)]
WHITE = [('833558',.04), ('F6643E',.17), ('FFA52A',.25), ('FFDF75',.43), ('FFFEF5',.72)]
VIOLET = [('352954',.027), ('6D4599',.09), ('A969D3',.16), ('ECA2F3',.27), ('FFF3E4',.40)]
ARC = [('223B8B',.06), ('285EE0',.17), ('379FFE',.26), ('7EE4FF',.40), ('EDFDFF',.61)]
ICE = [('18485B',.047), ('13787E',.10), ('0DB88F',.19), ('68FFD0',.32), ('D8FFF3',.43)]


def main_forms(model, box, tiles):
    model('RushWing',display=(0,1350,0))
    # Slash out in two directions, preserving the opening even under tint.
    wing=['......3','.....42','...3441','..3431.','.343..2','4431.2.','321....','10.....']
    tiles([s[::-1]+'......'+s for s in wing], dict(zip('01234',EMBER)))

    model('SunSeal',display=(0,1200,0))
    # Four rotating collision plates with a bevel, a broken tab and open corners.
    def gold(y,z):
        for _ in range(4):
            if y > 0 and -14 <= z <= 16:
                r=hypot(y,z)
                if 20.25 < r <= 26.25 and -12 <= z <= 14 and y >= 16:
                    if z >= 10 and r > 24: return '.'
                    if z < -8 and r < 22: return '.'
                    if z in (-6,-5) and r > 23: return '.'
                    if r >= 25 or z == -12: return '1'
                    if r >= 23.5: return '2'
                    if r < 21.7 and z >= -4: return '4'
                    return '3'
                if 26 <= y <= 32 and -2 <= z <= 4 and abs(z-1)+(y-26)*.49 <= 3.5:
                    return '4' if z >= 1 else '2'
                if (y,z) in [(25,12),(26,12),(26,13),(27,13)]: return '3'
                if y in (22,23) and z in (-14,-13): return '2'
            y,z=z,-y
        return '.'
    tiles([''.join(gold(y,z) for y in range(-32,33)) for z in range(32,-33,-1)],
          dict(zip('01234',BRASS)))

    model('Vortex',display=(0,1650,0))
    def current(a,r,z,size,rgb,e):
        theta=radians(a)
        box((r*cos(theta), r*sin(theta), z), size, rgb,e,rot=(0,0,a))
    # A dark, tight foot. The leading lip rolls all the way over at the top.
    for i in range(30):
        u=i/29
        a=16+u*490
        r=17+68*u**1.71
        z=-83+151*u
        w=round(.295*r+2,2)
        h=12+5*sin(u*3.14159)
        current(a,r,z,(8,w,h),['124E80','17699B','167FA2','189DAE','12AEB5','0FBFC2'][i//5],.128)
        current(a,r+1,z+h/2+2.25,(6,w*.94,4.5),('73F5E8' if i%7<3 else '38E3CF'),.28)
        if i in (1,5,11,12,19,24,27,28,29):
            current(a+2,r-1,z+h/2+7,(5,w*.68,5),'D9FFF4',.39)
        if i in (6,13,18,21,25,28):
            current(a-5,r+6,z-h/2-4,(4,6,5),'20CFC9',.20)
    # Separate counter-curl, leaving air down the middle.
    for i in range(14):
        a=36+i*17
        r=40+i*3.7
        z=-12+i*7.3
        current(a,r,z,(7,round(.301*r,1),8),('145386','0B899D','12B4B1','18D7C3')[min(i//4,3)],.165)
        if i not in (1,5,6):
            current(a+1,r,z+6,(5,round(.245*r,1),4),('A9FFE6' if i>7 else '57E6CF'),.33)
    for a,r,z,w in [(101,62,64,6),(121,80,82,8),(139,91,88,6),(188,73,39,5),
                    (22,77,32,5),(276,84,93,6),(308,76,72,4),(354,65,53,7)]:
        current(a,r,z,(w,w,1.4*w),'D9FFF5' if z>65 else '5DE6D9',.32)


def make_impact(model,box):
    # Each island has its own angle and thickness. Run-lengths pack seams into
    # solid voxels. Local u is outward, v is the left-hand cross-axis.
    def island(a,r,side,rows,palette,step=2,depth=3,x=0):
        t=radians(a)
        for j,row in enumerate(rows):
            left=0
            while left<len(row):
                end=left+1
                while end<len(row) and row[end]==row[left]: end+=1
                key=row[left]
                if key!='.':
                    u=r+(end+left)*step/2
                    v=side+((len(rows)-1)/2-j)*step
                    box((x,u*cos(t)-v*sin(t),u*sin(t)+v*cos(t)),
                        (depth,(end-left)*step,step),*palette[int(key)],rot=(a,0,0))
                left=end

    model('FalconSnap',display=(0,2300,0))
    for a,size in [(31,2.6),(210,2.05)]:
        island(a,10,0,['.....33322','..3444431','4433321','321','10'],EMBER,size)
        island(a,22,-8,['..32','221'],EMBER,1.8,2)
        island(a,42,5,['3'],EMBER,2.6,2)
    for a,r in [(147,16),(322,18)]:
        island(a,r,0,['.32','431','1'],EMBER,2.1,2)

    model('GeminiChips',display=(0,2440,0))
    # Different size metal wedges with a pale freshly separated edge.
    for a,r,unit in [(10,17,3.15),(151,19,2.75),(221,17,2.65),(315,16,2.45)]:
        island(a,r,0,['...33','..4432','.433221','432211','32110','.00'],BRASS,unit,5)
        island(a,r+16,-11,['32','11'],BRASS,1.95,3)
    for a,r in [(74,32),(112,22),(266,26)]:
        island(a,r,0,['.3','42','1'],BRASS,2.55,3)

    model('TideSpray',display=(0,2580,0))
    # Paint the crests upwards on both sides. The cut under each lip is empty.
    for sign,width,base in [(1,2.65,-11),(-1,2.25,-14)]:
        palette=dict(zip('01234',WATER))
        rows=['..........443','........43322','.......4321','......432',
              '....43321....44','...43321...433','..432211..433',
              '.43222111332','43222223322','322211111','11000']
        for j,row in enumerate(rows):
            # Merge neighbouring squares of equal colour.
            k=0
            while k<len(row):
                end=k+1
                while end<len(row) and row[end]==row[k]: end+=1
                if row[k]!='.':
                    box((0,sign*(10+width*(k+end)*.5),base+width*(len(rows)-j-.5)),
                        (3.4,width*(end-k),width),*palette[row[k]])
                k=end
    for a,r,k in [(29,50,2.3),(47,39,2.4),(64,25,1.7),(128,33,2.2),(147,47,2.2),(167,50,1.6)]:
        island(a,r,0,['.4','33'],WATER,k*1.35,2.7)

    model('CoreBurst',display=(0,2740,0))
    for a in (0,90,180,270):
        island(a,13,0,['...3','..34332','4444444431','..4433','...2'],WHITE,3.1,4)
        island(a+32,27,0,['3','42','1'],WHITE,2.9,3)
        island(a-12,45,0,['3'],WHITE,2.6,2.7)

    model('BreakShards',display=(0,2900,0))
    for i,(a,r,unit) in enumerate([(8,19,2.9),(55,27,2.2),(104,15,3.2),(156,30,2.7),
                                    (201,18,3.5),(252,25,2.2),(297,18,2.9),(332,36,1.8)]):
        island(a,r,0,['.43','4322','3211','.10'] if i%2==0 else
               ['.3','431','211'],VIOLET,unit,unit*2,(i%3-1)*3)
        island(a+16,r+13,2,['3','1'],VIOLET,unit*.88,unit)

    model('ArcFork',display=(0,3050,0))
    for a,unit in [(26,2.65),(204,2.14)]:
        island(a,10,0,['........33','......3431','.....342','....341',
                       '...34222','...44431','..341','431','21'],ARC,unit)
        island(a+58,14,0,['.3','42','1'],ARC,2.1,2.5)
    model('InterceptChip',display=(0,3170,0))
    for a in [0,180]:
        island(a,8,0,['..23','..32','..431','.431','432','.431','..431','..32','..23'],ICE,2.15,3)
        island(a+57,17,0,['3','1'],ICE,2.1,2)


def check_contact(name,part,blocks):
    if name not in CONTACT: return
    assert part['pivot']==[0,0,0] and 10<=len(blocks)<=110,name
    assert len({p.rgb for p in blocks})>=4
    hole=min(hypot(max(0,b.lo[1],-b.hi[1]),max(0,b.lo[2],-b.hi[2])) for b in blocks)
    radius=max(hypot(p.y,p.z) for b in blocks for p in b.points)
    assert hole>6 and 17<radius<62,(name,hole,radius)
    print('CONTACT',name,len(blocks),'blocks. hole %.1f / radius %.1f cm'%(hole,radius))
