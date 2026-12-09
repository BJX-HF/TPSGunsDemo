import unreal
from pathlib import Path

paths = [
    '/Game/Characters/Cosmetics/B_MannequinPawnCosmetics',
    '/Game/Characters/Cosmetics/B_Manny',
    '/Game/Characters/Cosmetics/B_TinplateUE4',
    '/Game/Characters/Cosmetics/B_Quinn',
    '/Game/Characters/Cosmetics/B_CharacterSelection',
]
lines=[]
for path in paths:
    bp=unreal.load_object(None,path)
    lines.append(f'BP {path} {bp}')
    if not bp: continue
    try: lines.append('PARENT '+str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp)))
    except: pass
    try:
        for g in bp.get_editor_property('function_graphs'):
            lines.append(f'GRAPH {g.get_name()}')
            for n in g.get_nodes():
                try: title=n.get_node_title(unreal.NodeTitleType.FULL_TITLE)
                except: title='?'
                lines.append(f' NODE {n.get_class().get_name()} {title} {n.get_name()}')
    except Exception as exc: lines.append(f'GRAPH_ERR {exc!r}')
    try:
        cdo=unreal.get_default_object(bp.generated_class())
        for comp in cdo.get_components_by_class(unreal.ActorComponent):
            lines.append(f'COMP {comp.get_name()} CLASS={comp.get_class().get_name()}')
            for prop in ['body_meshes','forced_physics_asset','character_part','part_class','skeletal_mesh','anim_class','mesh']:
                try:
                    v=comp.get_editor_property(prop)
                    if v is not None and str(v) not in ('None','', '[]'): lines.append(f'  {prop}={v}')
                except: pass
    except Exception as exc: lines.append(f'CDO_ERR {exc!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CosmeticBlueprintInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('COSMETIC_BLUEPRINT_INSPECTION_WRITTEN')
