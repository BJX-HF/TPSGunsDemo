"""Bake the FBX armature scale into centimeter bone translations and mesh vertices."""
from pathlib import Path
import bpy

folder=Path(r'D:/TPSGunsDemo/TPSGunsDemo/SourceArt/Characters/Siris_Youyou/Converted')
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(folder/'SK_Siris_Youyou.fbx'),use_anim=False)
for obj in bpy.context.scene.objects:
    if obj.type in {'MESH','ARMATURE'}:
        print('BEFORE',obj.name,obj.type,tuple(obj.scale),tuple(obj.dimensions))
# World dimensions were meters on import. Use centimeter coordinates throughout.
bpy.context.scene.unit_settings.system='METRIC'
bpy.context.scene.unit_settings.scale_length=0.01
objects=[o for o in bpy.context.scene.objects if o.type in {'MESH','ARMATURE'}]
for obj in objects:
    world=obj.matrix_world.copy()
    obj.parent=None
    obj.matrix_world=world
    obj.location*=100
    obj.scale*=100
bpy.ops.object.select_all(action='DESELECT')
for obj in objects: obj.select_set(True)
bpy.context.view_layer.objects.active=next(o for o in objects if o.type=='ARMATURE')
bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
for obj in objects: print('AFTER',obj.name,obj.type,tuple(obj.scale),tuple(obj.dimensions))
bpy.ops.export_scene.fbx(filepath=str(folder/'SK_Siris_Youyou_Centimeters.fbx'),use_selection=True,object_types={'ARMATURE','MESH'},use_mesh_modifiers=False,add_leaf_bones=False,bake_anim=False,apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',global_scale=1.0,axis_forward='-Z',axis_up='Y',primary_bone_axis='Y',secondary_bone_axis='X',use_armature_deform_only=False,path_mode='AUTO')
