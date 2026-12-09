"""Read-only source/candidate loop-height audit and local Hermite proposal.

Does not edit the support calibration, assets, or invoke Unreal/Blender.
UEAnim reader follows the pinned local UEFormat v10 deserializer.
"""
import io
import json
import struct
import math
import hashlib
from pathlib import Path
import calibrate_support_trajectories as geometry

PROJECT=Path(__file__).resolve().parents[4]
OUT=PROJECT/'Saved/SirisAnimationReview_20261209'
SOURCE=PROJECT/'Saved/SirisYouyouAnimation/SirisFreefinUEFormat/Base/Game/Content/Characters/Girl/girl013b/Anim/wp04a'
INPUTS={}


def read(path):
    data=path.read_bytes(); INPUTS[str(path)]=hashlib.sha256(data).hexdigest(); return data


def load(path): return json.loads(read(path).decode('utf-8-sig'))


class Reader:
    def __init__(self,data): self.stream=io.BytesIO(data)
    def unpack(self,fmt): return struct.unpack('<'+fmt,self.stream.read(struct.calcsize('<'+fmt)))
    def integer(self): return self.unpack('i')[0]
    def string(self): return self.stream.read(self.integer()).rstrip(b'\0').decode()


def read_original(path):
    ar=Reader(read(path)); assert ar.stream.read(8)==b'UEFORMAT'
    assert ar.string()=='UEANIM'; version=ar.unpack('B')[0]; assert version==10
    name=ar.string(); asset=ar.string(); assert not ar.unpack('?')[0]
    attrs={}
    for _ in range(ar.integer()):
        key=ar.string(); attrs[key]=Reader(ar.stream.read(ar.integer()))
    meta=attrs['METADATA']; frame_count,fps=meta.unpack('if')
    tracks={}; tr=attrs['TRACKS']
    for _ in range(tr.integer()):
        bone=tr.string(); values=[]
        for width in [3,4,3]:
            keys=[tr.unpack('i'+'f'*width) for _ in range(tr.integer())]
            values.append(keys)
        tracks[bone]=values
    skeleton=load(path.with_suffix('.uasset.'+name+'.skeleton.json'))['ReferenceSkeleton']
    infos=skeleton['FinalRefBoneInfo']
    # Every ancestor of these feet must have an exported full transform track.
    wanted=set()
    for name in ['Bip001-L-Foot','Bip001-R-Foot']:
        i=next(i for i,x in enumerate(infos) if x['Name']==name)
        while i>=0:
            wanted.add(infos[i]['Name']); i=infos[i]['ParentIndex']
    def key_value(keys,frame,quaternion=False):
        assert keys
        if len(keys)==1: return list(keys[0][1:])
        exact=next((k for k in keys if k[0]==frame),None)
        if exact: return list(exact[1:])
        a=max((k for k in keys if k[0]<frame),key=lambda k:k[0]); b=min((k for k in keys if k[0]>frame),key=lambda k:k[0])
        u=(frame-a[0])/(b[0]-a[0]); av,bv=list(a[1:]),list(b[1:])
        if quaternion and geometry.dot(av,bv)<0: bv=geometry.mul(bv,-1)
        value=geometry.add(geometry.mul(av,1-u),geometry.mul(bv,u))
        return geometry.unit(value) if quaternion else value
    def evaluated(frame):
        world={}
        for info in infos:
            n=info['Name']
            if n not in wanted: continue
            local=[key_value(keys,frame,i==1) for i,keys in enumerate(tracks[n])]
            world[n]=local if info['ParentIndex']<0 else geometry.compose(local,world[infos[info['ParentIndex']]['Name']])
        return {n:world[n][0][2]-world['root_01'][0][2] for n in ['Bip001-L-Foot','Bip001-R-Foot']}
    frames=[evaluated(frame) for frame in range(frame_count)]
    properties=load(path.with_suffix('.uasset.json'))[0]['Properties']
    duration=properties['SequenceLength']
    near={}; epsilon_seconds=1e-6; epsilon_frame=epsilon_seconds*(frame_count-1)/duration
    start,just_after,just_before,end=[evaluated(f) for f in [0,epsilon_frame,frame_count-1-epsilon_frame,frame_count-1]]
    for side in ['l','r']:
        n='Bip001-'+side.upper()+'-Foot'
        incoming=(end[n]-just_before[n])/epsilon_seconds; outgoing=(just_after[n]-start[n])/epsilon_seconds
        near[side]={'incoming_cm_s':incoming,'outgoing_cm_s':outgoing,'jump_cm_s':outgoing-incoming,
                    'method':'Raw exported local keys: linear translation/scale, shortest-path normalized quaternion linear interpolation, FK, 1us one-sided derivative at each own endpoint.'}
    return {'asset':asset,'version':version,'num_frames':frame_count,'metadata_fps':fps,
            'game_num_frames':properties['NumFrames'],'game_duration':duration,
            'correct_interval_fps':(frame_count-1)/duration,
            'raw_interpolant_endpoint_derivative':near,
            'tracks':{n:{label:{'count':len(keys),'first_frame':keys[0][0],'last_frame':keys[-1][0],
                'endpoint_max_component_delta':max(abs(a-b) for a,b in zip(keys[0][1:],keys[-1][1:]))}
                for label,keys in zip(['position','quaternion','scale'],tracks[n])} for n in wanted},
            'feet':{side:measure([f['Bip001-'+side.upper()+'-Foot'] for f in frames],duration) for side in ['l','r']}}


