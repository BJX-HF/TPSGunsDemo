import unreal
from pathlib import Path
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
lines=[]
for p in ['ref_skeleton','reference_skeleton','skeleton','imported_model','editor_skeletal_mesh','bone_tree','bone_names','lod_models','mesh_sockets','node_mapping_data','morph_targets']:
 try: lines.append(p+' OK '+str(mesh.get_editor_property(p))[:500])
 except Exception as e: lines.append(p+' ERR '+str(e))
for fn,args in [('get_bone_name',(0,)),('get_bone_index',(unreal.Name('center'),)),('get_bone_parent',(0,)),('get_bone_children',(0,))]:
 try: lines.append(fn+' '+str(getattr(mesh,fn)(*args)))
 except Exception as e: lines.append(fn+' ERR '+repr(e))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisMeshProps.txt').write_text('\n'.join(lines),encoding='utf-8')
print('MESH_PROPS_DONE')
