import unreal
from pathlib import Path
o=unreal.load_object(None,'/ShooterCore/Experiences/LAS_ShooterGame_StandardComponents.LAS_ShooterGame_StandardComponents:GameFeatureAction_AddComponents_0')
lines=[f'OBJ {o}']
entries=o.get_editor_property('ComponentList') if o else []
for i,e in enumerate(entries):
 lines.append(f'ENTRY {i} ActorClass={e.get_editor_property("ActorClass")} ComponentClass={e.get_editor_property("ComponentClass")} Client={e.get_editor_property("bClientComponent")} Server={e.get_editor_property("bServerComponent")}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\StandardComponentsInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('STANDARD_COMPONENTS_INSPECTION_DONE')
