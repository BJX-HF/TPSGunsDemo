"""Read-only persisted-pose verification in a fresh UE5.9.0 Python commandlet.

Defaults: Saved/SirisYouyouAnimation/{lyra-preparation-report,snowbreak-deployment-mapping}.json.
Optional: -SirisDeployed -SirisPreparationReport=<json> -SirisMapping=<json>
          -SirisPreparationInput=<json> -SirisProbeOnly
          -SirisVerificationOut=<json>. Never compiles, edits or saves an asset.
Asset-only world poses below mean skeletal/component space, with no actor transform.
"""
import hashlib
import json
import math
from pathlib import Path
import unreal

PROJECT = Path(unreal.Paths.project_dir()).resolve()
SAVED = PROJECT / 'Saved/SirisYouyouAnimation'
API = unreal.AnimationLibrary
MATH = unreal.MathLibrary
THRESHOLDS = {'position_cm': 0.25, 'rotation_degrees': 0.5, 'scale': 0.005,
              'loop_position_cm': 0.5, 'loop_rotation_degrees': 1.0}
HELPERS = [('ik_foot_l', 'foot_l'), ('ik_foot_r', 'foot_r'),
           ('ik_hand_gun', 'hand_r'), ('ik_hand_l', 'hand_l'), ('ik_hand_r', 'hand_r')]
FILE_HASHES = {}


def package(path):
    return path.split('.', 1)[0]


def asset_file(path):
    path = package(path)
    if not path.startswith('/Game/'):
        raise ValueError('Expected /Game package: ' + path)
    result = (PROJECT / 'Content' / (path[6:] + '.uasset')).resolve()
    if not result.is_relative_to(PROJECT / 'Content'):
        raise ValueError('Asset path escaped Content')
    return result


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def load(path, cls):
    filename = asset_file(path)
    if not filename.is_file():
        raise FileNotFoundError('Persisted asset missing: ' + str(filename))
    FILE_HASHES.setdefault(str(filename), sha256(filename))
    value = unreal.load_asset(package(path))
    if not isinstance(value, cls):
        raise TypeError('Wrong/missing asset type: ' + path)
    return value


def vector(value):
    return [float(value.x), float(value.y), float(value.z)]


def numeric(value):
    return {'translation': vector(value.translation), 'rotation_xyzw':
            [float(value.rotation.x), float(value.rotation.y), float(value.rotation.z), float(value.rotation.w)],
            'scale': vector(value.scale3d)}


def rotation_error(a, b):
    qa, qb = numeric(a)['rotation_xyzw'], numeric(b)['rotation_xyzw']
    na = math.sqrt(sum(x*x for x in qa))
    nb = math.sqrt(sum(x*x for x in qb))
    if min(na, nb) < 1e-10:
        raise ValueError('Zero quaternion in sampled pose')
    cosine = min(1.0, max(0.0, abs(sum(x*y for x, y in zip(qa, qb))) / (na*nb)))
    return math.degrees(2.0 * math.acos(cosine))


def error(a, b):
    return {'position_cm': math.dist(vector(a.translation), vector(b.translation)),
            'rotation_degrees': rotation_error(a, b),
            'scale': max(abs(x-y) for x, y in zip(vector(a.scale3d), vector(b.scale3d)))}


def update_maximum(group, values, time, bone):
    for key, value in values.items():
        if not math.isfinite(value):
            raise ValueError('Nonfinite pose error: ' + bone)
        previous = group.get(key, {'value': -1.0})
        if value > previous['value']:
            group[key] = {'value': value, 'time_seconds': time, 'bone': bone}


def exceeds(group, loop=False):
    limits = dict(THRESHOLDS)
    if loop:
        limits['position_cm'] = limits['loop_position_cm']
        limits['rotation_degrees'] = limits['loop_rotation_degrees']
    return {key: item for key, item in group.items() if item['value'] > limits[key]}


def sample(asset, time, names, parents, mesh):
    transforms = list(API.get_bone_poses_for_time(asset, names, time, False, mesh))
    if len(transforms) != len(names):
        raise ValueError('Sampled bone count does not match requested hierarchy')
    local = dict(zip(names, transforms))
    world = {}
    for name in names:
        parent = parents[name]
        world[name] = local[name] if parent is None else MATH.compose_transforms(local[name], world[parent])
        for component in numeric(world[name]).values():
            if not all(math.isfinite(x) for x in component):
                raise ValueError('Nonfinite sampled transform: ' + name)
    return local, world


