"""Three-way fixed-common-frame V1/V2/V3 support evidence; read-only inputs."""
import hashlib
import json
import math
from pathlib import Path
from analyze_runtime_transition_quality import stats

OUT=Path(__file__).resolve().parents[4]/'Saved/SirisAnimationReview_20261209'


def main():
    hashes={}
    def load(name):
        path=OUT/name; raw=path.read_bytes(); hashes[str(path)]=hashlib.sha256(raw).hexdigest()
        return json.loads(raw.decode('utf-8-sig'))
    a=load('extended-comparison-v2.json'); b=load('extended-comparison-v3.json')
    variants={'v1':a['results']['before'],'v2':a['results']['after'],'v3':b['results']['after']}
    assert a['inputs']['after']['sha256']==b['inputs']['before']['sha256']
    trace=load('extended-v3.json'); frames={r['style']:r['frames'] for r in trace['runs']}
    assert hashes[str(OUT/'extended-v3.json')]==b['inputs']['after']['sha256']
    result={'scope':'Common identical frame indices and common low-ankle gates across all three versions.',
            'input_sha256':hashes,'rows':[],
            'distance_proxy_definition':'Sum of sampled planar world speed times each frame interval. Disjoint low-ankle samples are allowed. This is a rectangular sampled travel proxy, not net displacement, sole-contact slip distance or visual proof.',
            'recommendation':'V3 is the more conservative final candidate given the requested emphasis on transitions. It reduces V2 directional peaks and the Rifle left steady tail, retaining a smaller stable-support benefit over V1. V2 has lower typical stable sliding; V3 does not eliminate the Rifle left-to-backward regression versus V1.',
            'acceptance_limit':'Do not mark the directional-transition issue fully fixed: V3 remains above V1 on the same nine changing-velocity right-foot samples. No further candidate iteration is proposed.'}
    totals={group:{v:0.0 for v in variants} for group in ['settled_velocity','changing_velocity']}
    for style in ['Rifle','Unarmed']:
        for direction in ['backward','left']:
            for bone in ['足首D_L','足首D_R']:
                samples={v:{s['frame']:s for s in results[style]['ankle_support_estimates'][direction]['target_bones'][bone]['samples']} for v,results in variants.items()}
                common=set.intersection(*(set(s) for s in samples.values()))
                fs=frames[style]
                def settled(i):
                    return all(f['stimulus']==direction and math.dist(f['velocity_cm_s'],fs[i]['velocity_cm_s'])<0.001 for f in fs[i-1:i+2])
                masks={'settled_velocity':sorted(i for i in common if settled(i)),
                       'changing_velocity':sorted(i for i in common if not settled(i))}
                row={'style':style,'direction':direction,'bone':bone,'groups':{}}
                for group,indices in masks.items():
                    values={}
                    for version in variants:
                        speed=[samples[version][i]['horizontal_world_speed_cm_s'] for i in indices]
                        proxy=sum(samples[version][i]['horizontal_world_speed_cm_s']*(fs[i]['time_seconds']-fs[i-1]['time_seconds']) for i in indices)
                        values[version]={'speed_cm_s':stats(speed),'sampled_travel_proxy_cm':proxy}
                        totals[group][version]+=proxy
                    row['groups'][group]={'frames':indices,'values':values}
                result['rows'].append(row)
    result['sum_across_eight_feet_sampled_travel_proxy_cm']=totals
    target=OUT/'support-final-version-comparison.json'; target.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(target)


if __name__=='__main__': main()
