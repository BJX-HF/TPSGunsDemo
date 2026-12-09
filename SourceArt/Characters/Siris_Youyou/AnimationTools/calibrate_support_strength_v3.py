"""Bounded V3 wrapper: half V2 right-foot XY correction for Rifle b/l only.

No UE import or asset writes. Existing V2 model/report remain immutable.
"""
import hashlib
import importlib.util
import json
import copy
import math
from pathlib import Path

HERE=Path(__file__).resolve().parent
CONFIG_PATH=HERE/'support_strength_v3.json'
CONFIG=json.loads(CONFIG_PATH.read_text(encoding='utf-8'))
spec=importlib.util.spec_from_file_location('frozen_support_calibration_v2',HERE/'calibrate_support_trajectories.py')
V2=importlib.util.module_from_spec(spec); spec.loader.exec_module(V2)


def strength_for(model,style,side):
    source=model['source_asset'].split('.')[-1] if '.' in model['source_asset'] else model['source_asset'].rsplit('/',1)[-1]
    applies=style==CONFIG['style'] and side==CONFIG['side'] and any(source.endswith(s) for s in CONFIG['source_suffixes'])
    return CONFIG['planar_correction_strength'] if applies else CONFIG['default_strength']


def target_position(model,side,time,original,style):
    full,detail=V2.target_position(model,side,time,original)
    strength=strength_for(model,style,side)
    desired=full if strength==1 else V2.add(original,V2.mul(V2.sub(full,original),strength))
    detail={**detail,'v2_correction_cm':detail['correction_cm'],'strength':strength,
            'effective_weight':detail['weight']*strength,
            'correction_cm':V2.norm(V2.sub(desired,original))}
    return desired,detail


def precise_between(a,b):
    """Retain tiny rotations: 1e-8 dot tolerance can hide ~0.006cm at 43cm."""
    a,b=V2.unit(a),V2.unit(b); d=max(-1,min(1,V2.dot(a,b))); axis=V2.cross(a,b)
    if d<0 and V2.norm(axis)<1e-12:
        pivot=[1,0,0] if abs(a[0])<0.8 else [0,1,0]
        return V2.unit(V2.cross(a,pivot))+[0]
    # atan2 also avoids loss of precision for almost antiparallel vectors.
    sine=V2.norm(axis)
    if sine==0: return [0,0,0,1]
    half=0.5*math.atan2(sine,d)
    return V2.mul(axis,math.sin(half)/sine)+[math.cos(half)]


def solve_leg_precise(local,names,parents,side,target):
    """V2 geometry and 0.001cm guard, replacing only tiny-angle quaternion fit."""
    world=V2.worlds(local,names,parents)
    thigh,calf,foot='thigh_'+side,'calf_'+side,'foot_'+side
    H,K,A=[world[n][0] for n in [thigh,calf,foot]]
    a,b=V2.norm(V2.sub(K,H)),V2.norm(V2.sub(A,K)); line=V2.sub(target,H); distance=V2.norm(line)
    if distance>=a+b-1e-4 or distance<=abs(a-b)+1e-4:
        raise ValueError('Support target outside reachable leg annulus: '+side)
    axis=V2.unit(line); bend=V2.sub(V2.sub(K,H),V2.mul(axis,V2.dot(V2.sub(K,H),axis)))
    if V2.norm(bend)<1e-5:
        oldaxis=V2.unit(V2.sub(A,H)); bend=V2.cross(V2.cross(oldaxis,V2.sub(K,H)),axis)
    if V2.norm(bend)<1e-5: raise ValueError('Ambiguous leg bend plane: '+side)
    x=(a*a-b*b+distance*distance)/(2*distance)
    knee=V2.add(V2.add(H,V2.mul(axis,x)),V2.mul(V2.unit(bend),math.sqrt(max(0,a*a-x*x))))
    thigh_q=V2.unit(V2.qmul(precise_between(V2.sub(K,H),V2.sub(knee,H)),world[thigh][1]))
    calf_q=V2.unit(V2.qmul(precise_between(V2.sub(A,K),V2.sub(target,knee)),world[calf][1]))
    foot_q=world[foot][1]
    for bone,desired_q,parent_q in [(thigh,thigh_q,world[parents[thigh]][1]),(calf,calf_q,thigh_q),(foot,foot_q,calf_q)]:
        p,_,s=local[bone]; local[bone]=(p,V2.unit(V2.qmul(V2.qinv(parent_q),desired_q)),s)
    after=V2.worlds(local,names,parents); residual=V2.norm(V2.sub(after[foot][0],target))
    if residual>0.001: raise ValueError('Two-bone IK residual exceeds 0.001cm: '+str(residual))
    return {'residual_cm':residual,'segment_lengths_cm':[a,b],
            'foot_orientation_degrees':math.degrees(2*math.acos(min(1,abs(V2.dot(foot_q,after[foot][1]))))),
            'solver':'v3_precise_small_rotation'}


