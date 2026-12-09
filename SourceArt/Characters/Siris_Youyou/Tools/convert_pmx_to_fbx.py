import os, sys, bpy
sys.path.insert(0, r'SourceArt\Characters\Siris_Youyou\Tools\opencc')
sys.path.insert(0, r'SourceArt\Characters\Siris_Youyou\Tools\blender_mmd_tools-main')

pmx = os.path.abspath(r'SourceArt\Characters\Siris_Youyou\MMD\瑟瑞斯-悠游\瑟瑞斯-悠游a1.0.pmx')
out = os.path.abspath(r'SourceArt\Characters\Siris_Youyou\Converted\SK_Siris_Youyou.fbx')
os.makedirs(os.path.dirname(out), exist_ok=True)
# Fresh scene
bpy.ops.wm.read_factory_settings(use_empty=True)
# Enable MMD Tools
bpy.ops.preferences.addon_enable(module='mmd_tools')
# Import PMX with mesh + armature + morphs; skip physics to avoid helper rigid bodies.
result = bpy.ops.mmd_tools.import_model(
    filepath=pmx,
    types={'MESH','ARMATURE','MORPHS'},
    scale=0.08,
    clean_model=True,
    remove_doubles=False,
    fix_bone_order=True,
    fix_ik_links=True,
    rename_bones=True,
    use_underscore=True,
    log_level='INFO',
)
print('MMD_IMPORT_RESULT', result)
# Select imported meshes and armatures only.
bpy.ops.object.select_all(action='DESELECT')
selected = []
for obj in bpy.context.scene.objects:
    if obj.type in {'MESH','ARMATURE'}:
        obj.select_set(True)
        selected.append(obj)
        if obj.type == 'ARMATURE':
            obj.name = 'SirisYouyou_Skeleton'
            obj.data.name = 'SirisYouyou_Skeleton'
print('OBJECTS', [(o.name, o.type) for o in selected])
if not selected:
    raise RuntimeError('No mesh or armature imported')
bpy.context.view_layer.objects.active = next((o for o in selected if o.type=='ARMATURE'), selected[0])
# Export FBX for Unreal. UE expects centimeters; Blender scene is metric and mmd_tools scale=0.08 gives meter-scale height.
bpy.ops.export_scene.fbx(
    filepath=out,
    use_selection=True,
    object_types={'ARMATURE','MESH'},
    use_mesh_modifiers=True,
    add_leaf_bones=False,
    bake_anim=False,
    apply_unit_scale=True,
    global_scale=1.0,
    axis_forward='-Z',
    axis_up='Y',
    primary_bone_axis='Y',
    secondary_bone_axis='X',
    use_armature_deform_only=False,
    path_mode='COPY',
    embed_textures=False,
)
print('FBX_WRITTEN', out, os.path.getsize(out))
