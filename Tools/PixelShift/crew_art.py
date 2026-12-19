"""DirectM / Crew. Author in Blender 4.2 LTS, in project centimetres.

Run in background:
    blender -b --factory-startup --python-exit-code 1 -P Tools/PixelShift/crew_art.py
Append -- rig to save the interchange notes and pivots for the integration team.
The local vox.py converts UE (+X nose, +Y right, +Z up) to Blender coordinates.
All shapes are editable blocks. No imports from gameplay or existing cast meshes.
"""
from collections import Counter
from contextlib import contextmanager
import json
from math import radians, degrees
from pathlib import Path
import sys

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bpy
from mathutils import Matrix, Vector, Euler
import vox
assert Path(vox.__file__).resolve().parent == HERE
STAGE = HERE.parents[1]
SOURCE = STAGE / "SourceArt" / "PixelShift"
REPORT = STAGE if STAGE.name == "ArtM" else STAGE / "Saved" / "PixelShift" / "ArtM"
OPTIONS = set(sys.argv[sys.argv.index("--")+1:]) if "--" in sys.argv else set()
SIDES = ((-1,"L"),(1,"R"))

# Compatible with the painted ceramic, screen glass, dark rubber and lamp palette of Cast.
INK="10132B"; EDGE="252542"; NAVY="37385E"; SLATE="55577A"; STEEL="8CA4BE"
FROST="B8D7E8"; ICE="D6F7FF"; SNOW="FFFDF5"; BONE="E3D7C2"; CREAM="FFF3D5"
RED="F52A48"; CORAL="FF634D"; PINK="FF627E"; ROSE="FF948D"; WINE="6D1E3D"
RUBY="BB1838"; GILT="FFBB28"; SUN="FFE35C"; OCHRE="B9561E"; TANGERINE="FF7927"
AQUA="3BDDEB"; MINT="77FFE6"; TEAL="13899D"; SEA="14556D"; DEEP="173856"
BLUE="2B66C6"; SKY="5CBFFF"; IRIS="7651C8"; VIOLET="AA83FF"; PLUM="392258"
LEAF="83EAB0"; CHROME="67859E"; LIGHT="EFFFF4"; GRAPE="5232A3"

BRONZE="B35C26"; LILAC="ADBDFC"
INDIGO2="16468A"; SHACKLE="916046"
family = {}
_current = None
_xf = Matrix.Identity(4)

def start(name, label, role, display, anchors, notes):
    global _current
    assert name not in family and "_" not in name
    _current=name
    family[name]=dict(label=label, role=role, display=display, anchors=anchors,
                      notes=notes, parts={}, swatches=[], tags=[])
    part("",(0,0,0),"整体定位，局部动作绕各件铰点")
    
def part(suffix,pivot,notes):
    key=_current+("_"+suffix if suffix else "")
    f=family[_current]
    ob=vox.model(key,pivot=pivot,display=f["display"])
    ob["crew_role"]=f["role"]
    ob["crew_motion"]=notes
    f["parts"][key]=dict(pivot=list(pivot), motion=notes)
    return ob

@contextmanager
def turn(p,rx=0,ry=0,rz=0):
    global _xf
    save=_xf
    r=Euler(tuple(radians(a) for a in (rx,ry,rz)), 'XYZ').to_matrix().to_4x4()
    _xf=save @ Matrix.Translation(p) @ r @ Matrix.Translation(-Vector(p))
    try: yield
    finally: _xf=save

def b(x,y,z,dx,dy,dz,c,g=.018):
    p=_xf@Vector((x,y,z))
    vox.box(p,(dx,dy,dz),c,g,tuple(degrees(a) for a in _xf.to_euler("XYZ")))

def plate(x,y,z,dx,dy,dz,c,cut=1,axis=0,g=.018):
    # Extrude a stepped silhouette. Thin bands retain real edge light at distance.
    a=[x,y,z]; d=[dx,dy,dz]
    u,v=((1,2),(0,2),(0,1))[axis]
    for h,shrink in ([(cut,cut)] if isinstance(cut,(float,int)) else cut):
        if h<=0:continue
        assert d[v]>2*h and d[u]>2*shrink, (_current, a,d,h,shrink)
        for side in (-1,1):
            pos=a[:];dims=d[:]
            pos[v]+=side*(d[v]-h)*.5
            dims[v]=h; dims[u]-=2*shrink
            b(*pos,*dims,c,g)
        d[v]-=2*h
    b(*a,*d,c,g)

def lens(x,y,z,t,r,c,axis=0,g=.02, fine=False):
    d=[2*r]*3
    d[axis]=t
    bands=[(.18*r,.48*r),(.29*r,.18*r)] if fine else [(.39*r,.39*r)]
    plate(x,y,z,*d,c,bands,axis,g)

def glyph(x,y,z,grid,colors,u=1.0,t=1.0,axis=0):
    """Build relief on real geometry. '.' is open, repeated horizontal pixels coalesce."""
    w=max(map(len,grid)); h=len(grid); used=set()
    rows=[row.ljust(w,'.') for row in grid]
    a1,a2=((1,2),(0,2),(0,1))[axis]
    for j,row in enumerate(rows):
        for i,key in enumerate(row):
            if (i,j) in used or key=='.': continue
            span=1
            while i+span<w and row[i+span]==key and (i+span,j) not in used: span+=1
            count=1
            while j+count<h and rows[j+count][i:i+span]==key*span and not any((k,j+count) in used for k in range(i,i+span)):
                count+=1
            used.update((a,d) for a in range(i,i+span) for d in range(j,j+count))
            pos=[x,y,z];dims=[t]*3
            pos[a1]+=u*(i+span*.5-w*.5)
            pos[a2]-=u*(j+count*.5-h*.5)
            dims[a1]=u*span;dims[a2]=u*count
            c,g=colors[key]
            b(*pos,*dims,c,g)

def save_crew():
    vox._finish()
    for name,f in family.items():
        coll=bpy.data.collections.new(name+" • "+f["label"])
        bpy.context.scene.collection.children.link(coll)
        for key in f["parts"]:
            obj=bpy.data.objects[key]
            for old in list(obj.users_collection):old.objects.unlink(obj)
            coll.objects.link(obj)
    bpy.context.view_layer.update()
    vox.save('Crew')
    # Show the cast in two rows when the file opens. No display transforms
    # participate in the exported mesh, rig or validation coordinates.
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type!='VIEW_3D':continue
            view=area.spaces.active
            view.clip_end=100000
            view.shading.color_type='VERTEX'
            view.region_3d.view_distance=1290
            view.region_3d.view_perspective='ORTHO'
            view.region_3d.view_rotation=Vector((-1.0,-.12,-.48)).to_track_quat('-Z','Y')
            view.region_3d.view_location=Vector((-55,0,201))
    bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/'Crew.blend'),compress=True)
    if 'rig' not in OPTIONS:return
    REPORT.mkdir(exist_ok=True,parents=True)
    data=json.loads((SOURCE/'Crew.json').read_text('utf8'))
    by_name={p["name"]:p for p in data["meshes"]}
    def bounds(pts):
        lo=[round(min(a),3) for a in zip(*pts)];hi=[round(max(a),3) for a in zip(*pts)]
        return dict(min=lo,max=hi,size=[round(h-l,3) for h,l in zip(hi,lo)],
                    center=[round((h+l)/2,3) for h,l in zip(hi,lo)])
    for k,f in family.items():
        verts=[];colors=Counter();cnt=0
        for key,desc in f['parts'].items():
            mesh=by_name[key]
            cloud=[tuple(row[off+i]+mesh['pivot'][i] for i in range(3))
                    for row in mesh['blocks'] for off in range(2,26,3)]
            desc.update(bounds_cm=bounds(cloud), blocks=len(mesh['blocks']))
            verts.extend(cloud); cnt+=len(mesh['blocks'])
            colors.update(row[0] for row in mesh['blocks'])
        f.update(bounds_cm=bounds(verts),blocks=cnt,triangles=cnt*12,
                 swatches=['#'+color for color,count in colors.most_common(12)])
        print('CREW',k,len(f['parts']),'parts',cnt,'blocks',f['bounds_cm'])
    out=dict(group='Crew',version=1,unit='cm',axis='UE +X front +Y right +Z up',
             pose='Part pivots and bind-pose bounds are absolute in root space. Blender shift_display is excluded.',
             models=family)
    (REPORT/'CrewRig.json').write_text(json.dumps(out,indent=2,ensure_ascii=False)+'\n', encoding='utf8')


