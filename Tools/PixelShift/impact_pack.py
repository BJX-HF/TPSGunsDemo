"""Build the portable, offline material viewer and validate file identities.
Run only in a staging tree. No render playback, editor or audio device.
"""
from pathlib import Path
import base64
import hashlib
import json
import wave
import zipfile
import argparse

HOME=Path(__file__).resolve().parents[2]
SRC=HOME/'SourceArt/PixelShift'
TOOLS=HOME/'Tools/PixelShift'
# name / clip / heading / animation length in ms / roll in degrees / sample copy
ROUTES=[
    ('RushWing','Staple','赤隼 · 出手',94,0,'双翼向上挑开，接一声短促的能量脉冲。'),
    ('SunSeal','Launch','双曜 · 出手',258,36,'四片铜金轮缘旋开，金属滑音跟着转速落下。'),
    ('Vortex','Puff','潮汐 · 出手',680,0,'两股水流拧成收窄的风眼，带起一串上行的水声。'),
    ('FalconSnap','Hit','赤隼 · 直击',96,4,'火星斜向撕开，短裂响下垫一记低撞。'),
    ('GeminiChips','GeminiImpact','双曜 · 直击',205,17,'金属厚片向外崩开，余振从低音里浮出。'),
    ('TideSpray','TideImpact','潮汐 · 首击',170,0,'两侧水花上翻，只在首次接触时响起。'),
    ('CoreBurst','Core','弱点重击',140,8,'四束亮芒向外顶开，玻璃泛音跳高一阶。'),
    ('BreakShards','Pop','击败',216,23,'紫色碎块迸开再落下，碎响由密转疏。'),
    ('ArcFork','Arc','连锁',215,-11,'两道短折线在落点分开，电声分段掠过。'),
    ('InterceptChip','InterceptSnap','拦截',76,0,'青绿碎片向内收，在来弹消失处轻响一次。')
]
UNCHANGED={'Chip','DottedRing','Radius','Glint','Bolt','Mail','OrbitBlade','WingBot','Ember','SkySpark'}
NEW_AUDIO={'GeminiImpact','TideImpact','InterceptSnap'}

def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def build(baseline):
    assert (HOME/'Check').is_dir()
    keys={k for k,*_ in ROUTES}
    sounds={r[1] for r in ROUTES}
    model=json.loads((SRC/'Signals.json').read_bytes())
    assert model['version']==1
    meshes={m['name']:m for m in model['meshes']}
    assert set(meshes)==keys|UNCHANGED and len(meshes)==len(model['meshes'])
    assert (SRC/'Signals.fbx').read_bytes().startswith(b'Kaydara FBX Binary')
    assert (SRC/'Signals.blend').stat().st_size>20000
    if baseline:
        old={m['name']:m for m in json.loads((baseline/'Signals.json').read_bytes())['meshes']}
        assert set(old)==UNCHANGED|{r[0] for r in ROUTES[:3]}
        assert {k for k in old if old[k]==meshes[k]}==UNCHANGED
        base_sounds={p.stem:p for p in (baseline/'Sound').glob('*.wav')}
        assert sounds-set(base_sounds)==NEW_AUDIO
        for k in sounds-NEW_AUDIO:
            assert sha(base_sounds[k])!=sha(SRC/'Sound'/(k+'.wav'))
        print('BASE • 10 retained meshes identical, 3 revised, 7 additional. 7 existing + 3 additional audio keys.')
    rules=json.loads((TOOLS/'PlaytestRules.json').read_bytes())
    assert all(any(x['contentDirectory']=='PixelShift/'+group for x in rules['requiredAssetGroupsWhenPresent']) for group in ['Sound','Signals'])
    spec=[]
    preview={}
    clips={}
    for i,(key,cue,title,ms,roll,desc) in enumerate(ROUTES):
        blocks=meshes[key]['blocks']
        assert all(len(b)==26 for b in blocks)
        assert meshes[key]['pivot']==[0,0,0]
        xyz=[list(q for b in blocks for q in b[2+j::3]) for j in range(3)]
        bounds=[round(max(c)-min(c),2) for c in xyz]
        wav=SRC/'Sound'/(cue+'.wav')
        with wave.open(str(wav),'rb') as f:
            assert f.getparams()[:3]==(1,2,44100)
            sound_ms=round(f.getnframes()/44.1)
            assert f.readframes(f.getnframes())[:2]==bytes(2)
        spec.append(dict(mesh=key,cue=cue,name=title,description=desc,
                         sizeCm=bounds,boxes=len(blocks),newMesh=(i>=3),newAudio=(cue in NEW_AUDIO),
                         soundMs=sound_ms,previewMs=ms,previewRollDeg=roll))
        preview[key]=blocks
        clips[cue]=base64.b64encode(wav.read_bytes()).decode('ascii')
    manifest={'version':1,'units':'cm','normal':'+X','up':'+Z','pivot':[0,0,0],
              'vortexAxis':'+Z','previewOnly':['previewMs','previewRollDeg'],
              'retainedMeshes':sorted(UNCHANGED),'items':spec}
    (HOME/'Impact.json').write_text(json.dumps(manifest,indent=2,ensure_ascii=False),encoding='utf-8')
    page=(TOOLS/'impact_page.html').read_text(encoding='utf-8')
    data=json.dumps([spec,preview,clips],separators=(',',':'),ensure_ascii=False)
    assert page.count('__EMBEDDED__')==1
    page=page.replace('__EMBEDDED__',data)
    (HOME/'index.html').write_text(page,encoding='utf-8')
    (HOME/'Check/viewer.js').write_text(page.split('<script>')[1].split('</script>')[0],encoding='utf-8')
    print('DATA •',len(spec),'mesh and WAV pairs. Standalone HTML',len(page.encode('utf8')),'bytes')


def pack():
    # Never glob the rest of a project into this archive.
    files=['Impact.json','index.html','SourceArt/PixelShift/Signals.blend',
           'SourceArt/PixelShift/Signals.json','SourceArt/PixelShift/Signals.fbx']
    files+=['SourceArt/PixelShift/Sound/'+r[1]+'.wav' for r in ROUTES]
    files+=['Tools/PixelShift/'+f for f in ['signal_art.py','impact_fx.py','build_effects.py',
        'vox.py','audit_cast.py','audit_signals.py','impact_audio.py','sound.py',
        'PlaytestRules.json','impact_pack.py','impact_page.html']]
    files+=['Check/mesh.log','Check/audio.log']
    ready=''.join(sha(HOME/f)+'  '+f+'\n' for f in sorted(files))
    (HOME/'READY.sha256').write_text(ready,encoding='utf-8',newline='\n')
    files.append('READY.sha256')
    out=HOME/'PixelShift-Impact.zip'
    with zipfile.ZipFile(out,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=8) as z:
        for k in files: z.write(HOME/k,'Impact/'+k)
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None
        assert len(z.namelist())==len(files)
        for k in files: assert hashlib.sha256(z.read('Impact/'+k)).hexdigest()==sha(HOME/k)
    print('ARCHIVE •',len(files),'files,',out.stat().st_size,'bytes',sha(out))


if __name__=='__main__':
    args=argparse.ArgumentParser()
    args.add_argument('--baseline',type=Path)
    args.add_argument('--zip',action='store_true')
    a=args.parse_args()
    build(a.baseline)
    if a.zip: pack()
