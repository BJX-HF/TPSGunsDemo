import unreal
from pathlib import Path

out = Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SpawnAndErrorsInspection.txt')
lines=[]
def p(s): lines.append(str(s))

def inspect_obj(path, props=True):
    o=unreal.load_object(None,path)
    p(f'OBJ {path} -> {o} class={o.get_class().get_name() if o else None}')
    if o and props:
        try:
            for n in o.get_editor_property_names():
                try:
                    v=o.get_editor_property(n)
                    if v is not None and str(v) not in ('None',''):
                        p(f'  {n} = {v}')
                except Exception as e: p(f'  {n} ERROR {e!r}')
        except Exception as e: p(f'  PROP_NAMES_ERROR {e!r}')
    return o

for path in [
    '/ShooterCore/Maps/L_ShooterPerf',
    '/Game/B_LyraGameMode',
    '/Game/System/Experiences/B_LyraDefaultExperience',
    '/ShooterCore/Game/HeroData_ShooterGame',
    '/Game/Characters/Heroes/EmptyPawnData/DefaultPawnData_EmptyPawn',
    '/ShooterCore/Game/B_Hero_ShooterMannequin',
    '/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou',
    '/ShooterCore/Game/Weapons/B_WeaponInstance_Base',
]: inspect_obj(path)

world=unreal.load_object(None,'/ShooterCore/Maps/L_ShooterPerf')
if world:
    try:
        ws=world.get_world_settings()
        p(f'WORLD_SETTINGS {ws}')
        for n in ws.get_editor_property_names():
            try:
                v=ws.get_editor_property(n)
                if v is not None and str(v) not in ('None',''):
                    p(f'  WS.{n} = {v}')
            except Exception as e: p(f'  WS.{n} ERROR {e!r}')
    except Exception as e:p(f'WORLD_SETTINGS_ERROR {e!r}')

bp=unreal.load_object(None,'/ShooterCore/Game/Weapons/B_WeaponInstance_Base')
if bp:
    try:
        p('WEAPON_GRAPHS')
        for g in bp.get_editor_property('function_graphs'):
            p(f' GRAPH {g.get_name()} nodes={len(g.get_nodes())}')
            for n in g.get_nodes():
                p(f'  NODE {n.get_name()} class={n.get_class().get_name()} title={n.get_node_title(unreal.NodeTitleType.FULL_TITLE)}')
    except Exception as e:p(f'WEAPON_GRAPH_ERROR {e!r}')

out.write_text('\n'.join(lines),encoding='utf-8')
print('INSPECTION_WRITTEN',str(out))
