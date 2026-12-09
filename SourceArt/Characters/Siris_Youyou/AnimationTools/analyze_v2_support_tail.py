"""Read-only common-frame support tail audit, separating changing velocity stimuli."""
import json
import hashlib
import math
import argparse
from pathlib import Path
from analyze_runtime_transition_quality import stats

OUT=Path(__file__).resolve().parents[4]/'Saved/SirisAnimationReview_20261209'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--comparison',default='extended-comparison-v2.json')
    parser.add_argument('--before',default='extended-candidate.json')
    parser.add_argument('--after',default='extended-candidate-v2.json')
    parser.add_argument('--out',default='support-tail-v2-analysis.json')
    args=parser.parse_args()
    hashes={}
    def load(name):
        path=OUT/name; raw=path.read_bytes(); hashes[str(path)]=hashlib.sha256(raw).hexdigest()
        return json.loads(raw.decode('utf-8-sig'))
    comparison=load(args.comparison)
    traces={v:{r['style']:r['frames'] for r in load(name)['runs']} for v,name in [
        ('before',args.before),('after',args.after)]}
    for variant,name in [('before',args.before),('after',args.after)]:
        assert comparison['inputs'][variant]['sha256']==hashes[str(OUT/name)], 'Comparison/trace inputs differ'
    result={'scope':'Common-frame baseline/candidate low-ankle audit. Actual Cycle state does not imply settled direction input.',
            'variants':{'before':args.before,'after':args.after},
            'input_sha256':hashes,'rows':[],
            'limitations':['A low ankle is not sole contact.','No sequence-player phase/directional blend weights are captured, so exact graph node causality remains unproven.',
                           'Common frame indices match stimuli but do not prove identical motion phase.'],
            'interpretation':'Evaluate settled velocity and changing velocity separately on common support frames; neither a median reduction nor a worse stock tail erases a local regression.'}
    for style in ['Rifle','Unarmed']:
        for direction in ['backward','left']:
            for domain,bones in [('source_bones',['foot_l','foot_r']),('target_bones',['足首D_L','足首D_R'])]:
                for bone in bones:
                    samples={v:{s['frame']:s for s in comparison['results'][v][style]['ankle_support_estimates'][direction][domain][bone]['samples']} for v in traces}
                    common=set(samples['before'])&set(samples['after'])
                    def settled(index):
                        frames=traces['after'][style]; center=frames[index]
                        return all(f['stimulus']==direction and math.dist(f['velocity_cm_s'],center['velocity_cm_s'])<0.001 for f in frames[index-1:index+2])
                    masks={'all':common,'settled_velocity':{i for i in common if settled(i)},
                           'changing_velocity':{i for i in common if not settled(i)}}
                    row={'style':style,'direction':direction,'domain':domain,'bone':bone,
                         'common_frames':{name:{'frames':sorted(mask),'statistics':{v:stats([samples[v][i]['horizontal_world_speed_cm_s'] for i in mask]) for v in traces}} for name,mask in masks.items()},
                         'only_v1_frames':sorted(set(samples['before'])-common),'only_v2_frames':sorted(set(samples['after'])-common)}
                    if style=='Rifle' and direction=='backward' and bone=='足首D_R':
                        row['largest_v2_common_samples']=[]
                        for i in sorted(common,key=lambda i:samples['after'][i]['horizontal_world_speed_cm_s'],reverse=True)[:12]:
                            observation={'frame':i,'settled_velocity':settled(i),'velocity_cm_s':traces['after'][style][i]['velocity_cm_s'],
                                         'variants':{v:samples[v][i] for v in traces}}
                            for v in traces:
                                fs=traces[v][style]; span=fs[i+1]['time_seconds']-fs[i-1]['time_seconds']
                                source_velocity=[(fs[i+1]['source_bones']['foot_r']['world']['position_cm'][k]-fs[i-1]['source_bones']['foot_r']['world']['position_cm'][k])/span for k in range(3)]
                                observation['variants'][v]={**observation['variants'][v],'source_right_foot_planar_speed_cm_s':math.hypot(*source_velocity[:2])}
                            row['largest_v2_common_samples'].append(observation)
                    result['rows'].append(row)
    target=OUT/args.out; target.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(target)


if __name__=='__main__': main()
