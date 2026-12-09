"""Run with Blender 4.2 background mode; keeps source bone names and exports one action per FBX."""
import argparse
import json
import math
from pathlib import Path
import re
import struct
import sys

import bpy

tool_root = Path(__file__).resolve().parent
sys.path.insert(0, str(tool_root / 'io_scene_psk_psa'))
import io_scene_psk_psa
from io_scene_psk_psa.psk.reader import read_psk
from io_scene_psk_psa.psk.importer import PskImportOptions, import_psk
from io_scene_psk_psa.psa.reader import PsaReader
from io_scene_psk_psa.psa.importer import PsaImportOptions, import_psa

parser = argparse.ArgumentParser()
parser.add_argument('--check-importers', action='store_true')
parser.add_argument('--psk', type=Path)
parser.add_argument('--psa', type=Path, action='append', default=[])
parser.add_argument('--out', type=Path)
arguments = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
options = parser.parse_args(arguments)
io_scene_psk_psa.register()
if options.check_importers:
    print(json.dumps({'blender': bpy.app.version_string, 'psk_psa': '7.1.0', 'fbx_export': hasattr(bpy.ops.export_scene, 'fbx')}))
    sys.exit(0)
if options.psk is None or options.out is None or not options.psa:
    parser.error('--psk, one or more --psa, and --out are required')

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
bpy.context.scene.unit_settings.scale_length = 0.01
psk_options = PskImportOptions()
psk_options.name = 'Armature'
psk_options.should_import_materials = False
psk_options.should_import_shape_keys = False
psk_result = import_psk(read_psk(str(options.psk.resolve())), bpy.context, psk_options)
armature = next(x for x in bpy.context.scene.objects if x.type == 'ARMATURE')
armature.name = 'Armature'
bpy.context.view_layer.objects.active = armature
options.out.mkdir(parents=True, exist_ok=True)
report = {'source_psk': str(options.psk.resolve()), 'bones': [b.name for b in armature.data.bones],
          'mesh_warnings': psk_result.warnings, 'clips': [], 'unit_scale': 0.01}
used_names = set()

for psa_path in options.psa:
    # The pinned Blender 4.2 importer skips SCALEKEYS. Refuse a lossy conversion.
    with psa_path.open('rb') as fp:
        while header := fp.read(32):
            if len(header) != 32:
                raise ValueError(f'{psa_path}: truncated chunk header')
            chunk_name, _, item_size, item_count = struct.unpack('<20siii', header)
            if item_size < 0 or item_count < 0:
                raise ValueError(f'{psa_path}: invalid chunk size')
            if chunk_name.rstrip(b'\0') == b'SCALEKEYS':
                if item_size != 16:
                    raise ValueError(f'{psa_path}: unsupported SCALEKEYS record size')
                for _ in range(item_count):
                    data = fp.read(16)
                    if len(data) != 16:
                        raise ValueError(f'{psa_path}: truncated SCALEKEYS')
                    scale = struct.unpack('<4f', data)[:3]
                    if any(not math.isfinite(x) or abs(x - 1) > 1e-5 for x in scale):
                        raise ValueError(f'{psa_path}: animated scale requires UEFormat or a scale-aware PSA importer; refusing to drop scale keys')
            else:
                fp.seek(item_size * item_count, 1)
    reader = PsaReader(str(psa_path.resolve()))
    try:
        source_bones = [x.name.decode('windows-1252') for x in reader.bones]
        missing = sorted(set(source_bones) - set(report['bones']))
        if missing:
            raise ValueError(f'{psa_path}: PSA bones missing from source mesh: {missing}')
        for sequence_name, sequence in reader.sequences.items():
            previous_actions = set(bpy.data.actions)
            psa_options = PsaImportOptions()
            psa_options.sequence_names = [sequence_name]
            psa_options.bone_mapping_mode = 'EXACT'
            psa_options.should_use_fake_user = True
            result = import_psa(bpy.context, reader, armature, psa_options)
            new_actions = set(bpy.data.actions) - previous_actions
            if len(new_actions) != 1:
                raise RuntimeError(f'Expected one action for {sequence_name}; got {len(new_actions)}')
            action = next(iter(new_actions))
            if not math.isfinite(sequence.fps) or sequence.fps <= 0:
                raise ValueError(f'Invalid sample rate: {sequence.fps}')
            fps = round(sequence.fps)
            bpy.context.scene.render.fps = fps
            bpy.context.scene.render.fps_base = fps / sequence.fps
            bpy.context.scene.frame_start = int(action.frame_range[0])
            bpy.context.scene.frame_end = int(action.frame_range[1])
            armature.animation_data_create().action = action
            bpy.ops.object.select_all(action='SELECT')
            name = re.sub(r'[^\w.\-]+', '_', f'{psa_path.stem}_{sequence_name}')
            if name in used_names:
                raise ValueError(f'Duplicate output name: {name}')
            used_names.add(name)
            destination = options.out / f'{name}.fbx'
            bpy.ops.export_scene.fbx(filepath=str(destination.resolve()), use_selection=True,
                object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, use_armature_deform_only=False,
                apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', global_scale=1.0,
                axis_forward='-Y', axis_up='Z', bake_anim=True, bake_anim_use_all_actions=False,
                bake_anim_use_nla_strips=False, bake_anim_force_startend_keying=True,
                bake_anim_step=1.0, bake_anim_simplify_factor=0.0)
            report['clips'].append({'psa': str(psa_path.resolve()), 'sequence': sequence_name,
                'fps': sequence.fps, 'source_frames': sequence.frame_count,
                'action_frames': list(action.frame_range), 'warnings': result.warnings,
                'fbx': str(destination.resolve())})
            armature.animation_data.action = None
    finally:
        reader.fp.close()

(options.out / 'conversion-report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps({'converted_clips': len(report['clips']), 'out': str(options.out.resolve())}))