def measure(z,length):
    dt=length/(len(z)-1)
    incoming=(z[-1]-z[-2])/dt; outgoing=(z[1]-z[0])/dt
    incoming2=(3*z[-1]-4*z[-2]+z[-3])/(2*dt)
    outgoing2=(-3*z[0]+4*z[1]-z[2])/(2*dt)
    return {'sample_count':len(z),'dt_seconds':dt,'endpoint_delta_cm':z[-1]-z[0],
            'first_heights_cm':z[:4],'last_heights_cm':z[-4:],
            'incoming_secant_cm_s':incoming,'outgoing_secant_cm_s':outgoing,
            'secant_difference_cm_s':outgoing-incoming,
            'incoming_second_order_cm_s':incoming2,'outgoing_second_order_cm_s':outgoing2,
            'second_order_difference_cm_s':outgoing2-incoming2}


def hermite_proposal(z,length,half_width):
    # Periodic scalar linear interpolation is only an offline target model.
    points=[[v] for v in z[:-1]]; dt=length/(len(z)-1)
    def original(t): return geometry.interpolate(points,t/length)[0]
    h=half_width; p0,p1=original(-h),original(h)
    # Match the outer, untouched curve's one-sided slope at each boundary.
    epsilon=1e-6
    v0=(original(-h)-original(-h-epsilon))/epsilon
    v1=(original(h+epsilon)-original(h))/epsilon
    def changed(t):
        t=(t+length/2)%length-length/2
        if abs(t)>=h: return original(t)
        u=(t+h)/(2*h)
        return (2*u**3-3*u**2+1)*p0+(u**3-2*u**2+u)*(2*h)*v0+(-2*u**3+3*u**2)*p1+(u**3-u**2)*(2*h)*v1
    dense=[i*length/1200 for i in range(1200)]
    core=[t for t in dense if original(t)<=min(z)+0.75]
    return {'method':'One cubic Hermite bridge across [-half_width,+half_width], matching untouched outer positions and slopes; Z only, left swing foot only.',
            'half_width_seconds':h,'total_fraction_of_cycle':2*h/length,
            'start_height_cm':p0,'end_height_cm':p1,'start_velocity_cm_s':v0,'end_velocity_cm_s':v1,
            'maximum_height_change_cm':max(abs(changed(t)-original(t)) for t in dense),
            'original_seam_height_cm':original(0),'proposed_seam_height_cm':changed(0),
            'minimum_original_height_cm':min(original(t) for t in dense),
            'minimum_proposed_height_cm':min(changed(t) for t in dense),
            'low_support_sample_count':len(core),'maximum_low_support_change_cm':max(abs(changed(t)-original(t)) for t in core),
            'seam_velocity_jump_cm_s':abs((changed(epsilon)-changed(0))/epsilon-(changed(0)-changed(-epsilon))/epsilon),
            'at_120hz_seam_secant_difference_cm_s':abs((changed(1/120)-changed(0))*120-(changed(0)-changed(-1/120))*120),
            'requires':['Apply through leg IK keeping root/pelvis and ankle orientation.',
                        'Check full-pose reachability, knee velocity, compression and actual 120Hz loop seam.',
                        'Keep current V2 support correction and deployment independent.']}


def main():
    result={'scope':'Offline loop-height audit; no asset changes or visual inspection. Existing V2 support files untouched.',
            'clips':[],'input_sha256':INPUTS,
            'conclusion':'The left-foot Z slope mismatch is already present in original exported game keys, native Basis and old SF; it is not introduced by support calibration or removing a redundant endpoint. Exact original runtime interpolation/IK is not observed.',
            'recommendation':'Trial only the smallest Hermite bridge (half-width 1/60s) on the left swing foot. It changes 5% of the cycle and about 1.24/1.40cm of swing height, preserving all sampled low stance heights. Do not alter right-foot ground contact or extend across the whole cycle. Bake via two-bone IK and independently recheck reachability, knee motion and compressed 120Hz full-graph output before integration.',
            'alternative':'A phase-local inertial offset can dissipate the endpoint velocity difference over a short swing-only interval, but needs periodic fixed-point/loop reset handling and may overshoot; a deterministic local asset Hermite bridge is easier to verify while preserving Lyra architecture.',
            'limitations':['Finite differences do not prove exact derivative continuity of UE compressed interpolation.',
                           'Raw UEAnim keys independently decoded; original game runtime interpolation and IK unavailable.',
                           'Hermite target is a proposal only, not baked or validated in full poses.']}
    for suffix,label in [('b','Bwd'),('l','Left')]:
        basis=load(OUT/'BasisProbe'/('SB_girl013b_wp04a_shoot_run_'+suffix+'.json'))
        entry={'suffix':suffix,'original':read_original(SOURCE/('girl013b_wp04a_shoot_run_'+suffix+'.ueanim')),'comparisons':{}}
        for kind in ['native','manny']:
            a=basis[kind]; length=a['duration_seconds']; root=a['root_bone']
            for side in ['l','r']:
                bone='foot_'+side if kind=='manny' else 'Bip001-'+side.upper()+'-Foot'
                z=[f['bones'][bone]['component_position_cm'][2]-f['bones'][root]['component_position_cm'][2] for f in a['frames']]
                for stride in [1,2]: entry['comparisons'][kind+'_'+side+'_'+str(60//stride)+'hz']=measure(z[::stride],length)
                if kind=='manny' and side=='l':
                    entry['local_proposals']=[hermite_proposal(z,length,h) for h in [length/40,length/20,length/10]]
        for prefix in ['SF','MM']:
            data=load(OUT/(prefix+'_Rifle_Jog_'+label+'.json'))
            for side in ['l','r']:
                z=[f['component']['foot_'+side][0][2]-f['component']['root'][0][2] for f in data['frames']]
                entry['comparisons'][prefix+'_'+side]=measure(z,data['length'])
        result['clips'].append(entry)
    target=OUT/'loop-height-seam-analysis.json'; target.write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(target)


if __name__=='__main__': main()
