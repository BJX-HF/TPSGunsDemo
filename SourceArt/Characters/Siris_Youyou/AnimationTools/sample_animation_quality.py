"""Read-only dense local/component pose evidence for animation quality review."""
import importlib.util
import json
from pathlib import Path
import unreal

root = Path(unreal.Paths.project_dir()).resolve()
out = root / 'Saved/SirisAnimationReview_20261209'
out.mkdir(parents=True, exist_ok=True)
spec = importlib.util.spec_from_file_location('siris_math', Path(__file__).with_name('prepare_lyra_source_clips.py'))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
mapping = json.loads((root / 'Saved/SirisYouyouAnimation/snowbreak-deployment-mapping.json').read_text(encoding='utf-8'))
contracts = json.loads((root / 'Saved/SirisYouyouAnimation/lyra-animation-contracts.json').read_text(encoding='utf-8'))['contracts']
mesh = unreal.load_asset('/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny')
modifier = unreal.SkeletonModifier()
assert modifier.set_skeletal_mesh(mesh)
names = [str(x) for x in modifier.get_all_bone_names()]
parents = {n:str(modifier.get_parent_name(n)) for n in names}
selected = ['root','pelvis','spine_01','spine_03','spine_05','neck_01','head','clavicle_l','clavicle_r','upperarm_l','upperarm_r','lowerarm_l','lowerarm_r','hand_l','hand_r','thigh_l','thigh_r','calf_l','calf_r','foot_l','foot_r','ball_l','ball_r']
paths = {x['destination'] for x in mapping['mappings']}
paths.update(x['replace'] for x in mapping['mappings'])
paths.update(p.split('.')[0] for p in contracts if any('/'+layer+'/' in p for layer in ['Rifle','Unarmed']) and any(x in p for x in ['_Start','_Stop','_Pivot','_Jump','_Jog']))
records = []
for path in sorted(paths):
    seq = unreal.load_asset(path)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError('Missing sequence '+path)
    length = float(seq.sequence_length)
    count = max(2, round(length*60)+1)
    frames = []
    for index in range(count):
        t = index*length/(count-1)
        local = dict(zip(names, [m.numeric(v) for v in unreal.AnimationLibrary.get_bone_poses_for_time(seq,names,t,False,mesh)]))
        world = m.worlds(local,names,parents)
        frames.append({'time':t,'local':{n:local[n] for n in selected},'component':{n:world[n] for n in selected}})
    filename = seq.get_name()+'.json'
    (out/filename).write_text(json.dumps({'asset':path,'length':length,'sample_hz':60,'frames':frames},separators=(',',':')),encoding='utf-8')
    records.append({'asset':path,'file':filename,'frame_count':count})
    unreal.log('SIRIS_QUALITY_SAMPLED '+path)
unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
(out/'pose-sampling-manifest.json').write_text(json.dumps({'success':True,'read_only':True,'clips':records},indent=2),encoding='utf-8')
print('SIRIS_QUALITY_SAMPLING_OK '+str(len(records)))
