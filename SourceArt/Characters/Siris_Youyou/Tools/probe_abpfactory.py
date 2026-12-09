import unreal
f=unreal.AnimBlueprintFactory()
print([x for x in dir(f) if not x.startswith('_')])
for p in ['target_skeleton','parent_class','preview_skeletal_mesh']:
 try: print(p,f.get_editor_property(p))
 except Exception as e: print(p,e)
