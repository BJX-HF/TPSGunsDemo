import unreal
from pathlib import Path
lines=[]
def p(x): lines.append(str(x))
def path(o): return o.get_path_name() if o else None
def safe(label, fn):
    try: p(label+' '+str(fn()))
    except Exception as e: p(label+' ERR '+repr(e))
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
base=unreal.load_object(None,'/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base')
p('MESH '+str(path(mesh))); safe('MESH_SKEL',lambda:path(mesh.get_editor_property('skeleton'))); safe('MESH_PHYS',lambda:path(mesh.get_editor_property('physics_asset')))
p('ABP '+str(path(abp))); safe('ABP_PARENT',lambda:path(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(abp))); safe('ABP_SKEL',lambda:path(abp.get_editor_property('target_skeleton'))); safe('ABP_STATUS',lambda:abp.status)
p('BASE '+str(path(base))); safe('BASE_PARENT',lambda:path(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(base))); safe('BASE_SKEL',lambda:path(base.get_editor_property('target_skeleton'))); safe('BASE_STATUS',lambda:base.status)
for label,bp in [('ABP',abp),('BASE',base)]:
 if bp:
  for g in bp.get_animation_graphs(): p(label+'_GRAPH '+g.get_name())
  for cls in [unreal.AnimGraphNode_Root,unreal.AnimGraphNode_LocalRefPose,unreal.AnimGraphNode_AnimDynamics,unreal.AnimGraphNode_LinkedAnimGraph,unreal.AnimGraphNode_SequencePlayer,unreal.AnimGraphNode_StateMachine]:
   try: p(label+'_NODES_'+cls.__name__+' '+str(len(bp.get_nodes_of_class(cls))))
   except Exception as e:p(label+'_NODES_ERR '+cls.__name__+' '+repr(e))
for entry in (mesh.get_editor_property('materials') if mesh else []):
 mi=entry.get_editor_property('material_interface'); p('MAT '+str(path(mi))+' class='+str(mi.get_class().get_name()) if mi else 'MAT None')
 if mi:
  safe(' MAT_PARENT',lambda:path(mi.get_editor_property('parent')))
  safe(' MAT_TEX',lambda:mi.get_editor_property('texture_parameter_values'))
  safe(' MAT_VEC',lambda:mi.get_editor_property('vector_parameter_values'))
  safe(' MAT_SCALAR',lambda:mi.get_editor_property('scalar_parameter_values'))
  safe(' MAT_STATIC',lambda:mi.get_editor_property('static_switch_parameter_values'))
for pth in unreal.EditorAssetLibrary.list_assets('/Game/Characters/Siris_Youyou/Animations/Retargeted',True,False):
 a=unreal.load_object(None,pth)
 if a and isinstance(a,unreal.AnimSequence): safe('ANIM '+pth,lambda a=a:'skel='+str(path(a.get_editor_property('skeleton')))+' length='+str(a.get_editor_property('sequence_length')))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisCurrentDiagnostic.txt').write_text('\n'.join(lines),encoding='utf-8')