def enemy_window(x,z,w,h,edge,mask=INK, y=0, inset=0):
    """Flat, dark play-space behind the eyes; front surface at x."""
    plate(x-4.5,y,z,7,w,h,edge,min(5,h*.16))
    plate(x-1.55,y,z,3.1,w-5,h-5,mask,min(4,h*.12))
    if inset:
        b(x+.35,y,z-h*.5+4,1.2,w*.36,1.4,inset,.07)

def eyes(x,y,z,len_y,h,c,tint=CORAL,g=.32):
    # Height of the inner corner distinguishes pursuers from allied units.
    for s,_ in SIDES:
        a=y+s*(len_y*.5+2)
        with turn((x,a,z),rx=s*15):
            b(x,a,z,2.2,len_y,h*.65,c,g)
            b(x+.1,a+s*len_y*.06,z-h*.34,2.0,len_y*.68,h*.37,c,g)
            b(x-.1,a,z+h*.42,2.1,len_y*1.03,h*.25,tint,.15)

def hub(x,y,z,r,s):
    lens(x,y,z,r*.40,r,EDGE,1,.018,True)
    lens(x,y+s*r*.20,z,r*.18,r*.78,STEEL,1)
    lens(x,y+s*r*.30,z,r*.13,r*.60,DEEP,1)
    lens(x,y+s*r*.38,z,r*.09,r*.35,GILT,1,.04)
    b(x,y+s*r*.44,z,.36*r,.055*r,.14*r,SUN,.12)

def bracket(x,y,z,s,w=10):
    b(x,y,z,2,w+1,3,GILT,.06)
    b(x,y+s*(w*.5-1),z-3,2,3,5,GILT,.06)

def vents(x,y,z,c,step,wide,side=0):
    for i in (-1,0,1):
        if side:b(x+step*i,y,z,step*.50,2.5,wide,c)
        else:b(x,y+step*i,z,2.5,step*.5,wide,c)

def rollers(x,y,z,r,s,rim,tyre=INK):
    lens(x,y,z,r*.92,r,tyre,1,.018,True)
    lens(x,y+s*r*.42,z,r*.24,r*.765,rim,1,.023,True)
    lens(x,y+s*r*.58,z,r*.18,r*.54,EDGE,1)
    lens(x,y+s*r*.69,z,r*.13,r*.28,STEEL,1)
    for q in (-1,1):b(x+q*r*.405,y+s*r*.687,z,r*.20,.10*r,r*.21,SNOW,.04)


def drone():
    start("Drone","雨燕","ally", (435,-104,137), {"Origin":[0,0,0],"Lens":[0,0,0]},
          "友方飞行跟随。短翼与上扬双眼始终朝向目标，发光区位于额前。镜头面位于根点，平移到 DronePoint 即可。")
    with turn((0,0,0)):
        _xf.translation=Vector((-20.5,0,3.2))
        plate(-3,0,0,29,35,22,SEA,[(2,6),(3,2)])
        plate(1,0,1,26,34,21,TEAL,4)
        plate(8,0,1,11,35.6,21.6,CREAM,3)
        plate(13,0,1,6,33,19,EDGE,3)
        plate(16,0,1,3,31,17,INK,3)
        # A pair of upturned lamp-eyes, no bullseye on friendly silhouettes.
        glyph(17.9,0,2,[".gg......gg.", "gwwg....gwwg", "wwww....wwww", "w..w....w..w"],
              {'g':(AQUA,.27),'w':(MINT,.51)},1.85,1.3)
        b(18.15,0,-3.2,2,3,2,GILT,.08)
        b(19.6,0,-3.2,1.8,2,1,SUN,.26)
        plate(1,0,11.6,22,22,4,SNOW,3,2)
        b(0,0,13.95,13,3,1.0,GILT)
        b(-8,0,13.85,2.8,9,1,GILT)
        for i in range(3):b(-18.2,0,-4+i*4,2.6,14,2,EDGE)
        plate(-20,0,0,3,12,7,INK,1.5)
        b(-21.8,0,0,1,8,2.5,MINT,.23)
        # Contrasting forked tail with bright tips.
        for s,suffix in SIDES:
            with turn((-12,7*s,2),0,8,-s*16):
                plate(-19,7*s,2,16,6,7,SEA,1.8,1)
                plate(-22,7*s,4.5,14,5,5,TEAL,1.6,1)
                b(-27,7*s,7.0,5,5.3,1.5,MINT,.04)
            b(-1,16*s,3,12,6,8,EDGE)
            lens(0,18*s,3,5,4.8,GILT,1)
        for s,suffix in SIDES:
            p=(-2,s*18,3)
            part("Wing"+suffix,(-22.5,s*18,6.2), "拍动围绕局部 X，飞行时左右反相，起步向后收。")
            with turn(p,s*18,0,s*9):
                plate(-3,23*s,3,15,12,6,DEEP,2,2)
                plate(-3,29*s,4,22,18,7,TEAL,[(2,5),(2,2)],2)
                plate(-1,29*s,7,20,17,4,ICE,[(2,5),(2,2)],2)
                lens(-2,29*s,9.5,2,7.0,SEA,2)
                lens(-2,29*s,10.7,1.5,4.4,INK,2)
                lens(-2,29*s,11.7,1,2.6,MINT,2,.26)
                lens(-2,29*s,-.2,3.8,6.5,SEA,2)
                lens(-2,29*s,-2.6,1.4,4.6,AQUA,2,.18)
                b(-7,s*37,4,13,6,5,TEAL)
                b(-8,s*39,6.9,11,5,2.2,GILT)
                b(-12,s*42,5,10,5,4,SNOW)
                b(-17,s*44,5,7,4.5,3.7,ICE)
                b(-19,s*45.5,6.7,4,4,2.2,AQUA,.05)
    