def apply_to_pose(model,time,local,names,parents,style):
    if not any(strength_for(model,style,side)!=1 for side in ['l','r']):
        return V2.apply_to_pose(model,time,local,names,parents)
    report={}
    for side in ['l','r']:
        world=V2.worlds(local,names,parents); root=world['root'][0]
        original=V2.sub(world['foot_'+side][0],root)
        desired,detail=target_position(model,side,time,original,style)
        if detail['correction_cm']>1e-8:
            target=V2.add(root,desired)
            solver=V2.solve_leg if detail['strength']==1 else solve_leg_precise
            try:
                detail.update(solver(local,names,parents,side,target))
            except ValueError as exc:
                context={'source':model['source_asset'],'time_seconds':time,'style':style,'side':side,
                         'target_component_cm':target,'original_component_cm':world['foot_'+side][0],
                         'strength':detail['strength'],'correction_cm':detail['correction_cm']}
                raise ValueError(str(exc)+'; V3 context='+json.dumps(context)) from exc
        report[side]=detail
    return report


def main():
    project=HERE.parents[3]; out=project/'Saved/SirisAnimationReview_20261209'
    paths=[CONFIG_PATH,HERE/'calibrate_support_trajectories.py',out/'support-trajectory-calibration.json']
    report={'version':3,'config':CONFIG,'visual_inspection_performed':False,'assets_modified':False,
            'limitations':['Reachability uses measured Basis pelvis and same-skeleton local leg offsets, not newly compressed V3 poses.',
                           'V3 right-foot solver preserves V2 geometry/guards but retains tiny rotations; actual V3 baked geometry and graph traces require separate UE verification.'],
            'clips':[],'errors':[],'input_sha256':{}}
    calibration=json.loads(paths[-1].read_text(encoding='utf-8'))
    for clip in calibration['clips']:
        suffix=clip['suffix']; model=clip['model']; length=model['length']
        basis_path=out/'BasisProbe'/('SB_girl013b_wp04a_shoot_run_'+suffix+'.json')
        ref_path=out/('SF_Rifle_Jog_'+('Bwd' if suffix=='b' else 'Left')+'.json')
        paths.extend([basis_path,ref_path]); basis=json.loads(basis_path.read_text(encoding='utf-8'))['manny']
        ref=json.loads(ref_path.read_text(encoding='utf-8'))['frames'][0]['local']
        entry={'suffix':suffix,'checks':[]}
        frames=basis['frames'][:-1]
        for style in ['Rifle','Unarmed']:
            for side in ['l','r']:
                extension=[]; fold=[]; changes=[]; z_changes=[]; deltas=[]
                a,b=V2.norm(ref['calf_'+side][0]),V2.norm(ref['foot_'+side][0])
                for i,f in enumerate(frames):
                    root=f['bones']['root']['component_position_cm']; bone=f['bones']['foot_'+side]
                    original=V2.sub(bone['component_position_cm'],root)
                    full,_=V2.target_position(model,side,i*length/len(frames),original)
                    target,detail=target_position(model,side,i*length/len(frames),original,style)
                    expected=V2.add(original,V2.mul(V2.sub(full,original),strength_for(model,style,side)))
                    changes.append(V2.norm(V2.sub(target,original))); z_changes.append(abs(target[2]-original[2]))
                    deltas.append(V2.norm(V2.sub(target,expected)))
                    pelvis=f['bones']['pelvis']; hip=V2.add(pelvis['component_position_cm'],V2.rotate(pelvis['component_quaternion_xyzw'],ref['thigh_'+side][0]))
                    distance=V2.norm(V2.sub(V2.add(root,target),hip)); extension.append(a+b-distance); fold.append(distance-abs(a-b))
                check={'style':style,'side':side,'strength':strength_for(model,style,side),'sample_count':len(frames),
                       'maximum_correction_cm':max(changes),'maximum_height_change_cm':max(z_changes),
                       'maximum_strength_contract_error_cm':max(deltas),'minimum_extension_margin_cm':min(extension),
                       'minimum_fold_margin_cm':min(fold),'all_targets_reachable':min(extension)>1e-4 and min(fold)>1e-4}
                entry['checks'].append(check)
                if not check['all_targets_reachable'] or max(z_changes)>1e-9 or max(deltas)>1e-9:
                    report['errors'].append([suffix,style,side])
        report['clips'].append(entry)
    # Regression reproducer on real sampled Manny poses with sub-centimeter
    # reachable targets. Old dot-threshold elision fails; precise fit must pass
    # with the original residual threshold and protected root/pelvis values.
    names=['root','pelvis','thigh_r','calf_r','foot_r']
    parents={'root':'None','pelvis':'root','thigh_r':'pelvis','calf_r':'thigh_r','foot_r':'calf_r'}
    regression={'checked':0,'old_residual_failures':0,'maximum_new_residual_cm':0,
                'root_pelvis_unchanged':True,'first_reproducer':None}
    for filename in ['MM_Rifle_Jog_Bwd.json','MM_Rifle_Jog_Left.json']:
        path=out/filename; paths.append(path)
        frames=json.loads(path.read_text(encoding='utf-8'))['frames']
        for frame_index,frame in enumerate(frames[::3]):
            for amount in [0.0001,0.0005,0.001,0.005,0.01,0.1,0.5]:
                initial={n:copy.deepcopy(frame['local'][n]) for n in names}
                original=V2.worlds(initial,names,parents)['foot_r'][0]
                target=V2.add(original,[amount,-amount/2,0]); old=copy.deepcopy(initial)
                try: V2.solve_leg(old,names,parents,'r',target)
                except ValueError as exc:
                    if 'residual' not in str(exc): raise
                    regression['old_residual_failures']+=1
                    if regression['first_reproducer'] is None:
                        regression['first_reproducer']={'sample_file':filename,'frame_index':frame_index*3,
                            'time_seconds':frame['time'],'target_delta_cm':[amount,-amount/2,0],
                            'old_residual_cm':V2.norm(V2.sub(V2.worlds(old,names,parents)['foot_r'][0],target))}
                new=copy.deepcopy(initial); detail=solve_leg_precise(new,names,parents,'r',target)
                regression['checked']+=1
                regression['maximum_new_residual_cm']=max(regression['maximum_new_residual_cm'],detail['residual_cm'])
                regression['root_pelvis_unchanged'] &= all(new[n]==initial[n] for n in ['root','pelvis'])
    report['small_rotation_regression']=regression
    if regression['old_residual_failures']==0 or not regression['root_pelvis_unchanged'] or regression['maximum_new_residual_cm']>0.001:
        report['errors'].append('Small-rotation regression check failed')
    report['input_sha256']={str(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
    report['analysis_completed']=not report['errors']
    target=out/'support-strength-v3-validation.json'; target.write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(json.dumps({'analysis_completed':report['analysis_completed'],'errors':report['errors'],'output':str(target)}))
    if report['errors']: raise SystemExit(1)


if __name__=='__main__': main()