def relative(a, b):
    return MATH.make_relative_transform(a, b)


def ancestor(name, sought, parents):
    while name is not None:
        if name == sought:
            return True
        name = parents[name]
    return False


def is_loop(detail, mapping):
    if 'looping' in detail:
        return detail['looping'] is True
    role = mapping.get('semantic_review', {}).get('role')
    name = package(mapping['replace']).rsplit('/', 1)[-1].lower()
    return role == 'cycle' or '_loop' in name or (role in {'idle', 'aim'} and 'idlebreak' not in name)


def verify_clip(detail, mapping, target_path, mesh, names, parents, deployed=False):
    target = load(target_path, unreal.AnimSequence)
    native = load(detail['source'], unreal.AnimSequence)
    prepared = load(detail['prepared'], unreal.AnimSequence) if deployed else target
    length = float(target.sequence_length)
    native_length = float(native.sequence_length)
    count = int(API.get_num_keys(target))
    if count < 2 or length <= 0:
        raise ValueError('Invalid persisted key count/duration')
    template = load(detail['rifle_template'], unreal.AnimSequence) if detail.get('rifle_template') else None
    span = float(detail.get('rifle_template_time_span') or min(length, float(template.sequence_length))) if template else None
    mode = detail.get('rifle_template_time_mode', 'cosine_roundtrip') if template else None
    if template and mode != 'cosine_roundtrip':
        raise ValueError('Unknown rifle template timing mode: ' + str(mode))
    lower = [name for name in names if ancestor(name, 'pelvis', parents) and not ancestor(name, 'spine_01', parents)]
    velocity = [float(x) for x in detail.get('root_velocity_cm_s', [0, 0, 0])]
    result = {'asset': target_path, 'source': detail['source'], 'prepared': detail['prepared'],
              'deployed': deployed, 'key_count': count, 'length': length,
              'source_length': native_length, 'rifle_template': detail.get('rifle_template'),
              'rifle_template_time_mode': mode, 'rifle_template_time_span': span,
              'lower_bones_checked': lower, 'sampling': 'Every key time and every interval midpoint',
              'helper_endpoint_errors': {}, 'helper_expected_pose_errors': {},
              'rifle_relative_hand_errors': {}, 'template_ik_hand_r_offsets': {},
              'ik_hand_r_template_offset_errors': {}, 'native_lower_local_errors': {},
              'native_lower_root_relative_errors': {}, 'deployed_prepared_local_errors': {},
              'root_reconstruction_errors': {}, 'samples': [], 'failures': []}
    if abs(length-native_length) > 1e-4:
        result['failures'].append({'check': 'duration_preservation', 'delta_seconds': length-native_length})
    if not deployed and detail.get('sha256') and sha256(asset_file(target_path)) != detail['sha256']:
        result['failures'].append({'check': 'prepared_persisted_sha256', 'expected': detail['sha256']})
    identity = unreal.Transform()
    # Half-key samples also check compressed interpolation between the baked keys.
    for index in range(2*count-1):
        time = length * index / (2*(count-1))
        target_local, world = sample(target, time, names, parents, mesh)
        native_time = time * native_length / length
        native_local, native_world = sample(native, native_time, names, parents, mesh)
        sample_record = {'time_seconds': time, 'helpers': {}, 'rifle_relative_hands': None}
        template_world = None
        if template:
            reference_time = 0.5 * (1.0-math.cos(2.0*math.pi*time/length)) * span
            _, template_world = sample(template, reference_time, names, parents, mesh)
            template_grip = relative(template_world['hand_l'], template_world['hand_r'])
            actual_grip = relative(world['hand_l'], world['hand_r'])
            grip_error = error(actual_grip, template_grip)
            update_maximum(result['rifle_relative_hand_errors'], grip_error, time, 'hand_l relative to hand_r')
            hand_r_offset = relative(template_world['ik_hand_r'], template_world['hand_r'])
            update_maximum(result['template_ik_hand_r_offsets'], error(hand_r_offset, identity), time, 'template ik_hand_r relative to hand_r')
            actual_offset = relative(world['ik_hand_r'], world['hand_r'])
            update_maximum(result['ik_hand_r_template_offset_errors'], error(actual_offset, hand_r_offset), time, 'ik_hand_r offset')
            sample_record['rifle_relative_hands'] = {'template_time_seconds': reference_time,
                'error': grip_error, 'template_ik_hand_r_offset': numeric(hand_r_offset),
                'actual_ik_hand_r_offset': numeric(actual_offset)}
        for helper, endpoint in HELPERS:
            raw_error = error(world[helper], world[endpoint])
            expected = world[endpoint]
            # BoneSpace recoil must retain the rifle template's right-hand helper axes.
            if template_world is not None and helper == 'ik_hand_r':
                offset = relative(template_world[helper], template_world[endpoint])
                expected = MATH.compose_transforms(offset, world[endpoint])
            expected_error = error(world[helper], expected)
            update_maximum(result['helper_endpoint_errors'].setdefault(helper, {}), raw_error, time, helper)
            update_maximum(result['helper_expected_pose_errors'].setdefault(helper, {}), expected_error, time, helper)
            sample_record['helpers'][helper] = {'raw_endpoint_error': raw_error, 'expected_pose_error': expected_error}
        for bone in lower:
            update_maximum(result['native_lower_local_errors'], error(target_local[bone], native_local[bone]), time, bone)
            update_maximum(result['native_lower_root_relative_errors'], error(relative(world[bone], world['root']),
                relative(native_world[bone], native_world['root'])), time, bone)
        root_error = error(target_local['root'], native_local['root'])
        root_error['position_cm'] = math.dist(vector(target_local['root'].translation),
            [vector(native_local['root'].translation)[i] + velocity[i]*time for i in range(3)])
        update_maximum(result['root_reconstruction_errors'], root_error, time, 'root')
        if deployed:
            prepared_time = time * float(prepared.sequence_length) / length
            prepared_local, _ = sample(prepared, prepared_time, names, parents, mesh)
            for bone in names:
                update_maximum(result['deployed_prepared_local_errors'], error(target_local[bone], prepared_local[bone]), time, bone)
        result['samples'].append(sample_record)
    for name in ['rifle_relative_hand_errors', 'ik_hand_r_template_offset_errors', 'native_lower_local_errors',
                 'native_lower_root_relative_errors', 'deployed_prepared_local_errors', 'root_reconstruction_errors']:
        bad = exceeds(result[name])
        if bad:
            result['failures'].append({'check': name, 'exceeded': bad})
    for helper, values in result['helper_expected_pose_errors'].items():
        bad = exceeds(values)
        if bad:
            result['failures'].append({'check': 'helper_expected_pose', 'bone': helper, 'exceeded': bad})
    result['loop_endpoint_errors'] = {}
    if is_loop(detail, mapping):
        _, start_world = sample(target, 0.0, names, parents, mesh)
        _, end_world = sample(target, length, names, parents, mesh)
        for bone in names:
            if bone == 'root':
                continue
            update_maximum(result['loop_endpoint_errors'], error(relative(start_world[bone], start_world['root']),
                relative(end_world[bone], end_world['root'])), length, bone)
        bad = exceeds(result['loop_endpoint_errors'], loop=True)
        if bad:
            result['failures'].append({'check': 'loop_endpoint_closure_root_relative', 'exceeded': bad})
    result['success'] = not result['failures']
    return result