def turret():
    start("Turret","桥墩","ally", (388,71,0), {"Feet":[0,0,0],"Yaw":[0,0,38],"Lens":[38,0,74]},
          "工程师的固定支援装置。承台贴地，头部单独转向。青色前窗与起点重合。")
    plate(0,0,14,58,57,18,DEEP,9,2)
    plate(0,0,21,54,54,10,TEAL,10,2)
    lens(0,0,27,7,26,INK,2,.02,True)
    lens(0,0,31.5,4,23,GILT,2,.02,True)
    lens(0,0,35.5,5,21,SEA,2,.02,True)
    for s,side in SIDES:
        for r in [-1,1]:
            p=(r*23,s*22,12)
            with turn(p,0,0,r*s*28):
                b(r*23,s*22,12,25,17,14,EDGE)
                plate(r*32,22*s,6,27,20,12,INK,3,2)
                plate(r*32,22*s,14,25,18,10,GILT,3,2)
                plate(r*30,22*s,19,23,17,6,CREAM,3,2)
                b(r*32,s*22,22.95,8,8,2.2,SEA)
                b(r*32,s*22,24.35,4,4,1.2,STEEL)
                b(r*44.6,22*s,13.9,1.8,11,4,SEA)
                b(r*45.6,22*s,14.1,.8,7,2.3,MINT,.14)
        b(-1,27.3*s,20,15,3.2,6.8,EDGE)
        for q in [-4,0,4]:b(q,28.8*s,20,2,1,3.3,AQUA,.06)
    b(28.7,0,14,4,19,10,SEA)
    b(31,0,14,2,14,4,MINT,.15)
    part("Head",(0,0,38),"以底部转台为中心偏航，普通工作时整体上下轻压，避免机械件分离。")
    lens(0,0,38.2,8,19,NAVY,2,.018,True)
    lens(0,0,43,8,17,EDGE,2)
    lens(0,0,47,5,17.5,STEEL,2)
    with turn((0,0,0)):
        _xf.translation=Vector((0,0,9))
        plate(-3,0,45,36,42,14,SEA,5,2)
        plate(-2,0,65,48,51,41,TEAL,[(4,9),(5,4)])
        plate(5,0,66,43,53.8,40.8,CREAM,[(4,8),(5,4)])
        plate(15,0,65,22,52,38,SEA,[(4,8),(4,3)])
        plate(21,0,65,14,47,35,EDGE,5)
        plate(27,0,65,6,44,32,INK,5)
        # A faceted square search-light in a blue-white ceramic socket.
        lens(31,0,65,5,14,TEAL,0,.04,True)
        lens(34,0,65,4,11,DEEP,0,.02,True)
        lens(36,0,65,2.5,9,AQUA,0,.21,True)
        lens(37.5,0,65,1,6.2,LIGHT,0,.48)
        for s,side in SIDES:
            b(30.3,18*s,65,2,4,10,STEEL)
            for h in (62,68):b(31.4,18*s,h,1,3,3,SUN,.15)
            lens(-1,27*s,65,5,13,INK,1)
            lens(-1,30*s,65,4,10,GILT,1)
            lens(-1,32*s,65,2,6,TEAL,1)
            b(-1,33.4*s,65,6,1.3,3,MINT,.15)
            b(-17,23*s,81,10,3,6,TEAL)
            for i in range(3): b(-17+5*i,25.6*s,54,2.5,3.6,6,DEEP)
        plate(-27,0,66,5,39,29,DEEP,5)
        plate(-30,0,66,2,32,24,INK,4)
        for i in range(3): b(-31.2,0,72-6*i,1.2,23,2.4,TEAL,.05)
        plate(-3,0,86,34,37,7,GILT,6,2)
        b(10,0,87,22,36,6,GILT)
        b(22,0,87,5,39,5,SUN,.025)
        plate(-4,0,94,17,28,14,SEA,3)
        plate(4,0,94,5,24,11,INK,2)
        for s,side in SIDES:
            b(7,6*s,94,2,4.5,5.7,MINT,.38)
            b(7,6*s,97,1.99,2.5,1.4,ICE,.43)
        b(-8,-11.5,101,3.8,4,12,EDGE)
        b(-8,-12,108,6,6,5,AQUA,.20)
    

def skater():
    start("Skater","滑轮仔","mob",(223,178,0),
          {"Core":[36,0,55],"Base":[0,0,0]},"地面小型突进角色。背部大钥匙和后掠尾灯体现冲劲。")
    BAKED="E0491A"; APRICOT="FF9249"; TANG="FF691F"; TOAST="792C29"
    with turn((0,0,0)):
        _xf.translation=Vector((-6,0,7))
        plate(-2,0,45,60,62,52,BAKED,8)
        plate(7,0,50,52,65,49,TANG,[(4,9),(5,4)])
        plate(-7,0,27,56,59,19,TOAST,5)
        plate(-2,0,20,48,53,10,EDGE,6,2)
        plate(-1,0,70,58,59,13,APRICOT,7,2)
        b(2,0,77.3,51,10,2.5,CREAM)
        b(10,0,78.8,24,4,1.2,GILT)
        plate(28,0,45,15,64,40,OCHRE,6)
        enemy_window(40.2,48,63,38,CREAM)
        eyes(41,0,50,17,13,SNOW,GILT)
        b(40.8,0,48,2.4,5,6,GILT,.23)
        # Split lower lip and small canines in contrasting porcelain.
        plate(31,0,27,13,54,10,TANG,2)
        for s,side in SIDES:
            b(40.4,s*15,33.2,3.2,5,8,CREAM)
            b(39.8,23*s,41,3.4,6,2.5,PINK,.08)
            b(29,31*s,51,10,6.5,12,TOAST)
            with turn((8,24*s,72),rx=-s*8,ry=-27):
                plate(8,24*s,80,17,12,22,TOAST,3,1)
                plate(10,24*s,82,17,12.5,17,TANG,2,1)
                b(19,24*s,82,3,8,9,GILT,.11)
            b(-9,32*s,49,28,5,22,BAKED)
            vents(-10,34.8*s,49,EDGE,6,11,side=s)
            b(6,30*s,16,12,16,19,NAVY)
            # Painted paw flashes high on the flank and a horizontal tail lamp.
            with turn((-23,27*s,55),ry=20):
                b(-30,s*28,56,28,13,12,TOAST)
                b(-35,s*28,60,29,10,10,TANG)
                b(-44,s*28,65,19,10.3,4,GILT)
        plate(-32,0,49,9,44,34,TOAST,6)
        b(-37,0,47,3,28,12,EDGE)
        b(-39,0,47,2,23,5,PINK,.2)
        lens(-15,0,78,8,11,EDGE,2)
        lens(-15,0,82,5,7,GILT,2)
    for s,side in SIDES:
        part("Wheel"+side,(0,34*s,18),"滚动绕 Y，当轮子接地时保持轮心等高。")
        rollers(0,34*s,18,18,s,TANGERINE)
    part("Key",(-21,0,90),"上弦绕 Z 快转，撞击后小幅摆动。")
    b(-21,0,92,6,7,14,OCHRE)
    b(-18,0,92,3,6,11,GILT)
    for s,side in SIDES:
        # Open loops, large enough to read against the horizon.
        b(-21,12*s,95,7,18,5,GILT)
        b(-21,12*s,107.5,7.8,18,5,SUN)
        b(-21,21*s,101,7,6,14,GILT)
    b(-21,0,101,7,8,17,GILT)
    b(-17,0,101,2,6,7,CREAM,.07)


