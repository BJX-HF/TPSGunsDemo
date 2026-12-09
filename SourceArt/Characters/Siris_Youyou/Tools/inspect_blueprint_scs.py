import unreal
from pathlib import Path
lines=[]
for path in ['/Game/Characters/Cosmetics/B_Manny','/Game/Characters/Cosmetics/B_Quinn','/Game/Characters/Cosmetics/B_TinplateUE4']:
 bp=unreal.load_object(None,path); lines.append(f'BP {path} {bp}')
 if not bp: continue
 for prop in ['simple_construction_script','function_graphs','ubergraph_pages','implemented_interfaces']:
  try:
   value=bp.get_editor_property(prop); lines.append(f'{prop}={value}')
   if prop=='simple_construction_script' and value:
    for sub in ['all_nodes','root_nodes','nodes']:
     try:
      v=value.get_editor_property(sub); lines.append(f' SCS.{sub}={v}')
      if isinstance(v,(list,tuple)):
       for node in v:
        lines.append(f'  NODE {node} DIR={[x for x in dir(node) if not x.startswith("_")]}')
        for n in ['component_template','variable_name','attach_to_name']:
         try: lines.append(f'   {n}={node.get_editor_property(n)}')
         except: pass
     except Exception as e: lines.append(f' SCS.{sub} ERR {e!r}')
  except Exception as e: lines.append(f'{prop} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\BlueprintSCSInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BLUEPRINT_SCS_INSPECTION_WRITTEN')
