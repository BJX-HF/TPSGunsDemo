"""Choose a stable authored L-R-L upper-body period, without modifying assets.

The previous adapter always selected the first L-R-L period. A locomotion clip
may contain several genuine strides with different shoulder/wrist drift. This
module scores each full same-foot period using root-relative upper poses and
endpoint angular velocities. It never mixes left/right semantics or substitutes
a stationary pose. The returned interval is consumed by the existing adapter.

`select_cycle(markers, length, sample)` is engine-independent. `sample(t)` must
return {'component': {bone: (position, quaternion_xyzw, scale)}}. A UE caller may
provide its own pose sampler; the CLI uses the independently captured 60Hz MM
pose files and records the interpolation limitation.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path

BONES = {'spine_05': 1.0, 'head': 0.5, 'hand_l': 2.0, 'hand_r': 2.0}


def unit(q):
    norm = math.sqrt(sum(x*x for x in q))
    if norm < 1e-12:
        raise ValueError('Degenerate quaternion')
    return [x/norm for x in q]


def mul(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return [w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z]


def inverse(q):
    x,y,z,w=unit(q)
    return [-x,-y,-z,w]


def angle(a,b):
    a,b=unit(a),unit(b)
    return math.degrees(2*math.acos(min(1.0,abs(sum(x*y for x,y in zip(a,b))))))


def slerp(a,b,t):
    a,b=unit(a),unit(b)
    dot=sum(x*y for x,y in zip(a,b))
    if dot<0:
        b=[-x for x in b]; dot=-dot
    if dot>.9995:
        return unit([x+(y-x)*t for x,y in zip(a,b)])
    omega=math.acos(min(1,dot))
    return [(x*math.sin((1-t)*omega)+y*math.sin(t*omega))/math.sin(omega) for x,y in zip(a,b)]


def angular_velocity(a,b,dt):
    # World-space shortest rotation vector, degrees/second.
    q=unit(mul(b,inverse(a)))
    if q[3]<0:
        q=[-x for x in q]
    v=math.sqrt(sum(x*x for x in q[:3]))
    if v<1e-10:
        return [0,0,0]
    scale=math.degrees(2*math.atan2(v,q[3]))/(v*dt)
    return [x*scale for x in q[:3]]


def root_relative(frame,bone):
    component=frame['component']
    q=mul(inverse(component['root'][1]),component[bone][1])
    # All MM sources in this test have identity root rotation. Positions are
    # compared after translation removal; only quaternion metrics choose a cycle.
    p=[component[bone][0][i]-component['root'][0][i] for i in range(3)]
    return p,q


def select_cycle(markers,length,sample):
    markers=sorted(markers,key=lambda x:x['time'])
    left=[x['time'] for x in markers if x['name']=='L']
    if not left:
        raise ValueError('Missing L markers')
    candidates=[]
    h=min(1/120,length/200)
    for i,start in enumerate(left):
        end=left[i+1] if i+1<len(left) else left[0]+length
        rights=[x['time']+(length if x['time']<=start else 0) for x in markers if x['name']=='R']
        rights=[t for t in rights if start<t<end]
        if len(rights)!=1:
            continue
        first,last=sample(start%length),sample(end%length)
        first_next,last_prev=sample((start+h)%length),sample((end-h)%length)
        data={}; weighted=0; total_weight=0
        for bone,weight in BONES.items():
            pa,qa=root_relative(first,bone);pb,qb=root_relative(last,bone)
            _,qan=root_relative(first_next,bone);_,qbp=root_relative(last_prev,bone)
            drift=angle(qa,qb)
            dv=math.dist(angular_velocity(qa,qan,h),angular_velocity(qbp,qb,h))
            data[bone]={'endpoint_rotation_degrees':drift,'endpoint_position_cm':math.dist(pa,pb),
                        'endpoint_angular_velocity_mismatch_degrees_s':dv}
            # 50ms of angular-velocity mismatch is a small, explicit tangent
            # penalty. Position is diagnostic because a native pelvis replaces
            # this template pelvis and preserving weapon grip is checked later.
            weighted+=weight*(drift+.05*dv);total_weight+=weight
        candidates.append({'interval':[start,rights[0],end],'score':weighted/total_weight,'bones':data})
    if not candidates:
        raise ValueError('No complete authored L-R-L interval')
    best=min(candidates,key=lambda x:x['score'])
    return {'selected_interval':best['interval'],'selected_score':best['score'],
            'first_period_score':candidates[0]['score'],'candidate_periods':candidates,
            'selection':'Minimum weighted upper endpoint rotation plus 0.05s angular-velocity mismatch; no asset mutations.'}


def sample_frames(data):
    frames=data['frames']; length=float(data['length'])
    def sample(t):
        t=max(0,min(length,t))
        pos=t/length*(len(frames)-1);i=min(int(pos),len(frames)-2);u=pos-i
        a,b=frames[i]['component'],frames[i+1]['component']
        return {'component':{n:([a[n][0][j]+(b[n][0][j]-a[n][0][j])*u for j in range(3)],
            slerp(a[n][1],b[n][1],u),[a[n][2][j]+(b[n][2][j]-a[n][2][j])*u for j in range(3)]) for n in a}}
    return sample


def main():
    root=Path(__file__).resolve().parents[4]
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',type=Path,default=root/'Saved/SirisAnimationReview_20261209/upper-cycle-selection.json')
    args=parser.parse_args()
    contracts_path=root/'Saved/SirisYouyouAnimation/lyra-animation-contracts.json'
    contracts=json.loads(contracts_path.read_text(encoding='utf-8'))['contracts']
    hashes={str(contracts_path):hashlib.sha256(contracts_path.read_bytes()).hexdigest()}
    records=[]
    for style in ['Rifle','Unarmed']:
        for direction in ['Fwd','Bwd','Left','Right']:
            name='MM_'+style+'_Jog_'+direction
            path=root/'Saved/SirisAnimationReview_20261209'/ (name+'.json')
            data=json.loads(path.read_text(encoding='utf-8'))
            contract=next(v for k,v in contracts.items() if k.endswith('/'+name+'.'+name))
            markers=[{'name':x['name'],'time':x['time_seconds']} for x in contract['sync_marker_events']]
            record=select_cycle(markers,float(data['length']),sample_frames(data))
            record.update({'template':data['asset'],'candidate':'SF_'+style+'_Jog_'+direction})
            records.append(record);hashes[str(path)]=hashlib.sha256(path.read_bytes()).hexdigest()
    result={'analysis_completed':True,'assets_modified':False,'visual_inspection_performed':False,
        'scope':'Upper period selection candidate; not a runtime fix or stop-phase sweep acceptance.',
        'limitations':['60Hz source poses interpolated; UE preparation should confirm selected interval with exact sampling.',
                       'Minimum endpoint drift is a hypothesis for reducing Cycle-to-Stop mismatch; requires same-stimulus multiple-phase runtime comparison.',
                       'Does not alter Lyra transition duration, state machine, Distance curve or weapon grip.'],
        'records':records,'input_sha256':hashes}
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    for r in records:
        print(r['candidate'],r['selected_interval'],'first',round(r['first_period_score'],2),'selected',round(r['selected_score'],2))


if __name__=='__main__':
    main()