def fork():
    start("Fork","双管鸥","mob",(202,-148,0),
          {"Core":[46,0,83],"Base":[0,0,0],"WingL":[39.428,-56.107,75],"WingR":[39.428,56.107,75]},
          "地面横移。高挑双足、金喙、两侧天蓝色发光翼舱。翅膀随两束斜光同步外偏后归位。")
    BAY="2A86D9"; TOP="53BEFF"
    # Bird-like profile, high shoulder and two offset tail feathers.
    plate(-5,0,72,68,73,52,DEEP,[(6,11),(6,4)])
    plate(-6,0,61,61,67,37,INDIGO2,7)
    plate(-4,0,45,48,61,22,INK,6,2)
    plate(9,0,61,54,61,34,BAY,6)
    plate(23,0,65,31,58,33,ICE,6)
    b(38.3,0,59,3,28,6,LILAC)
    plate(35,0,66,10,38,10,SNOW,3)
    for s,side in SIDES:
        with turn((-28,s*13,69),ry=21,rz=-s*12):
            plate(-38,s*13,72,39,14,15,BAY,4,1)
            plate(-45,s*13,75,30,13,10,TOP,3,1)
            b(-57,s*13,76,8,14,10,ICE)
        b(-3,35*s,87,30,14,27,EDGE)
        lens(0,39*s,87,12,12,BAY,1)
        b(-3,21*s,40,17,14,18,NAVY)
    # A strongly arched forehead, tapered beak with light at the hinge.
    plate(-3,0,99,76,78.6,57,EDGE,[(6,11),(6,4)])
    plate(-3,0,112,77,78,36,ICE,8)
    plate(5,0,118,64,76,29,SNOW,6)
    plate(-10,0,128,43,54,14,FROST,5,2)
    with turn((-12,0,131),ry=-32):
        plate(-15,0,139,24,13,16,BAY,3,1)
        plate(-22,0,143,18,13,9,TOP,2,1)
    # The crest reaches exactly the top of the gameplay silhouette.
    b(-28,0,144,12,13,12,INDIGO2)
    b(-31,0,150,10,12,8,PINK,.065)
    enemy_window(42,97,79,44,DEEP)
    eyes(43,0,100,19,13,SNOW,ROSE,.37)
    plate(40,0,84,10,29,14,OCHRE,3)
    plate(42.6,0,85,5.8,26,10.8,GILT,2,0,.13)
    b(45.3,0,83,1.4,13,6,SUN,.31)
    b(42.1,0,76,4,16,5,TANGERINE)
    plate(-42,0,104,10,51,24,NAVY,5)
    b(-47,0,103,3,29,7,LILAC)
    for s,side in SIDES:
        b(42,30*s,94,3,8,3,PINK,.15)
        with turn((35,19*s,118),rx=s*10):
            b(36,19*s,118,12,40,8,FROST)
            b(39,19*s,121,10,38,6,SNOW)
    for s,side in SIDES:
        part("Foot"+side,(-3,s*21,39),"绕 X 小幅摆腿并沿 Y 交替侧移。伸直时鞋底接地。")
        b(-3,s*21,36,15,15,16,EDGE)
        b(-3,s*21,24,10,10,21,OCHRE)
        b(1,s*21,25,4,9,18,GILT)
        plate(3,s*21,10,36,23,13,BRONZE,4,2)
        plate(4,s*21,5,39,28,10,INK,4,2)
        plate(5,s*21,12,36,27,10,GILT,3,2)
        b(21,s*21,12,7,19,7,SUN)
        part("Wing"+side,(0,39*s,87),"向外偏航，短缩后复位，保持翼舱与头部轮廓分离。")
        with turn((0,39*s,87),rz=s*10):
            plate(-3,49*s,79,44,22,41,INDIGO2,6)
            plate(6,49*s,93,45,21,19,BAY,5)
            plate(5,49*s,99,42,20,12,TOP,4)
            for k in range(3):
                with turn((-16,55*s,90),ry=k*11):
                    b(-23-k*5,55*s,90-k*8,31,8,10,ICE)
                    b(-35-k*5,55*s,90-k*8,8,9,10,BAY)
            lens(19,49*s,75,31,15,DEEP)
            lens(31,49*s,75,10,15,BAY)
            lens(36,49*s,75,6,12,FROST)
            lens(38,49*s,75,4,10,EDGE)
            lens(40,49*s,75,3,7,PINK,0,.19)
            lens(41,49*s,75,1.6,4,SNOW,0,.31)
            b(12,60*s,96,17,4,6,SNOW)


