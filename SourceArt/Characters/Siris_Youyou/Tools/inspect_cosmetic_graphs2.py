import unreal
from pathlib import Path
lines=[]
all_k2=[]
for cls in [getattr(unreal,n,None) for n in ['K2Node','K2Node_CallFunction','K2Node_Event','K2Node_ComponentBoundEvent']]:
 if cls:
  try: all_k2 += unreal.get_objects_of_class(cls, True)
  except: pass
for path in ['/Game/Characters/Cosmetics/B_CharacterSelection','/Game/Characters/Cosmetics/B_MannequinPawnCosmetics','/Game/Characters/Cosmetics/B_Manny']:
 bp=unreal.load_object(None,path); lines.append(f'BP {path} {bp}')
 if not bp: continue
 for graph in unreal.BlueprintEditorLibrary.list_graphs(bp):
  lines.append(f'GRAPH {graph.get_name()}')
  for obj in all_k2:
   try:
    if obj.get_outer()==graph:
     try: title=unreal.BlueprintEditorLibrary.get_node_title(obj)
     except: title='?'
     lines.append(f' NODE {obj.get_class().get_name()} {title} {obj.get_name()}')
     try:
      for pin in obj.pins:
       if pin.direction==unreal.EEdGraphPinDirection.EGPD_Input: lines.append(f'  PIN {pin.pin_name}={pin.default_value!r}')
     except: pass
   except: pass
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CosmeticGraphInspection2.txt').write_text('\n'.join(lines),encoding='utf-8')
print('COSMETIC_GRAPH2_WRITTEN',len(all_k2))