def visible(obj, names):
    values, unavailable = {}, {}
    for name in names:
        try:
            value = obj.get_editor_property(name)
            values[name] = value if isinstance(value, (str, bool, int, float)) else str(value)
        except Exception as exc:
            unavailable[name] = str(exc)
    return {'properties': values, 'unavailable': unavailable}


def reconstruct_details(preparation, inputs, mappings):
    """The mapping/input pair is authoritative; the resumable journal may be partial."""
    entries = inputs['clips']
    by_replace = {package(item['replace']): item for item in entries}
    if len(by_replace) != len(entries):
        raise ValueError('Duplicate preparation input replacements')
    if len({package(item['source']) for item in mappings}) != len(mappings):
        raise ValueError('Duplicate prepared source mappings')
    if len({package(item['replace']) for item in mappings}) != len(mappings):
        raise ValueError('Duplicate mapping replacements')
    if set(by_replace) != {package(item['replace']) for item in mappings}:
        raise ValueError('Preparation input and mapping replacement sets differ')
    journal = {package(item['prepared']): item for item in preparation.get('clips', [])}
    details, reconstructed = [], []
    for mapping in mappings:
        entry = by_replace[package(mapping['replace'])]
        prior = journal.get(package(mapping['source']))
        if prior and (package(prior['source']) != package(entry['source']) or
                      package(prior['replace']) != package(entry['replace'])):
            raise ValueError('Journal entry disagrees with preparation input: '+mapping['source'])
        detail = dict(entry)
        detail['prepared'] = mapping['source']
        detail['root_velocity_cm_s'] = entry.get('root_velocity_cm_s', [0, 0, 0])
        detail['contacts'] = entry.get('contacts', [])
        if entry.get('rifle_upper_body'):
            suffix = 'ADS' if 'ADS' in package(entry['replace']).rsplit('/', 1)[-1] else 'Hipfire'
            detail['rifle_template'] = '/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_'+suffix
            detail['rifle_template_time_mode'] = 'cosine_roundtrip'
        if prior:
            for key in ['rifle_template', 'rifle_template_time_mode', 'rifle_template_time_span', 'sha256', 'looping']:
                if prior.get(key) is not None:
                    detail[key] = prior[key]
        else:
            reconstructed.append(mapping['source'])
        details.append(detail)
    return details, {'input_clip_count': len(entries), 'mapping_clip_count': len(mappings),
                     'journal_clip_count': len(journal), 'journal_success': preparation.get('success'),
                     'reconstructed_without_journal': reconstructed,
                     'authority': 'Mapping prepared paths joined by replace to preparation input; journal supplies optional hash and timing metadata'}


