"""Sample six original poses in an authorized, disposable PIE session.

Temporarily replaces only the spawned player's animation instance and restores
the original class when complete. Restart PIE afterward to reinitialize Lyra's
linked weapon layers. Never changes animation assets or the pawn Blueprint.
"""
import unreal,json
from pathlib import Path
world=unreal.EditorLevelLibrary.get_game_world()
pawn=unreal.GameplayStatics.get_player_pawn(world,0)
source=pawn.get_component_by_class(unreal.SkeletalMeshComponent)
part=next(a for a in unreal.GameplayStatics.get_all_actors_of_class(world,unreal.Actor) if 'B_Siris_CharacterPart_C' in a.get_name())
target=part.get_component_by_class(unreal.SkeletalMeshComponent)
driver=source.get_editor_property('anim_class')
weapon_driver=next(m for m in pawn.get_components_by_class(unreal.SkeletalMeshComponent) if m.get_name()=='CosmeticWeaponDriver')
tests=['Rifle/MM_Rifle_Idle_Hipfire','Rifle/MM_Rifle_Idle_ADS','Rifle/MM_Rifle_Jog_Fwd','Rifle/MM_Rifle_Jog_Left','Rifle/MM_Rifle_Crouch_Idle','Rifle/MM_Rifle_Jump_Start']
sequences=[]
for name in tests:
    seq=unreal.load_asset('/Game/Characters/Heroes/Mannequin/Animations/Locomotion/'+name)
    if seq: sequences.append((name,seq))
state={'phase':-1,'time':0,'samples':[],'settle':0}
def tick_siris_contacts(dt):
    try:
        state['time']+=dt
        if state['phase']<0 or state['time']>=1.2:
            state['phase']+=1; state['time']=0; state['settle']=0
            if state['phase']>=len(sequences):
                source.set_anim_instance_class(driver)
                unreal.unregister_slate_post_tick_callback(siris_contact_handle)
                Path(unreal.Paths.project_saved_dir(),'SirisMotionContacts.json').write_text(json.dumps(state['samples'],ensure_ascii=False,indent=2),encoding='utf-8')
                print('SIRIS_CONTACT_SAMPLING_COMPLETE',len(state['samples']))
                return
            source.play_animation(sequences[state['phase']][1],True)
        state['settle']+=1
        if state['settle']<5: return
        row={'animation':sequences[state['phase']][0],'time':state['time']}
        for t,s in [('手首_L','hand_l'),('手首_R','hand_r'),('足首D_L','foot_l'),('足首D_R','foot_r')]:
            delta=target.get_socket_location(t)-(source if '足' in t else weapon_driver).get_socket_location(s)
            if '足' in t: delta.z-=7.322
            row[t]=delta.length()
        for suffix in ['L','R']:
            ankle=target.get_socket_location('足首D_'+suffix)
            toe=target.get_socket_location('足先EX_'+suffix)
            row['toe_length_'+suffix]=(toe-ankle).length()
        state['samples'].append(row)
    except Exception:
        source.set_anim_instance_class(driver)
        unreal.unregister_slate_post_tick_callback(siris_contact_handle)
        raise
siris_contact_handle=unreal.register_slate_post_tick_callback(tick_siris_contacts)
print('SIRIS_SAMPLING_STARTED',len(sequences))
