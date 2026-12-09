import unreal
from pathlib import Path
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
sub=unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
for bone in ['センター','全ての親','グルーブ','腰','上半身','上半身2','首','頭','左肩','左腕','左ひじ','左手首','右肩','右腕','右ひじ','右手首','左足','左ひざ','左足首','右足','右ひざ','右足首']:
 try: print(bone,'parent=',sub.get_bone_parent(mesh,bone),'children=',sub.get_bone_children(mesh,bone))
 except Exception as e: print(bone,'ERR',e)
