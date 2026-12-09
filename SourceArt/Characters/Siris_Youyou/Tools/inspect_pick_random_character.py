import unreal
from pathlib import Path
path='/Game/Characters/Cosmetics/B_PickRandomCharacter'
bp=unreal.load_object(None,path); lines=[f'BP {bp}', 'PARENT '+str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp))]
cdo=unreal.get_default_object(bp.generated_class()); lines.append(f'CDO {cdo} CLASS={cdo.get_class().get_name()}'); lines.append('DIR '+str([x for x in dir(cdo) if not x.startswith('_')]))
for n in ['character_parts','parts','available_parts','character_part','part_class','character_selection','random_character','selected_character','manny_class','quinn_class']:
 try: lines.append(f'{n}={cdo.get_editor_property(n)}')
 except Exception as e: lines.append(f'{n} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\PickRandomCharacterInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('PICK_RANDOM_CHARACTER_INSPECTION_DONE')