def ram():
    start("Ram","破门牛","elite",(50,401,0),
          {"Base":[0,0,0],"Core":[76,0,119]},
          "重型冲刺。角向外上挑，脚下方正。第一次前压后重新抬头，第二次冲刺重新俯身。")
    BERRY="FF4674"; LOW="A51B4E"; CHERRY="DE2455"; SHADE="5B1C42"; HIGH="FFBBA4"
    # A thick dark shoulder yoke and an raspberry ceramic wedge.
    plate(-6,0,85,108,121,89,SHADE,[(9,15),(9,8)])
    plate(1,0,75,99,117,68,LOW,12)
    plate(-8,0,46,94,109,28,EDGE,9,2)
    plate(-2,0,60,95,111,25,DEEP,7)
    plate(3,0,123,113,120,95,CHERRY,[(10,19),(11,9)])
    plate(-2,0,145,110,123,44,BERRY,[(6,15),(8,7)])
    plate(15,0,149,83,116,53,CHERRY,9)
    plate(1,0,169,90,103,18,LOW,13,2)
    plate(4,0,177,83,91,12,BERRY,12,2)
    for y in (-15,0,15):b(-9,y,183,38,8,4,SHADE)
    # Broad face window, no bright corners competing with the gameplay eye.
    plate(53,0,127,24,111,72,SHADE,11)
    enemy_window(70,129,102,60,INK)
    eyes(71,0,136,28,15,CREAM,CORAL,.31)
    plate(65,0,111,13,69,32,EDGE,5)
    plate(69,0,115,10,62,22,SLATE,4)
    for s,side in SIDES:
        lens(74,s*18,115,4,6.6,INK)
        with turn((62,24*s,153),rx=s*13):
            b(61,24*s,153,19,48,13,SHADE)
            b(62,24*s,157,19,50,10,BERRY)
            b(70,24*s,149,3,44,4,HIGH,.04)
        b(0,s*59,122,48,32,36,EDGE)
        hub(1,65*s,122,19,s)
        b(-27,54*s,102,24,7,28,SHADE)
        b(-30,s*49,77,30,11,18,EDGE)
        b(-7,34*s,49,58,33,30,NAVY)
        with turn((-32,s*31,160),ry=-14,rx=-s*15):
            plate(-32,s*31,169,32,21,28,INK,4)
            plate(-32,s*31,179,27,20,11,SLATE,4,2)
            b(-32,s*31,184,24,18,6,BRONZE)
            b(-32,s*31,188,15,12,3,SUN,.07)
    # Brass nose ring relief opening onto the dark lower lip.
    b(72.5,0,119,6,19,9,GILT,.16)
    b(75,0,119,2,9,6,SUN,.35)
    for s,_ in SIDES:
        b(74,s*8,111,5,5,15,GILT,.1)
    b(74,0,104,5.5,17,5,SUN,.18)
    plate(50,0,82,22,91,34,SEA,6)
    plate(59,0,82,14,83,29,EDGE,5)
    for y in [-26,-9,9,26]:
        with turn((67,y,82),rx=-24):b(67,y,82,6,9,20,GILT,.025)
    plate(-60,0,110,15,81,86,EDGE,11)
    plate(-68,0,110,8,72,68,SHADE,7)
    for h in [96,110,124]:
        b(-73,0,h,4,54,8,INK)
        b(-75.2,0,h+2,1,45,3,SLATE)
    b(-61,0,60,10,31,26,EDGE)
    b(-67,0,57,4,24,8,RED,.13)
    for s,side in SIDES:
        part("Foot"+side,(-3,34*s,42),"重步绕 Y 摆动。受击时两脚撑地，鞋底保留地面接触。")
        plate(-4,34*s,35,53,38,43,EDGE,6,1)
        plate(6,35*s,22,81,54,27,LOW,7,2)
        plate(6,35*s,9,85,56,18,INK,7,2)
        plate(25,35*s,21,48,55,21,BERRY,6,2)
        b(49,35*s,20,4,39,9,CREAM)
        b(50,35*s,15,4,5,18,EDGE)
        for dx in (-17,5,27):b(dx,61*s,9.5,9,6,13,NAVY)
        part("Arm"+side,(4,64*s,118),"侧甲随受力先缩后弹，二次冲刺预备时再次前摆。")
        b(17,69*s,113,49,23,32,SLATE)
        plate(23,78*s,99,60,39,75,SEA,7)
        plate(34,81*s,98,47,42,91,DEEP,11)
        plate(39,80*s,104,51,49,102,EDGE,[(8,13),(10,5)])
        plate(52,80*s,105,34,47,103,LOW,9)
        plate(64,80*s,106,17,44,99,BERRY,[(9,9),(8,4)])
        plate(71,80*s,105,10,37,86,CHERRY,6)
        plate(75,80*s,109,6,26,55,SHADE,6)
        b(77,80*s,109,4,11,27,INK)
        b(79,80*s,109,2,6,18,HIGH,.11)
        for u in (-1,1):
            b(76,80*s,106+u*34,4,26,6,CREAM)
            b(78.5,80*s,106+u*34,1.6,11,4,STEEL)
        for h in (87,98,109):b(34,104*s,h,18,4,6,STEEL)
        plate(31,80*s,153,54,37,13,CHERRY,7,2)
        b(38,80*s,159,23,12,5,HIGH)
        part("Horn"+side,(13,54*s,162),"围绕 Y 前勾，冲击时沿 X 收起后回摆。")
        b(14,58*s,164,39,32,24,SHADE)
        plate(18,65*s,169,41,28,23,BRONZE,4,1)
        plate(20,78*s,173,35,26,24,GILT,4,1)
        plate(24,91*s,175,31,24,22,CREAM,4,1)
        plate(29,99*s,182,26,18,23,BONE,3,1)
        plate(33,102*s,194,21,15,20,CREAM,3,1)
        b(38,102*s,207,15,12,14,SNOW,.046)
        b(45,102*s,208,8,10,10,CREAM)