def probe_template_helpers(mesh, names, parents):
    records = []
    for suffix in ['Hipfire', 'ADS']:
        path = '/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_'+suffix
        asset = load(path, unreal.AnimSequence)
        record = {'asset': path, 'samples': []}
        for fraction in [0.0, 0.5, 1.0]:
            time = fraction * float(asset.sequence_length)
            _, world = sample(asset, time, names, parents, mesh)
            offsets = {helper: numeric(relative(world[helper], world[endpoint])) for helper, endpoint in HELPERS}
            record['samples'].append({'time_seconds': time, 'helper_offsets_from_fk_endpoint': offsets})
        records.append(record)
    return records


def inspect_animation_graphs(deployed):
    base = '/Game/Characters/Heroes/Mannequin/Animations/'
    paths = [base+'ABP_Mannequin_Base', base+'LinkedLayers/ABP_ItemAnimLayersBase',
             base+'Locomotion/Rifle/ABP_RifleAnimLayers', base+'Locomotion/Unarmed/ABP_UnarmedAnimLayers']
    paths += ['/Game/Characters/Siris_Youyou/Animations/SnowbreakLayers/ABP_Siris_Rifle',
              '/Game/Characters/Siris_Youyou/Animations/SnowbreakLayers/ABP_Siris_Unarmed']
    records = []
    node_class = getattr(unreal, 'AnimGraphNode_StrideWarping', None)
    for path in paths:
        if not asset_file(path).is_file() and not deployed and 'SnowbreakLayers' in path:
            records.append({'path': path, 'present': False, 'required': False})
            continue
        asset = load(path, unreal.AnimBlueprint)
        cdo = unreal.get_default_object(asset.generated_class())
        record = {'path': path, 'present': True, 'status': str(asset.status),
                  'parent_class': str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(asset).get_path_name()),
                  'cdo': visible(cdo, ['root_motion_mode']), 'stride_warping_nodes': []}
        if node_class is None:
            record['stride_warping_api_unavailable'] = True
        else:
            for node in asset.get_nodes_of_class(node_class):
                item = {'name': node.get_name()}
                try:
                    settings = node.get_editor_property('node')
                    item.update(visible(settings, ['mode', 'disable_if_missing_root_motion', 'stride_scale',
                        'locomotion_speed', 'min_root_motion_speed_threshold', 'ik_foot_root_bone',
                        'pelvis_bone', 'foot_definitions', 'compensate_ik_using_fk_thigh_rotation', 'clamp_ik_using_fk_limits']))
                except Exception as exc:
                    item['unavailable'] = str(exc)
                record['stride_warping_nodes'].append(item)
        records.append(record)
    return records


