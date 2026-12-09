import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SpawnAndWeaponInspection.txt')
lines=[]
def p(x): lines.append(str(x))
def prop(obj,name):
    try:
        v=obj.get_editor_property(name); p(f'  {name}={v}'); return v
    except Exception as e: p(f'  {name}=ERROR {e!r}'); return None

ws=unreal.load_object(None,'/ShooterCore/Maps/L_ShooterPerf.L_ShooterPerf:PersistentLevel.LyraWorldSettings')
p(f'WORLD_SETTINGS {ws}')
if ws:
    prop(ws,'default_gameplay_experience'); prop(ws,'force_standalone_net_mode')

for path in ['/ShooterCore/Experiences/B_ShooterGame_Perf','/ShooterCore/Experiences/B_ShooterGame_Elimination','/ShooterCore/Experiences/B_LyraShooterGame_ControlPoints','/ShooterCore/Game/HeroData_ShooterGame','/Game/Characters/Heroes/EmptyPawnData/DefaultPawnData_EmptyPawn']:
    o=unreal.load_object(None,path); p(f'OBJ {path} {o} class={o.get_class().get_name() if o else None}')
    if o and o.get_class().get_name()=='LyraExperienceDefinition':
        prop(o,'default_pawn_data'); prop(o,'game_features_to_enable'); prop(o,'action_sets')
    if o and o.get_class().get_name()=='LyraPawnData': prop(o,'pawn_class'); prop(o,'input_config'); prop(o,'default_camera_mode')

for path in ['/ShooterCore/Weapons/B_WeaponInstance_Base','/ShooterCore/Weapons/Rifle/B_WeaponInstance_Rifle','/ShooterCore/Weapons/Rifle/B_WeaponInstance_ak47','/ShooterCore/Weapons/Pistol/B_WeaponInstance_Pistol']:
    bp=unreal.load_object(None,path); p(f'WEAPON {path} {bp} class={bp.get_class().get_name() if bp else None}')
    if not bp: continue
    try:
        graphs=bp.get_editor_property('function_graphs'); p(f'FUNCTION_GRAPHS count={len(graphs)}')
        for g in graphs:
            p(f' GRAPH {g.get_name()}')
            for n in g.get_nodes():
                try: title=n.get_node_title(unreal.NodeTitleType.FULL_TITLE)
                except: title='?'
                p(f'  NODE {n.get_name()} class={n.get_class().get_name()} title={title}')
    except Exception as e:p(f'GRAPH_ERROR {e!r}')

out.write_text('\n'.join(lines),encoding='utf-8'); print('SPAWN_WEAPON_INSPECTION_WRITTEN')