def press():
    start("Press","重压机","boss",(-405,-380,0),
          {"Base":[0,0,0],"Core":[141,0,208]},
          "重型压机。双臂先抬起，交错两拍回落。横梁沿导柱跳动，两侧压块各自反向摆动。")
    IRON="2B3149"; SAND="FFE198"; RUST="934325"; PAINT="FF9818"
    TAR="15162A"; MANGO="FFC827"; GOLD="DF7525"
    # Low central iron jaw with visible negative space at the corners.
    plate(-5,0,32,161,166,50,IRON,17,2)
    plate(0,0,16,176,188,21,INK,21,2)
    plate(0,0,7,150,163,14,OCHRE,16,2)
    b(71,0,8,10,116,9,TANGERINE,.25)
    plate(-2,0,52,201,217,37,SLATE,17,2)
    plate(-5,0,82,219,251,41,RUST,[(19,28),(19,11)],2)
    plate(0,0,96,223,256,26,PAINT,[(19,28),(19,11)],2)
    plate(0,0,111,232,262,14,MANGO,19,2)
    plate(3,0,123,188,203,19,TAR,15,2)
    plate(-9,0,203,196,224,147,IRON,[(16,32),(23,11)],2)
    plate(-9,0,257,194,233,113,RUST,21,2)
    plate(1,0,288,178,235,85,GOLD,18)
    plate(3,0,311,195,247,57,MANGO,15)
    plate(3,0,340,207,252,19,IRON,15,2)
    plate(3,0,350,187,245,12,SLATE,13,2)
    # Slotted lower jaw and porcelain bite pads.
    plate(100,0,85,28,169,44,TAR,6)
    for i in range(6):
        with turn((115,(i-2.5)*24,85),rx=-23):
            b(114,(i-2.5)*24,85,9,13,34,MANGO)
    for s,side in SIDES:
        plate(99,106*s,90,44,33,57,RUST,7)
        plate(112,106*s,92,25,32,46,GOLD,6)
        b(125,106*s,96,7,21,16,SAND)
        # Chamfered rail along the cheeks and a continuous shoulder through pin.
        b(79,99*s,208,46,34,161,INK)
        b(95,99*s,194,34,38,123,GOLD)
        b(113,99*s,185,14,32,108,MANGO)
        b(119,99*s,188,9,20,76,RUST)
        for z in (161,188,215):b(124,99*s,z,6,12,10,SAND,.04)
        b(3,132*s,274,118,82,74,TAR)
        b(8,151*s,293,89,51,89,SLATE)
        hub(9,152*s,290,41,s)
        b(-15,111*s,194,111,19,73,EDGE)
        for x in (-52,-28,-4,20):b(x,121*s,194,11,8,64,STEEL)
        # Cylindrical floating bearing at the back of each rail.
        lens(-67,75*s,337,37,37,IRON,2,.018,True)
        lens(-67,75*s,354,14,34,TAR,2,.018,True)
        b(-66,75*s,353,47,44,19,STEEL)
    # A shallow, squared-off chest socket. Leave room for real push and pull.
    plate(91,0,204,41,171,109,TAR,17)
    plate(110,0,204,11,153,101,STEEL,13)
    plate(115,0,204,9,139,93,IRON,11)
    plate(119,0,204,8,116,84,INK,10)
    for s,_ in SIDES:
        for z in (184,232):b(122,s*60,z,9,12,12,PAINT,.04)
        b(122,s*51,208,10,9,24,RED,.14)
    # Oversized brow and stepped scar. The centre stays dark around the lamp.
    plate(101,0,288,35,233,87,RUST,13)
    plate(115,0,283,21,216,72,EDGE,11)
    plate(125,0,281,13,203,62,INK,9)
    for s,side in SIDES:
        with turn((137,52*s,280),rx=13*s):
            b(134,52*s,278,10,66,25,CORAL,.18)
            b(137,52*s,279,8,47,18,CREAM,.38)
            b(136,54*s,267,6,36,8,RED,.17)
            b(119,52*s,311,41,103,29,RUST)
            b(127,52*s,318,36,104,21,MANGO)
            b(141,52*s,323,12,95,8,SAND)
        b(130,89*s,277,10,11,24,GILT,.1)
        b(126,89*s,307,21,18,19,IRON)
        b(137,89*s,307,6,9,10,STEEL)
    plate(-103,0,228,31,171,133,EDGE,17)
    plate(-117,0,222,20,151,109,TAR,13)
    for z in range(187,259,23):
        b(-128,0,z,13,115,13,SLATE)
        b(-134,0,z+3,6,107,5,STEEL)
    for s,_ in SIDES:
        b(-105,96*s,218,31,23,112,PAINT)
        b(-121,96*s,221,8,14,76,IRON)
        b(-126,96*s,236,5,11,27,TANGERINE,.2)
    part("Core",(134,0,208),"受击向内压，预警向前推。方形亮窗只作即时接触反馈。")
    plate(111,0,208,37,51,51,SLATE,6)
    plate(125,0,208,15,73,70,RUBY,13)
    plate(131,0,208,11,62,60,RED,11,0,.08)
    plate(134,0,208,9,51,49,TANGERINE,8,0,.17)
    plate(137,0,208,6,38,38,SUN,6,0,.28)
    b(140,0,208,2,24,24,SNOW,.55)
    part("Crown",(-8,0,370),"整组双柱横梁沿 Z 抬起，受压后延迟回落。")
    for s,side in SIDES:
        # Long telescoping guide: the lower end remains in the shoulder housing.
        plate(-19,s*86,349,54,46,143,IRON,6,2)
        plate(-19,s*86,374,46,41,89,STEEL,5,2)
        b(5,s*86,381,7,18,64,ICE)
        b(-43,s*86,379,9,25,56,NAVY)
        plate(-19,s*86,412,72,67,33,RUST,9,2)
        plate(-19,s*86,418,81,73,20,MANGO,9,2)
    # Wide bridge, broken black band, a downward motif read against the skyline.
    plate(-9,0,438,116,272,58,IRON,15)
    plate(5,0,448,116,270,53,PAINT,12)
    plate(7,0,463,123,266,24,MANGO,13,2)
    plate(1,0,476,104,241,9,GOLD,11,2)
    plate(60,0,440,15,222,42,TAR,7)
    for side in (-1,1):
        for k in (0,1,2):
            y=side*(34+k*27)
            with turn((68,y,440),rx=side*27):
                b(68,y,440,7,15,35,MANGO)
        b(-5,side*91,480,52,42,12,SLATE)
        b(63,side*119,443,14,17,29,SLATE)
        b(70,side*119,443,9,9,18,CREAM)
        b(-68,side*98,433,13,30,30,TAR)
        b(-76,side*98,433,5,21,14,RED,.16)
    plate(65,0,435,13,50,48,RUST,6)
    plate(72,0,433,10,44,43,RED,6,0,.08)
    glyph(78,0,432,["XX...XX",".XX.XX.","..XXX..","...X..."],{'X':(CREAM,.24)},5,5)
    b(-62,0,441,12,129,27,GOLD)
    b(-69,0,441,7,105,12,SAND)
    for s,side in SIDES:
        part("Arm"+side,(-5,162*s,297),"肩部先退并向内扣，动作峰值早于胸部。交错扇射做两次短回弹。")
        b(-6,169*s,295,104,88,82,TAR)
        plate(-6,192*s,287,117,111,116,IRON,14)
        plate(8,210*s,299,132,146,105,RUST,18)
        plate(16,214*s,314,139,146,91,PAINT,13)
        plate(20,215*s,348,149,147,33,MANGO,18,2)
        plate(21,215*s,367,112,109,11,GOLD,12,2)
        b(25,215*s,374,66,28,8,IRON)
        b(26,215*s,378,53,16,7,SAND)
        b(-14,215*s,289,49,156,38,IRON)
        hub(-14,289*s,291,36,s)
        plate(83,217*s,308,28,110,102,TAR,16)
        plate(96,217*s,309,16,94,86,SLATE,13)
        plate(103,217*s,309,12,82,74,IRON,11)
        for z in (290,309,328):
            b(109,217*s,z,9,54,10,TANGERINE,.14)
            b(114,217*s,z+1,4,38,6,SUN,.14)
        # Two broad upper sliders allow the independent lower block to rock.
        plate(5,237*s,238,107,85,86,INK,14,2)
        plate(10,237*s,235,94,71,66,SLATE,13,2)
        b(42,240*s,207,56,61,82,STEEL)
        b(71,240*s,218,10,18,68,FROST)
        plate(-54,214*s,302,17,109,78,IRON,12)
        b(-64,214*s,308,8,75,18,PAINT)
        part("Claw"+side,(43,254*s,186),"伸缩压块绕腕部反向回摆，承接肩部重量。")
        plate(40,245*s,189,92,85,62,TAR,12)
        plate(44,245*s,162,121,109,69,IRON,13)
        plate(48,245*s,133,136,116,73,RUST,14)
        plate(52,245*s,130,142,120,64,PAINT,15)
        plate(54,245*s,98,145,121,31,MANGO,15,2)
        plate(54,245*s,79,138,115,17,SLATE,12,2)
        plate(55,245*s,68,127,103,11,TAR,8,2)
        b(122,245*s,133,10,101,42,TAR)
        for d in (-1,0,1):
            with turn((127,s*245+d*27,133),rx=-s*23):
                b(127,s*245+d*27,133,6,14,36,MANGO)
        for x in (16,52,88):b(x,s*303,128,19,7,36,GOLD)
        lens(88,s*245,188,13,25,SLATE,0)
        lens(97,s*245,188,10,17,INK,0)
        lens(103,s*245,188,6,10,RED,0,.11)