def main():
    command = unreal.SystemLibrary.get_command_line()
    _, switches, parameters = unreal.SystemLibrary.parse_command_line(command)
    parameters = {str(k).lower(): str(v) for k, v in parameters.items()}
    switches = {str(value).lower() for value in switches}
    if not unreal.SystemLibrary.get_engine_version().startswith('5.9.0-60738873'):
        raise RuntimeError('Requires UE 5.9.0-60738873')
    if not all(token in command.lower() for token in ['-run=pythonscript', '-unattended', '-nullrhi']):
        raise RuntimeError('Run in a fresh unattended nullrhi Python commandlet')
    deployed = 'sirisdeployed' in switches or parameters.get('sirisdeployed', '').lower() in {'1', 'true', 'yes'}
    deployed_only = 'sirisdeployedonly' in switches
    if deployed_only and not deployed:
        raise RuntimeError('SirisDeployedOnly requires SirisDeployed')
    selected = set(x for x in parameters.get('sirisonly','').split(',') if x)
    probe_only = 'sirisprobeonly' in switches
    preparation_path = Path(parameters.get('sirispreparationreport', str(SAVED/'lyra-preparation-report.json')))
    input_path = Path(parameters.get('sirispreparationinput', str(SAVED/'lyra-preparation-input.json')))
    mapping_path = Path(parameters.get('sirismapping', str(SAVED/'snowbreak-deployment-mapping.json')))
    output = Path(parameters.get('sirisverificationout', str(SAVED/('deployed-pose-verification.json' if deployed else 'prepared-pose-verification.json'))))
    preparation = json.loads(preparation_path.read_text(encoding='utf-8-sig'))
    inputs = json.loads(input_path.read_text(encoding='utf-8-sig'))
    mappings = json.loads(mapping_path.read_text(encoding='utf-8-sig'))['mappings']
    mapping_by_source = {package(item['source']): item for item in mappings}
    report = {'engine': unreal.SystemLibrary.get_engine_version(), 'read_only': True, 'deployed_requested': deployed,
              'coordinate_space': 'Skeletal/component world transforms; no actor transform',
              'math': 'Unreal native ComposeTransforms(local,parent) and MakeRelativeTransform; independent of preparation quaternion code',
              'thresholds': THRESHOLDS, 'preparation_report': str(preparation_path), 'preparation_input': str(input_path),
              'mapping': str(mapping_path), 'probe_only': probe_only,
              'clips': [], 'animation_graphs': [], 'errors': [], 'success': False}
    try:
        details, report['input_reconstruction'] = reconstruct_details(preparation, inputs, mappings)
        mesh = load('/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny', unreal.SkeletalMesh)
        modifier = unreal.SkeletonModifier()
        if not modifier.set_skeletal_mesh(mesh):
            raise RuntimeError('Could not read Manny skeleton')
        names = [str(name) for name in modifier.get_all_bone_names()]
        parents = {name: str(modifier.get_parent_name(name)) for name in names}
        parents = {name: None if parent == 'None' else parent for name, parent in parents.items()}
        report['animation_graphs'] = inspect_animation_graphs(deployed)
        report['rifle_template_helper_probe'] = probe_template_helpers(mesh, names, parents)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
        for detail in ([] if probe_only else details):
            mapping = mapping_by_source[package(detail['prepared'])]
            if selected and package(mapping['destination']).rsplit('/',1)[-1] not in selected:
                continue
            targets = [(mapping['destination'], True)] if deployed_only else [(detail['prepared'], False)] + ([(mapping['destination'], True)] if deployed else [])
            for path, is_deployed in targets:
                try:
                    result = verify_clip(detail, mapping, path, mesh, names, parents, is_deployed)
                    report['clips'].append(result)
                    if not result['success']:
                        report['errors'].append({'asset': path, 'failed_checks': result['failures']})
                except Exception as exc:
                    report['errors'].append({'asset': path, 'error': repr(exc)})
                output.parent.mkdir(parents=True, exist_ok=True)
                output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
                print('SIRIS_VERIFY_POSE '+path+' completed='+str(len(report['clips']))+' errors='+str(len(report['errors'])))
        if selected and {package(x['asset']).rsplit('/',1)[-1] for x in report['clips']} != selected:
            raise RuntimeError('SirisOnly selection did not match verified assets')
        report['requested_subset'] = sorted(selected)
    except Exception as exc:
        report['errors'].append({'error': repr(exc)})
    finally:
        report['unchanged_asset_files'] = []
        for filename, expected in FILE_HASHES.items():
            actual = sha256(Path(filename))
            report['unchanged_asset_files'].append({'path': filename, 'sha256': actual, 'unchanged': actual == expected})
            if actual != expected:
                report['errors'].append({'check': 'read_only_file_integrity', 'path': filename})
        report['success'] = not report['errors']
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    if not report['success']:
        raise RuntimeError('Persisted pose verification failed; see '+str(output))
    print('SIRIS_PREPARED_VERIFY_OK assets='+str(len(report['clips'])))


if __name__ == '__main__':
    main()
