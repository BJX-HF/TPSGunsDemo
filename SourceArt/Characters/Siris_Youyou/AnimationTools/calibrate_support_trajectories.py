"""Pure-Python, per-foot support calibration; no Unreal import or asset writes.

Build a model from dense BasisProbe Manny samples, then call apply_to_pose()
inside candidate baking before baking FK-derived IK helpers. Only backward/left
cycles are proposed by the CLI. A model preserves pelvis, root, ankle height,
ankle orientation and leg segment lengths; only low-support horizontal motion is
changed. This is ankle-kinematic evidence, not a sole/collision observation.
"""
import argparse
import copy
import hashlib
import json
import math
from pathlib import Path
import statistics


def add(a,b): return [x+y for x,y in zip(a,b)]
def sub(a,b): return [x-y for x,y in zip(a,b)]
def mul(a,s): return [x*s for x in a]
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def norm(a): return math.sqrt(dot(a,a))
def unit(a):
    length=norm(a)
    if length<1e-10: raise ValueError('Zero vector/quaternion')
    return mul(a,1/length)
def cross(a,b): return [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]]
def qmul(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return [w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z]
def qinv(q): return [-q[0],-q[1],-q[2],q[3]]
def rotate(q,v): return qmul(qmul(q,v+[0]),qinv(q))[:3]
def between(a,b):
    a,b=unit(a),unit(b); d=max(-1,min(1,dot(a,b)))
    if d>0.99999999: return [0,0,0,1]
    if d<-0.99999999:
        pivot=[1,0,0] if abs(a[0])<0.8 else [0,1,0]
        return unit(cross(a,pivot))+[0]
    return unit(cross(a,b)+[1+d])
def compose(local,parent):
    p,q,s=local; P,Q,S=parent
    return (add(P,rotate(Q,[p[i]*S[i] for i in range(3)])),unit(qmul(Q,q)),[s[i]*S[i] for i in range(3)])
def worlds(local,names,parents):
    out={}
    for name in names:
        out[name]=local[name] if parents[name]=='None' else compose(local[name],out[parents[name]])
    return out


def smoothstep(x):
    x=max(0,min(1,x)); return x*x*(3-2*x)


def cyclic_runs(mask):
    n=len(mask)
    if all(mask): raise ValueError('All-cycle support is not a walking/running contact')
    result=[]
    for i,value in enumerate(mask):
        if value and not mask[(i-1)%n]:
            run=[]; j=i
            while mask[j%n]:
                run.append(j); j+=1
            result.append(run)
    return result


def interpolate(points,phase):
    pos=(phase%1)*len(points); i=math.floor(pos); u=pos-i
    return add(mul(points[i%len(points)],1-u),mul(points[(i+1)%len(points)],u))


def build_model(manny,velocity):
    length=float(manny['duration_seconds']); frames=manny['frames'][:-1]
    count=len(frames); dt=length/count
    if count<20 or norm(velocity)<10 or abs(velocity[2])>1e-6:
        raise ValueError('Need at least 20 cyclic samples and planar locomotion velocity')
    result={'version':1,'source_asset':manny['asset'],'length':length,'velocity_cm_s':velocity,
            'core_height_band_cm':0.75,'core_vertical_speed_cm_s':30,
            'feather_seconds':2*dt,'maximum_correction_cm':12.0,'feet':{}}
    for side in ['l','r']:
        points=[sub(f['bones']['foot_'+side]['component_position_cm'],f['bones']['root']['component_position_cm']) for f in frames]
        speeds=[mul(sub(points[(i+1)%count],points[(i-1)%count]),1/(2*dt)) for i in range(count)]
        minimum=min(p[2] for p in points)
        mask=[p[2]<=minimum+result['core_height_band_cm'] and abs(v[2])<=result['core_vertical_speed_cm_s']
              and -dot(v,unit(velocity))>0.25*norm(velocity) for p,v in zip(points,speeds)]
        runs=cyclic_runs(mask)
        if not runs: raise ValueError('No low-support interval: '+side)
        run=max(runs,key=len)
        if len(run)<3: raise ValueError('Support interval too sparse: '+side)
        start,end=run[0]*dt,run[-1]*dt; center=(start+end)/2
        anchor=interpolate(points,center/length)
        result['feet'][side]={'core_start_seconds':start,'core_end_seconds':end,
            'center_seconds':center,'anchor_root_relative_cm':anchor,'minimum_ankle_height_cm':minimum,
            'support_sample_indices':[x%count for x in run],
            'before_core_world_velocity_cm_s':[add(speeds[x%count],velocity) for x in run]}
    return result


def target_position(model,side,time,root_relative_position):
    foot=model['feet'][side]; length=model['length']; center=foot['center_seconds']
    t=center+((time-center+length/2)%length-length/2)
    start,end=foot['core_start_seconds'],foot['core_end_seconds']; feather=model['feather_seconds']
    weight=min(smoothstep((t-(start-feather))/feather),smoothstep(((end+feather)-t)/feather))
    # Never hold a lifted foot: only full weight in measured near-ground core;
    # above the wider support envelope, fade the horizontal correction to zero.
    height=root_relative_position[2]-foot['minimum_ankle_height_cm']
    weight*=1-smoothstep((height-1.0)/3.0)
    desired=sub(foot['anchor_root_relative_cm'],mul(model['velocity_cm_s'],t-center))
    delta=[(desired[i]-root_relative_position[i])*weight if i<2 else 0.0 for i in range(3)]
    if norm(delta)>model['maximum_correction_cm']:
        raise ValueError('Foot correction exceeds explicit geometric guard')
    return add(root_relative_position,delta),{'weight':weight,'correction_cm':norm(delta),'time_unwrapped':t}


def solve_leg(local,names,parents,side,target):
    """Two-bone FK correction, keeping source bend plane and ankle orientation."""
    world=worlds(local,names,parents)
    thigh,calf,foot='thigh_'+side,'calf_'+side,'foot_'+side
    H,K,A=[world[n][0] for n in [thigh,calf,foot]]
    a,b=norm(sub(K,H)),norm(sub(A,K)); line=sub(target,H); distance=norm(line)
    if distance>=a+b-1e-4 or distance<=abs(a-b)+1e-4:
        # Do not stretch a leg or silently clamp and misreport a locked foot.
        raise ValueError('Support target outside reachable leg annulus: '+side)
    axis=unit(line)
    bend=sub(sub(K,H),mul(axis,dot(sub(K,H),axis)))
    if norm(bend)<1e-5:
        oldaxis=unit(sub(A,H)); bend=cross(cross(oldaxis,sub(K,H)),axis)
    if norm(bend)<1e-5:
        raise ValueError('Ambiguous leg bend plane: '+side)
    x=(a*a-b*b+distance*distance)/(2*distance)
    knee=add(add(H,mul(axis,x)),mul(unit(bend),math.sqrt(max(0,a*a-x*x))))
    thigh_world_q=unit(qmul(between(sub(K,H),sub(knee,H)),world[thigh][1]))
    calf_world_q=unit(qmul(between(sub(A,K),sub(target,knee)),world[calf][1]))
    foot_world_q=world[foot][1]
    for bone,desired_q,parent_q in [(thigh,thigh_world_q,world[parents[thigh]][1]),
                                     (calf,calf_world_q,thigh_world_q),(foot,foot_world_q,calf_world_q)]:
        p,_,s=local[bone]; local[bone]=(p,unit(qmul(qinv(parent_q),desired_q)),s)
    after=worlds(local,names,parents)
    residual=norm(sub(after[foot][0],target))
    if residual>0.001: raise ValueError('Two-bone IK residual exceeds 0.001cm')
    return {'residual_cm':residual,'segment_lengths_cm':[a,b],
            'foot_orientation_degrees':math.degrees(2*math.acos(min(1,abs(dot(foot_world_q,after[foot][1])))))}


def apply_to_pose(model,time,local,names,parents):
    """Mutates only thigh/calf/foot rotations; call before helper-track baking."""
    report={}
    for side in ['l','r']:
        world=worlds(local,names,parents); root=world['root'][0]
        original=sub(world['foot_'+side][0],root)
        desired,detail=target_position(model,side,time,original)
        if detail['correction_cm']>1e-8:
            detail.update(solve_leg(local,names,parents,side,add(root,desired)))
        report[side]=detail
    return report


def analyze(samples,velocity):
    model=build_model(samples,velocity); length=model['length']; frames=samples['frames'][:-1]
    count=len(frames); dt=length/count; evidence={}
    for side in ['l','r']:
        points=[sub(f['bones']['foot_'+side]['component_position_cm'],f['bones']['root']['component_position_cm']) for f in frames]
        corrected=[]; details=[]
        for i,p in enumerate(points):
            target,detail=target_position(model,side,i*dt,p); corrected.append(target); details.append(detail)
        # Check central support derivatives whose two neighbors also have full
        # correction weight, separating feathered contact edges from core.
        core=[i for i in range(count) if all(details[j%count]['weight']>0.999999 for j in [i-1,i,i+1])]
        before=[norm(add(mul(sub(points[(i+1)%count],points[(i-1)%count]),1/(2*dt)),velocity)[:2]) for i in core]
        after=[norm(add(mul(sub(corrected[(i+1)%count],corrected[(i-1)%count]),1/(2*dt)),velocity)[:2]) for i in core]
        evidence[side]={'core_derivative_sample_count':len(core),'before_planar_residual_cm_s':before,
            'after_planar_residual_cm_s':after,'before_median_cm_s':statistics.median(before) if before else None,
            'after_median_cm_s':statistics.median(after) if after else None,
            'maximum_horizontal_correction_cm':max(x['correction_cm'] for x in details),
            'maximum_height_change_cm':max(abs(a[2]-b[2]) for a,b in zip(points,corrected)),
            'swing_samples_unchanged':all(norm(sub(a,b))<1e-9 for a,b,x in zip(points,corrected,details) if x['weight']==0)}
    return model,evidence


def continuity_and_reachability(model,samples,reference):
    """Independent sampled geometry; does not assert UE compressed-curve C1."""
    frames=samples['frames'][:-1]; length=model['length']; eps=1e-6
    result={'method':'Periodic linear interpolation of 60Hz ankle samples; one-sided numerical derivatives at +/-1e-6s. Reachability uses sampled Basis pelvis plus same-skeleton local leg translations.',
            'limitations':['Linear interpolation is not the UE compressed animation interpolation.',
                           'Source swing/Z seam discontinuities remain outside this planar support correction.',
                           'Reachability margin must be rechecked on actual baked 120Hz poses.'], 'feet':{}}
    for side in ['l','r']:
        points=[sub(f['bones']['foot_'+side]['component_position_cm'],f['bones']['root']['component_position_cm']) for f in frames]
        def before(t): return interpolate(points,t/length)
        def after(t): return target_position(model,side,t,before(t))[0]
        def delta(t): return sub(after(t),before(t))
        def seam(fn):
            left=mul(sub(fn(0),fn(-eps)),1/eps); right=mul(sub(fn(eps),fn(0)),1/eps)
            jump=sub(right,left)
            return {'left_velocity_cm_s':left,'right_velocity_cm_s':right,
                    'jump_xy_cm_s':norm(jump[:2]),'jump_z_cm_s':abs(jump[2]),
                    'position_seam_cm':norm(sub(fn(0),fn(length)))}
        raw,corrected,change=seam(before),seam(after),seam(delta)
        foot=model['feet'][side]; feather=model['feather_seconds']
        edge_derivatives=[]
        for t in [foot['core_start_seconds']-feather,foot['core_end_seconds']+feather]:
            edge_derivatives.append({'time_seconds':t,
                'left_delta_velocity_cm_s':norm(mul(sub(delta(t),delta(t-eps)),1/eps)),
                'right_delta_velocity_cm_s':norm(mul(sub(delta(t+eps),delta(t)),1/eps))})
        ref=reference['frames'][0]['local']
        thigh_offset=ref['thigh_'+side][0]
        a,b=norm(ref['calf_'+side][0]),norm(ref['foot_'+side][0])
        outer=[]; inner=[]
        for i,frame in enumerate(frames):
            pelvis=frame['bones']['pelvis']; root=frame['bones']['root']['component_position_cm']
            hip=add(pelvis['component_position_cm'],rotate(pelvis['component_quaternion_xyzw'],thigh_offset))
            target=add(root,target_position(model,side,i*length/len(frames),points[i])[0])
            distance=norm(sub(target,hip)); outer.append(a+b-distance); inner.append(distance-abs(a-b))
        result['feet'][side]={'before_seam':raw,'after_seam':corrected,'correction_seam':change,
            'feather_outer_boundary_derivatives':edge_derivatives,
            'planar_seam_jump_not_increased':corrected['jump_xy_cm_s']<=raw['jump_xy_cm_s']+0.05,
            'reachability':{'sample_count':len(frames),'leg_segment_lengths_cm':[a,b],
                'minimum_extension_margin_cm':min(outer),'minimum_fold_margin_cm':min(inner),
                'all_sampled_targets_reachable':min(outer)>1e-4 and min(inner)>1e-4}}
    return result


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--project',type=Path,default=Path(__file__).resolve().parents[4]);args=parser.parse_args()
    out=args.project/'Saved/SirisAnimationReview_20261209'
    prep_path=args.project/'Saved/SirisYouyouAnimation/lyra-preparation-input.json'
    prep=json.loads(prep_path.read_text(encoding='utf-8'))
    result={'analysis_completed':False,'assets_modified':False,'visual_inspection_performed':False,
            'scope':'Candidate per-foot planar low-support calibration; requires actual compressed-pose IK and Lyra runtime verification.',
            'limitations':['Ankle samples are not sole contact observations.','Core residual is constrained by construction; independent full-graph and geometric checks are required.','Only measured low support is corrected; feathered edges deliberately retain partial original motion.'],
            'input_sha256':{},'clips':[],'errors':[]}
    result['input_sha256'][str(prep_path)]=hashlib.sha256(prep_path.read_bytes()).hexdigest()
    for suffix in ['b','l']:
        path=out/'BasisProbe'/('SB_girl013b_wp04a_shoot_run_'+suffix+'.json')
        result['input_sha256'][str(path)]=hashlib.sha256(path.read_bytes()).hexdigest()
        data=json.loads(path.read_text(encoding='utf-8'))['manny']
        entry=next(x for x in prep['clips'] if x['source'].endswith('shoot_run_'+suffix+'_Manny'))
        vx,vy,vz=entry['root_velocity_cm_s']; velocity=[-vy,vx,vz]
        model,evidence=analyze(data,velocity)
        ref_path=out/('SF_Rifle_Jog_'+('Bwd' if suffix=='b' else 'Left')+'.json')
        result['input_sha256'][str(ref_path)]=hashlib.sha256(ref_path.read_bytes()).hexdigest()
        independent=continuity_and_reachability(model,data,json.loads(ref_path.read_text(encoding='utf-8')))
        result['clips'].append({'source_asset':data['asset'],'suffix':suffix,'model':model,'sample_evidence':evidence,
                               'independent_sample_checks':independent})
        for side,checks in independent['feet'].items():
            if not checks['planar_seam_jump_not_increased'] or not checks['reachability']['all_sampled_targets_reachable']:
                result['errors'].append('Independent seam/reachability check failed '+suffix+side)
        for side,values in evidence.items():
            if values['core_derivative_sample_count']<2 or values['after_median_cm_s']>1e-5 or values['maximum_height_change_cm']>1e-8:
                result['errors'].append('Core calibration invariant failed '+suffix+side)
    # Independently exercise leg geometry on previously sampled real Manny
    # poses, rather than claiming that fitting the support line validates IK.
    names=['root','pelvis','thigh_l','calf_l','foot_l','thigh_r','calf_r','foot_r']
    parents={'root':'None','pelvis':'root','thigh_l':'pelvis','calf_l':'thigh_l','foot_l':'calf_l',
             'thigh_r':'pelvis','calf_r':'thigh_r','foot_r':'calf_r'}
    geometric={'checked':0,'unreachable_targets_rejected':0,'maximum_residual_cm':0.0,
               'maximum_foot_rotation_error_degrees':0.0,'root_pelvis_unchanged':True}
    for name in ['MM_Rifle_Jog_Bwd','MM_Rifle_Jog_Left']:
        path=out/(name+'.json'); result['input_sha256'][str(path)]=hashlib.sha256(path.read_bytes()).hexdigest()
        data=json.loads(path.read_text(encoding='utf-8'))
        for frame in data['frames'][::3]:
            for side in ['l','r']:
                local={n:copy.deepcopy(frame['local'][n]) for n in names}
                world=worlds(local,names,parents); desired=add(world['foot_'+side][0],[2,-1,0])
                protected={n:copy.deepcopy(local[n]) for n in ['root','pelvis']}
                try:
                    solved=solve_leg(local,names,parents,side,desired)
                except ValueError as exc:
                    if 'annulus' in str(exc):
                        geometric['unreachable_targets_rejected']+=1; continue
                    raise
                geometric['checked']+=1
                geometric['maximum_residual_cm']=max(geometric['maximum_residual_cm'],solved['residual_cm'])
                geometric['maximum_foot_rotation_error_degrees']=max(geometric['maximum_foot_rotation_error_degrees'],solved['foot_orientation_degrees'])
                geometric['root_pelvis_unchanged'] &= all(local[n]==protected[n] for n in protected)
    result['actual_pose_ik_geometric_check']=geometric
    if geometric['checked']<100 or not geometric['root_pelvis_unchanged'] or geometric['maximum_residual_cm']>0.001:
        result['errors'].append('Actual-pose IK geometry invariants failed')
    result['analysis_completed']=not result['errors']
    target=out/'support-trajectory-calibration.json'; target.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps({'analysis_completed':result['analysis_completed'],'errors':result['errors'],'output':str(target)}))
    if result['errors']: raise SystemExit(1)


if __name__=='__main__': main()