def overlord():
    start("Overlord","终班监工","boss",(-405,382,0),
          {"Base":[0,0,0],"Core":[141,0,208],"Light":[13,0,399],"Left":[94,-215,220],"Right":[94,215,220]},
          "浮动港口灯塔，灯舱、胸灯、左右浮鼓独立。来向一侧先向内让，另一侧抬起再落。")
    OCEAN="1C3966"; DEEPBLUE="202049"; MARINE="2062A1"; INDIGO="21447D"; BRASS="D78727"
    # Discrete lower hull, waterline and cream rub rail.
    lens(-8,0,17,34,68,INK,2,.018,True)
    lens(-8,0,15,21,80,SEA,2,.018,True)
    lens(-8,0,9,12,84,AQUA,2,.12,True)
    plate(3,0,43,175,191,45,DEEPBLUE,[(17,38),(18,20)],2)
    plate(-5,0,66,216,230,52,OCEAN,[(18,31),(22,15)],2)
    plate(1,0,93,236,269,35,RED,[(18,34),(21,18)],2)
    plate(-1,0,111,241,273,12,CREAM,[(18,35),(21,18)],2)
    plate(-8,0,122,249,277,15,DEEPBLUE,[(18,36),(21,18)],2)
    plate(-5,0,187,221,246,128,INDIGO,[(21,36),(24,17)],2)
    plate(-18,0,241,209,235,91,OCEAN,[(22,32),(21,13)],2)
    plate(7,0,249,197,236,69,MARINE,13)
    plate(9,0,265,214,226,52,CREAM,[(16,34),(22,16)],2)
    # The face is in the wheelhouse. Keep its dark rim separate from the chest light.
    plate(94,0,269,55,225,77,DEEPBLUE,15)
    plate(118,0,269,21,206,65,EDGE,10)
    plate(129,0,269,9,195,57,INK,9)
    for s,side in SIDES:
        with turn((135,53*s,268),rx=s*13):
            b(134,53*s,268,9,58,23,SUN,.23)
            b(138,53*s,267,6,44,18,SNOW,.34)
            b(136,53*s,255,7,33,8,ROSE,.18)
            b(131,53*s,289,23,87,13,RUBY)
            b(137,53*s,294,20,87,11,CORAL)
        b(134,88*s,256,6.2,10,12,GILT,.15)
        # Struts sweep around the face but the lamp always has a black border.
        b(98,100*s,195,28,28,112,DEEPBLUE)
        b(112,92*s,189,23,20,93,MARINE)
        plate(119,100*s,200,21,17,77,CREAM,4)
        with turn((121,71*s,171),rx=s*22):
            b(119,71*s,171,20,19,57,GILT)
            b(128,71*s,166,10,13,38,BRASS)
        lens(116,75*s,74,14,22,EDGE,0,.018,True)
        lens(124,75*s,74,7,16,TEAL,0)
        lens(128,75*s,74,5,9,MINT,0,.15)
        for h in [155,177,199]:
            b(24,s*121,h,64,11,12,DEEPBLUE)
            b(24,s*127,h+1,49,4,5,STEEL)
        b(-48,s*135,214,84,84,50,EDGE)
        b(-29,s*157,225,87,56,49,INDIGO)
        hub(-50,s*153,219,39,s)
        # Signal stacks along the back. Red lamps and strips read from side views.
        with turn((-71,80*s,260),rx=-s*8):
            plate(-71,80*s,282,60,47,86,EDGE,9,2)
            plate(-71,80*s,309,62,51,18,RED,8,2)
            plate(-71,80*s,331,55,46,26,INK,9,2)
            plate(-71,80*s,339,58,49,10,SLATE,8,2)
            plate(-71,80*s,345,35,30,5,INK,5,2)
            b(-42,80*s,331,6,22,9,SUN,.08)
    # Pearl enamel bow plate and a separate bearing for the glowing core.
    plate(103,0,193,27,163,95,DEEPBLUE,16)
    plate(112,0,197,12,148,83,NAVY,14)
    plate(116,0,202,9,130,77,BRASS,12)
    plate(118,0,204,10,117,73,INK,11)
    for s,_ in SIDES:
        b(124,s*49,209,7,10,28,RED,.11)
        b(128,s*49,216,4,8,10,SNOW,.24)
    b(117,0,139,19,113,24,INK)
    for i in range(5):
        with turn((129,19*(i-2),139),rx=20):
            b(129,19*(i-2),139,7,10,16,BRASS)
    # Stern grille, cabin doors and exposed locator lamps.
    plate(-107,0,191,29,139,90,DEEPBLUE,17)
    plate(-124,0,191,10,109,78,EDGE,14)
    for z in (169,191,213):
        b(-130,0,z,9,86,12,SLATE)
    for s,_ in SIDES:
        b(-117,79*s,212,17,21,58,RED)
        b(-126,79*s,218,8,11,26,ROSE,.12)
    # Crown socket, fixed machinery.
    plate(5,0,298,219,222,22,RED,[(18,35),(21,16)],2)
    plate(3,0,309,221,232,12,CREAM,[(20,38),(24,19)],2)
    plate(5,0,319,190,185,16,RUBY,[(16,33),(22,14)],2)
    lens(13,0,332,19,75,EDGE,2,.018,True)
    lens(13,0,341,10,72,GILT,2,.03,True)
    part("Core",(134,0,208),"胸灯接触时向内缩，约 90 毫秒回复。弱点在灯面中央。")
    lens(108,0,208,32,22,NAVY,0)
    lens(125,0,208,15,35,RUBY,0,.024,True)
    lens(131,0,208,12,30,RED,0,.08,True)
    lens(135,0,208,9,24,SUN,0,.22,True)
    lens(138.25,0,208,3.8,17,CREAM,0,.45,True)
    b(140.25,0,208,1.5,17,17,SNOW,.58)
    part("Crown",(-8,0,370),"灯舱延迟回摆。环形攻击让前方断口朝着安全方向，交叉落区时两臂交替收起。")
    lens(-8,0,314,74,38,EDGE,2)
    lens(-8,0,325,45,39,BRASS,2)
    lens(13,0,351,20,61,RED,2,.018,True)
    lens(13,0,367,14,65,CREAM,2,.018,True)
    lens(13,0,378,13,72,EDGE,2,.018,True)
    lens(13,0,403,47,52,BRASS,2,.08,True)
    lens(13,0,402,34,56,SUN,2,.27,True)
    for i in range(6):
        with turn((13,0,403),rz=30+i*60):
            b(69,0,403,12,10,46,RUBY)
            b(74,0,403,5,5,37,RED)
    lens(13,0,427,13,67,RED,2,.018,True)
    lens(13,0,437,13,55,CORAL,2,.018,True)
    lens(13,0,448,13,40,RUBY,2,.018,True)
    lens(13,0,456,8,22,BRASS,2)
    b(13,0,468,13,13,24,GILT)
    b(13,0,481,24,25,10,SUN,.16)
    # Broken aureole below the rotating light. A real gap faces forward.
    for j in range(2,15):
        with turn((13,0,382),rz=22.5*j):
            b(88,0,381,36,25,10,BRASS)
            b(100,0,389,19,22,10,GILT,.052)
            b(102,0,395,16,17,4,SUN,.14)
    # Two massive hinged buoy housings. White and red hoop interrupted by navy pads.
    for s,side in SIDES:
        part("Arm"+side,(-5,162*s,297),"受击一侧向内后收。两只浮鼓错开回弹，保留单侧受力方向。")
        with turn((-41,145*s,217),rz=s*14):
            b(-10,173*s,219,108,54,42,EDGE)
            b(-18,191*s,237,75,43,24,MARINE)
        plate(3,215*s,214,98,86,113,INDIGO,16)
        plate(18,215*s,218,75,102,128,OCEAN,18)
        b(-4,159*s,271,59,61,67,DEEPBLUE)
        plate(13,169*s,292,78,73,58,INDIGO,10,2)
        b(19,167*s,322,55,53,9,CREAM)
        b(19,167*s,328,43,42,5,GILT)
        plate(3,215*s,154,90,91,28,CREAM,14,2)
        plate(3,215*s,141,84,84,16,RED,12,2)
        plate(6,215*s,285,93,92,32,CREAM,14,2)
        plate(6,215*s,301,86,84,14,RED,12,2)
        b(3,215*s,313,32,47,14,NAVY)
        b(3,215*s,324,21,27,10,GILT)
        for x in (-20,6,32):b(x,266*s,225,15,9,52,SLATE)
        lens(56,215*s,220,17,63,INK,0,.018,True)
        lens(65,215*s,220,16,57,RED,0,.018,True)
        lens(73,215*s,220,13,43,DEEPBLUE,0,.018,True)
        lens(80,215*s,220,11,30,SEA,0,.024,True)
        lens(85,215*s,220,11,22,TEAL,0,.05)
        lens(91,215*s,220,6,14,AQUA,0,.14)
        for a in (45,135,225,315):
            with turn((78,215*s,220),rx=a):
                b(77,215*s,265,12,23,20,CREAM)
        plate(-39,215*s,228,37,74,69,DEEPBLUE,9)
        b(-57,215*s,227,11,49,37,NAVY)
        b(-64,215*s,229,5,32,14,BRASS)
        part("Claw"+side,(43,254*s,186),"随臂做反向回弹，前臂下方的半环撞角展开。")
        # Inverted harbour anchor with a dark steel knuckle.
        plate(31,249*s,168,57,45,60,DEEPBLUE,7)
        plate(37,247*s,148,59,47,35,MARINE,8)
        plate(41,247*s,135,63,51,21,CREAM,5)
        b(41,247*s,116,42,24,33,RUBY)
        b(61,247*s,110,12,18,44,GILT)
        for a in (-1,1):
            with turn((39,247*s,94),rx=a*25):
                plate(41,247*s+a*24,95,43,49,20,EDGE,5)
                plate(50,247*s+a*30,98,34,41,17,STEEL,4)
                b(50,247*s+a*45,108,32,16,18,ICE)
                b(50,247*s+a*47,119,22,12,10,SNOW)
        lens(66,247*s,149,12,18,INK,0)
        lens(74,247*s,149,6,11,GILT)
        lens(78,247*s,149,3,6,RED,0,.13)


