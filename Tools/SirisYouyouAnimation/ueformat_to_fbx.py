"""Blender 4.2+ background UEFormat importer; retains scale tracks and matching morph curves."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys
import bpy

tool_root = Path(__file__).resolve().parent
sys.path.insert(0, str(tool_root / 'UEFormat' / 'plugins' / 'blender'))
import io_scene_ueformat
from io_scene_ueformat.importer.import_context import UEFormatImport
from io_scene_ueformat.options import UEAnimOptions, UEModelOptions

parser = argparse.ArgumentParser()
parser.add_argument('--check-importers', action='store_true')
parser.add_argument('--model', type=Path)
parser.add_argument('--skeleton', type=Path, help='Optional complete source USkeleton.uemodel; shared rest poses must match')
parser.add_argument('--append-missing-skeleton-bones', action='store_true', help='Preserve source mesh rest pose and append unweighted source Skeleton bones; core shared rest poses must match')
parser.add_argument('--allow-missing-bones', type=Path, help='Audited JSON {bone: reason}; core body/root/finger bones cannot be excluded')
parser.add_argument('--skip-additive', action='store_true', help='Archive additive clips in UEFormat and report them, without baking an unspecified base pose')
parser.add_argument('--preserve-subdirectories', action='store_true', help='Keep animation directories relative to the source model to avoid basename collisions')
parser.add_argument('--anim', type=Path, action='append', default=[])
parser.add_argument('--out', type=Path)
options = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
allowed_missing = {}
if options.allow_missing_bones is not None:
    allowed_missing = json.loads(options.allow_missing_bones.read_text(encoding='utf-8-sig'))
    if not isinstance(allowed_missing, dict):
        parser.error('--allow-missing-bones must contain a JSON object of bone names to reasons')
    for bone, reason in allowed_missing.items():
        core = bone.casefold().startswith('bip001') or bone.casefold() in {'root', 'pelvis', 'hips', 'hip'}
        if core or not isinstance(reason, str) or len(reason.strip()) < 5:
            parser.error(f'Invalid exclusion for {bone}: core bones cannot be excluded and a specific reason is required')
io_scene_ueformat.register()
if options.check_importers:
    print(json.dumps({'blender': bpy.app.version_string, 'ueformat': '0.10.0', 'format_version': 10,
                      'scale_tracks': True, 'fbx_export': hasattr(bpy.ops.export_scene, 'fbx')}))
    sys.exit(0)
if options.model is None or options.out is None or not options.anim:
    parser.error('--model, one or more --anim, and --out are required')

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
bpy.context.scene.unit_settings.scale_length = 0.01
armature, model_dto = UEFormatImport(UEModelOptions(scale_factor=1.0, reorient_bones=False,
    import_collision=False, import_sockets=False, import_virtual_bones=False)).import_file_with_dto(options.model)
if armature is None or armature.type != 'ARMATURE':
    raise ValueError('The source UEModel must contain its original skeleton')
source_skeleton_comparison = None
validation_armature = None
if options.skeleton is not None:
    mesh_armature = armature
    complete_armature = UEFormatImport(UEModelOptions(scale_factor=1.0, reorient_bones=False,
        import_collision=False, import_sockets=False, import_virtual_bones=False)).import_file(options.skeleton)
    if complete_armature is None or complete_armature.type != 'ARMATURE':
        raise ValueError('The complete source Skeleton UEModel must contain a skeleton')
    absent = [bone.name for bone in mesh_armature.data.bones if bone.name not in complete_armature.data.bones]
    if absent:
        raise ValueError(f'Mesh bones absent from complete source Skeleton: {absent}')
    max_delta = max(abs(bone.matrix_local[row][column] - complete_armature.data.bones[bone.name].matrix_local[row][column])
        for bone in mesh_armature.data.bones for row in range(4) for column in range(4))
    differences = sorted(((max(abs(bone.matrix_local[row][column] - complete_armature.data.bones[bone.name].matrix_local[row][column])
        for row in range(4) for column in range(4)), bone.name) for bone in mesh_armature.data.bones), reverse=True)
    if max_delta > 0.001 and not options.append_missing_skeleton_bones:
        print(json.dumps({'rest_pose_differences': differences[:20]}))
        raise ValueError(f'Mesh/complete Skeleton rest matrices differ by {max_delta}; refusing to rebind a different rest pose')
    source_skeleton_comparison = {'path': str(options.skeleton.resolve()),
        'mesh_bones': len(mesh_armature.data.bones), 'complete_bones': len(complete_armature.data.bones),
        'max_rest_matrix_delta': max_delta, 'rest_pose_differences': [(name, delta) for delta, name in differences if delta > 0.001]}
    if options.append_missing_skeleton_bones:
        core_differences = [(name, delta) for delta, name in differences
            if (name.casefold().startswith('bip001') or name.casefold() in {'root', 'pelvis', 'hips', 'hip'}) and delta > 0.001]
        if core_differences:
            raise ValueError(f'Core body rest poses do not match: {core_differences}')
        records = []
        for bone in complete_armature.data.bones:
            if bone.name in mesh_armature.data.bones:
                parent_name = bone.parent.name if bone.parent else None
                mesh_parent = mesh_armature.data.bones[bone.name].parent
                if parent_name != (mesh_parent.name if mesh_parent else None):
                    raise ValueError(f'Bone hierarchy mismatch: {bone.name}')
                continue
            local_matrix = bone.parent.matrix_local.inverted() @ bone.matrix_local if bone.parent else bone.matrix_local.copy()
            records.append((bone.name, bone.parent.name if bone.parent else None, local_matrix,
                bone.length, {key: bone[key] for key in bone.keys()}))
        bpy.context.view_layer.objects.active = mesh_armature
        bpy.ops.object.mode_set(mode='EDIT')
        for name, parent_name, local_matrix, length, properties in records:
            new_bone = mesh_armature.data.edit_bones.new(name)
            if parent_name:
                new_bone.parent = mesh_armature.data.edit_bones[parent_name]
            new_bone.length = length
            new_bone.matrix = new_bone.parent.matrix @ local_matrix if new_bone.parent else local_matrix
            for key, value in properties.items():
                new_bone[key] = value
        bpy.ops.object.mode_set(mode='OBJECT')
        source_skeleton_comparison['mode'] = 'preserve_mesh_rest_pose_append_unweighted_source_bones'
        source_skeleton_comparison['appended_bones'] = [row[0] for row in records]
        validation_armature = complete_armature
        validation_armature.hide_render = True
        armature = mesh_armature
    else:
        for obj in list(bpy.context.scene.objects):
            if obj.parent == mesh_armature:
                obj.parent = complete_armature
            if obj.type == 'MESH':
                for modifier in obj.modifiers:
                    if modifier.type == 'ARMATURE' and modifier.object == mesh_armature:
                        modifier.object = complete_armature
        source_skeleton_comparison['mode'] = 'matching_full_skeleton'
        bpy.data.objects.remove(mesh_armature, do_unlink=True)
        armature = complete_armature
armature.name = 'Armature'
bpy.context.view_layer.objects.active = armature
options.out.mkdir(parents=True, exist_ok=True)
report = {'source_model': str(options.model.resolve()), 'bones': [x.name for x in armature.data.bones],
          'source_skeleton_comparison': source_skeleton_comparison,
          'ueformat_commit': 'd858fe38b2b5b8c63ac4b7481b4386ebfabbf935', 'unit_scale': 0.01, 'clips': [], 'skipped': []}
if options.allow_missing_bones is not None:
    report['audited_exclusion_file'] = str(options.allow_missing_bones.resolve())
    report['audited_exclusion_sha256'] = hashlib.sha256(options.allow_missing_bones.read_bytes()).hexdigest()
used_names = set()
for animation_path in options.anim:
    action, dto = UEFormatImport(UEAnimOptions(scale_factor=1.0, override_skeleton=armature,
        rotation_only=False, import_curves=True)).import_file_with_dto(animation_path)
    missing = sorted({track.name for track in dto.tracks} - set(report['bones']))
    unapproved_missing = sorted(set(missing) - set(allowed_missing))
    if unapproved_missing:
        raise ValueError(f'{animation_path}: unapproved tracks missing from source model: {unapproved_missing}')
    metadata = dto.metadata
    if metadata is None or not math.isfinite(metadata.frames_per_second) or metadata.frames_per_second <= 0:
        raise ValueError(f'{animation_path}: missing/invalid animation metadata')
    source_properties_path = animation_path.with_suffix('.uasset.json')
    original_properties = {}
    if source_properties_path.exists():
        source_exports = json.loads(source_properties_path.read_text(encoding='utf-8-sig'))
        candidates = [item.get('Properties', {}) for item in source_exports if item.get('Type') == 'AnimSequence']
        if not candidates:
            candidates = [item.get('Properties', {}) for item in source_exports if 'SequenceLength' in item.get('Properties', {})]
        if len(candidates) == 1:
            original_properties = candidates[0]
    original_additive_type = original_properties.get('AdditiveAnimType')
    known_source_additive = original_additive_type is not None and original_additive_type not in (0, 'AAT_None')
    if int(metadata.additive_anim_type) != 0 or known_source_additive:
        if options.skip_additive:
            report['skipped'].append({'source': str(animation_path.resolve()),
                'reason': 'Additive animation retained in original UEAnim with metadata; FBX needs its specified base pose',
                'ueanim_additive_anim_type': int(metadata.additive_anim_type),
                'source_additive_anim_type': original_additive_type,
                'source_ref_pose_type': original_properties.get('RefPoseType'),
                'source_ref_pose_sequence': original_properties.get('RefPoseSeq'),
                'reference_pose_path': metadata.ref_pose_path})
            armature.animation_data.action = None
            continue
        raise ValueError(f'{animation_path}: additive animation requires its base-pose metadata; retain UEAnim and bake with the proper base before FBX')
    fps = metadata.frames_per_second
    cue4parse_fps = fps
    source_duration = None
    source_duration = original_properties.get('SequenceLength')
    if isinstance(source_duration, (int, float)) and source_duration > 0 and metadata.num_frames > 1:
        # CUE4Parse uses NumFrames/SequenceLength, although frame 0 is also a sample.
        # Keep the original source duration: N samples span N-1 intervals.
        fps = (metadata.num_frames - 1) / source_duration
    bpy.context.scene.render.fps = round(fps)
    bpy.context.scene.render.fps_base = round(fps) / fps
    bpy.context.scene.frame_start = 0
    bpy.context.scene.frame_end = metadata.num_frames - 1
    armature.animation_data_create().action = action
    absolute_pose_validation = None
    if validation_armature is not None:
        reference_action = UEFormatImport(UEAnimOptions(scale_factor=1.0,
            override_skeleton=validation_armature, rotation_only=False, import_curves=False)).import_file(animation_path)
        validation_armature.animation_data_create().action = reference_action
        audited_bones = [name for name, _ in source_skeleton_comparison['rest_pose_differences']]
        # Convert the source's evaluated absolute pose to the mesh's original bind space.
        # The shared helper rest rotations can differ even for a mesh referencing this USkeleton.
        ordered_helpers = [bone.name for bone in armature.data.bones if bone.name in audited_bones]
        for frame in range(metadata.num_frames):
            bpy.context.scene.frame_set(frame)
            bpy.context.view_layer.update()
            reference_matrices = {name: validation_armature.pose.bones[name].matrix.copy() for name in ordered_helpers}
            for name in ordered_helpers:
                target_bone = armature.pose.bones[name]
                target_bone.rotation_mode = 'QUATERNION'
                target_bone.matrix = reference_matrices[name]
                target_bone.keyframe_insert(data_path='location', frame=frame)
                target_bone.keyframe_insert(data_path='rotation_quaternion', frame=frame)
                target_bone.keyframe_insert(data_path='scale', frame=frame)
                bpy.context.view_layer.update()
        for curve in action.fcurves:
            for point in curve.keyframe_points:
                point.interpolation = 'LINEAR'
        samples = sorted({0, (metadata.num_frames - 1) // 2, metadata.num_frames - 1})
        comparisons = []
        for frame in samples:
            bpy.context.scene.frame_set(frame)
            bpy.context.view_layer.update()
            for name in audited_bones:
                target_bone = armature.pose.bones[name]
                reference_bone = validation_armature.pose.bones[name]
                target_local = target_bone.parent.matrix.inverted() @ target_bone.matrix if target_bone.parent else target_bone.matrix
                reference_local = reference_bone.parent.matrix.inverted() @ reference_bone.matrix if reference_bone.parent else reference_bone.matrix
                local_delta = max(abs(target_local[row][column] - reference_local[row][column]) for row in range(4) for column in range(4))
                world_delta = max(abs(target_bone.matrix[row][column] - reference_bone.matrix[row][column]) for row in range(4) for column in range(4))
                comparisons.append({'frame': frame, 'bone': name, 'local_matrix_delta': local_delta,
                    'armature_space_matrix_delta': world_delta})
        absolute_pose_validation = {'reference': 'original complete source Skeleton with same UEAnim', 'samples': comparisons,
            'bind_correction_baked_bones': ordered_helpers, 'bind_correction_sampled_frames': metadata.num_frames,
            'max_local_delta': max((row['local_matrix_delta'] for row in comparisons), default=0),
            'max_armature_space_delta': max((row['armature_space_matrix_delta'] for row in comparisons), default=0)}
        if absolute_pose_validation['max_local_delta'] > 0.001 or absolute_pose_validation['max_armature_space_delta'] > 0.005:
            print(json.dumps(absolute_pose_validation))
            raise ValueError('Adapted mesh rest pose did not reconstruct source helper absolute poses')
        validation_armature.animation_data.action = None
    bpy.ops.object.select_all(action='DESELECT')
    for obj in bpy.context.scene.objects:
        if obj != validation_armature:
            obj.select_set(True)
    name = re.sub(r'[^\w.\-]+', '_', animation_path.stem)
    relative_directory = animation_path.parent.resolve().relative_to(options.model.parent.resolve()) if options.preserve_subdirectories else Path()
    destination = options.out / relative_directory / f'{name}.fbx'
    if str(destination) in used_names:
        raise ValueError(f'Duplicate output path: {destination}')
    used_names.add(str(destination))
    destination.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=str(destination.resolve()), use_selection=True,
        object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, use_armature_deform_only=False,
        apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', global_scale=1.0,
        axis_forward='-Y', axis_up='Z', bake_anim=True, bake_anim_use_all_actions=False,
        bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
        bake_anim_step=1.0, bake_anim_simplify_factor=0.0)
    scale_curve_count = sum(curve.data_path.endswith('.scale') for curve in action.fcurves)
    report['clips'].append({'source': str(animation_path.resolve()), 'fbx': str(destination.resolve()),
        'fps': fps, 'frames': metadata.num_frames, 'scale_fcurves': scale_curve_count,
        'cue4parse_metadata_fps': cue4parse_fps, 'source_sequence_length': source_duration,
        'timing_source': str(source_properties_path.resolve()) if source_properties_path.exists() else 'UEAnim metadata',
        'excluded_tracks': [{'bone': bone, 'reason': allowed_missing[bone]} for bone in missing],
        'absolute_pose_validation': absolute_pose_validation,
        'curve_names': [curve.name for curve in dto.curves],
        'note': 'Only matching model morph targets receive float curves; retain UEAnim for other curves and metadata.'})
    armature.animation_data.action = None

(options.out / 'conversion-report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps({'converted_clips': len(report['clips']), 'skipped_additive': len(report['skipped']), 'out': str(options.out.resolve())}))
