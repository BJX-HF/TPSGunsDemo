import unreal
from pathlib import Path

action_path = '/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0'
asset_path = '/ShooterCore/Experiences/B_ShooterGame_Perf'
action = unreal.load_object(None, action_path)
if not action:
    raise RuntimeError('B_ShooterGame_Perf AddComponents action not found')
entries = action.get_editor_property('ComponentList')
kept = []
removed = []
for entry in entries:
    component_class = entry.get_editor_property('ComponentClass')
    component_path = component_class.get_path_name() if component_class else ''
    if component_path.endswith('/B_PickRandomCharacter.B_PickRandomCharacter_C'):
        removed.append(component_path)
    else:
        kept.append(entry)
action.set_editor_property('ComponentList', kept)
unreal.EditorAssetLibrary.save_asset(asset_path)
check = unreal.load_object(None, action_path)
final_entries = check.get_editor_property('ComponentList') if check else []
lines = [f'REMOVED={removed}', f'REMAINING={len(final_entries)}']
for entry in final_entries:
    lines.append(f'REMAIN {entry.get_editor_property("ActorClass")} -> {entry.get_editor_property("ComponentClass")}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\RandomCharacterRemoval.txt').write_text('\n'.join(lines), encoding='utf-8')
print('RANDOM_CHARACTER_COMPONENT_REMOVED')