TACTICAL_ICONS={
    "Blast": (
        ".....a.....",
        ".a...a...a.",
        "..aaahaaa..",
        "..aahhhaa..",
        "..ahwwwha..",
        "aahwwwwwhaa",
        "..ahwwwha..",
        "..aahhhaa..",
        "..aaahaaa..",
        ".a...a...a.",
        ".....a.....",
    ),
    "Pulse": (
        "...aaaaa...",
        "..a.....a..",
        ".a..bbb..a.",
        "a..b...b..a",
        "a.b..w..b.a",
        "a.b.www.b.a",
        "a.b..w..b.a",
        "a..b...b..a",
        ".a..bbb..a.",
        "..a.....a..",
        "...aaaaa...",
    ),
}

def supply(is_health=False, tactical=None):
    key="SupplyHealth" if is_health else "SupplyShield"
    body,shadow,edge,paint,low,light = (
        (RED,RUBY,WINE,CREAM,ROSE,"FFD6CF") if is_health else
        (BLUE,INDIGO2,DEEP,ICE,AQUA,MINT))
    icon=((".HH...HH.","HHHH.HHHH","HLHHHHHHH","HHHHHHHHH",".HHHHHHH.","..HHHHH..","...HHH...","....H....")
          if is_health else
          ("....H....","..HHHHH..","HHHHHHHHH","HLLLHHHHH","HLLLHHHHH","HLLLHHHHH",".HLLHHHH.","..HLHHH..","...HHH...","....H...."))
    motif={'H':(body,.067),'L':(low,.075)}
    label="生命补给" if is_health else "护盾补给"
    offset=(420,-270 if is_health else 260,0)
    if tactical:
        # Contrast a warm radial burst with two electric wave fronts. Use
        # dark insets on all four sides and on the lid, visible from above.
        burst=tactical=="Blast"
        key="Supply"+tactical
        label="爆破箱" if burst else "脉冲箱"
        offset=(625,-270 if burst else 260,0)
        body,shadow,edge,paint,low,light=(
            (TANGERINE,OCHRE,"60243B",INK,GILT,SUN) if burst else
            (IRIS,GRAPE,PLUM,INK,AQUA,ICE))
        icon=TACTICAL_ICONS[tactical]
        motif={'a':(body if burst else VIOLET,.12),'b':(AQUA,.14),
               'h':(GILT,.14),'w':(CREAM if burst else ICE,.16)}
    start(key,label,"supply",
          offset,
          {"Landing":[0,0,43],"Half":[48,48,43],"Canopy":[0,0,86]},
          "箱底根，箱中心下移 43。落地隐藏 Chute。可直接单独加载根件。")
    plate(0,0,43,86,86,74,body,6,2)
    plate(0,0,8,94,94,12,shadow,7,2)
    plate(0,0,3,90,90,6,edge,6,2)
    plate(0,0,70,94,94,10,edge,8,2)
    plate(0,0,78,95,95,10,body,7,2)
    plate(0,0,82,74,74,4,shadow,6,2)
    plate(0,0,84,63,63,3,paint,5,2,.033)
    glyph(0,0,85.65,icon,motif,4.7,.7,2)
    for n in range(4):
        with turn((0,0,0),rz=90*n):
            # Four inset ceramic plaques and real wrap-around corner pads.
            plate(43,0,40,4,61,54,shadow,5)
            plate(45,0,40,3,55,51,paint,5,0,.036)
            glyph(46.85,0,40,icon,motif,4.1,1.25,0)
            b(39.3,39.3,42,15,15,67,edge)
            b(40.6,40.6,49,14,14,29,shadow)
            b(41,41,50,14,14,13,body)
            b(40.5,40.5,72,15,15,15,paint)
            b(40.5,40.5,11,15,15,14,paint)
            b(46.7,0,70,1.8,19,8,shadow)
            b(47.3,0,70,1.4,11,4,light,.20)
    part("Chute",(0,0,86),"只在空中显示。落地隐藏本件。允许围绕 X 轻摆，不移动箱根。")
    # Double V risers. Stairs under the rim separate the cloth from solid cargo.
    for x in (-1,1):
        for y in (-1,1):
            b(x*37,y*37,83,10,10,8,SHACKLE)
            a=Vector((x*37,y*37,85))
            c=Vector((x*40,y*40,148))
            v=c-a; ctr=(c+a)*.5
            q=v.to_track_quat('Z','Y')
            with turn(ctr,*[degrees(t) for t in q.to_euler("XYZ")]):
                b(*ctr,2.65,2.65,v.length+3,STEEL if tactical else paint,.04)
            b(x*40,y*40,149,6.5,6.5,8,SHACKLE)
    # Canopy: scalloped alternating gores, lower lip, raised top.
    canopy=paint if is_health else body
    stripe=body if is_health else paint
    if tactical:
        canopy=body
        stripe=GILT if burst else AQUA
    plate(0,0,156,123,123,9,shadow,[(15,22),(10,9)],2)
    plate(0,0,163,121,121,9,canopy,[(15,23),(13,10)],2)
    plate(0,0,171,100,100,10,canopy,[(14,20),(12,9)],2)
    plate(0,0,179,75,75,8,canopy,[(12,16),(11,7)],2)
    for n in range(4):
        with turn((0,0,0),rz=90*n):
            b(49,0,154,26,24,14,stripe)
            b(50,0,163.5,23,24,10,stripe)
            b(40,0,172,23,24,10,stripe)
            b(28,0,180,22,24,8,stripe)
            b(44,33,151,11,14,10,shadow)
            b(44,-33,151,11,14,10,shadow)
            b(58,0,150,9,15,8,low)
    plate(0,0,184,40,40,6,stripe,8,2)
    b(0,0,188,13,13,4,low,.11)

def drops():
    supply(True)
    supply(False)
    supply(tactical="Blast")
    supply(tactical="Pulse")


if __name__=="__main__":
    drone()
    turret()
    skater()
    fork()
    ram()
    press()
    overlord()
    drops()
    save_crew()
