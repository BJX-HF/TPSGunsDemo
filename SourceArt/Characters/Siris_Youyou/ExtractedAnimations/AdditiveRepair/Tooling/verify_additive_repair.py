"""Independent stdlib UEAnim reader and additive reconstruction verification.

Uses the previously archived ordinary base clips, not the repair executable's
internal poses, and checks every reconstructed key with independent quaternion math.
"""
import argparse
import gzip
import io
import json
import math
from pathlib import Path
import struct


class Reader:
    def __init__(self, data):
        self.file = io.BytesIO(data)

    def unpack(self, form):
        return struct.unpack('<'+form, self.file.read(struct.calcsize('<'+form)))

    def integer(self):
        return self.unpack('i')[0]

    def string(self):
        length = self.integer()
        if length < 0:
            return self.file.read(-2*length).decode('utf-16-le').rstrip('\0')
        return self.file.read(length).rstrip(b'\0').decode('utf-8')


def read_anim(path):
    reader = Reader(path.read_bytes())
    assert reader.file.read(8) == b'UEFORMAT'
    assert reader.string() == 'UEANIM'
    assert reader.unpack('B')[0] == 10
    name, object_path = reader.string(), reader.string()
    if reader.unpack('?')[0]:
        compression = reader.string()
        size, compressed_size = reader.unpack('ii')
        assert compression == 'GZIP'
        reader = Reader(gzip.decompress(reader.file.read(compressed_size)))
        assert len(reader.file.getvalue()) == size
    result = {'name': name, 'object_path': object_path}
    for _ in range(reader.integer()):
        attribute = reader.string()
        data = Reader(reader.file.read(reader.integer()))
        if attribute == 'METADATA':
            result.update(dict(zip(['frames', 'fps'], data.unpack('if'))))
            result['base'] = data.string()
            result['additive'], result['base_type'], result['base_frame'] = data.unpack('BBi')
        if attribute == 'TRACKS':
            tracks = {}
            for _ in range(data.integer()):
                bone = data.string()
                tracks[bone] = []
                for channels in [3, 4, 3]:
                    tracks[bone].append([data.unpack('i'+'f'*channels) for _ in range(data.integer())])
            result['tracks'] = tracks
    return result


def unit(q):
    norm = math.sqrt(sum(x*x for x in q))
    assert math.isfinite(norm) and norm > 1e-10
    return tuple(x/norm for x in q)


def multiply(a, b):
    x, y, z, w = a
    X, Y, Z, W = b
    return unit((w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X,
                 w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z))


def inverse(q):
    x, y, z, w = unit(q)
    return (-x, -y, -z, w)


def slerp(a, b, fraction):
    a, b = unit(a), unit(b)
    cosine = sum(x*y for x, y in zip(a, b))
    if cosine < 0:
        b, cosine = tuple(-x for x in b), -cosine
    if cosine > 0.9995:
        return unit(tuple(x+(y-x)*fraction for x, y in zip(a, b)))
    angle = math.acos(min(1, cosine))
    wa, wb = math.sin((1-fraction)*angle)/math.sin(angle), math.sin(fraction*angle)/math.sin(angle)
    return unit(tuple(wa*x+wb*y for x, y in zip(a, b)))


def evaluate(keys, frame, quat=False):
    assert keys
    if frame <= keys[0][0]:
        return tuple(keys[0][1:])
    for index in range(1, len(keys)):
        if keys[index][0] >= frame:
            before, after = keys[index-1], keys[index]
            fraction = (frame-before[0])/(after[0]-before[0])
            if quat:
                return slerp(before[1:], after[1:], fraction)
            return tuple(x+(y-x)*fraction for x, y in zip(before[1:], after[1:]))
    return tuple(keys[-1][1:])


def poses(anim, frame):
    return {bone: [evaluate(keys, frame, channel == 1) for channel, keys in enumerate(channels)]
            for bone, channels in anim['tracks'].items()}


def mesh_rotations(pose, bones):
    rotations = {}
    for bone in bones:
        name, parent = bone['Name'], bone['ParentIndex']
        local = pose[name][1]
        rotations[name] = unit(local) if parent < 0 else multiply(rotations[bones[parent]['Name']], local)
    return rotations


def verify(repair, archive):
    report = json.loads((repair/'repair-report.json').read_text())
    assert not report['failures']
    sources = list((archive/'UEFormat/Base').rglob('*.uasset.json'))
    source_by_name = {path.name.removesuffix('.uasset.json'): path for path in sources}
    skeleton_path = next((archive/'UEFormat/Base').rglob('girl013b_wp04a_001_aim_shoot_add.uasset.*.skeleton.json'))
    skeleton = json.loads(skeleton_path.read_text())['ReferenceSkeleton']
    bones, rest = skeleton['FinalRefBoneInfo'], skeleton['FinalRefBonePose']
    parent_scales = []
    for index, bone in enumerate(bones):
        parent, scale = bone['ParentIndex'], [1.0, 1.0, 1.0]
        while parent >= 0:
            scale = [scale[axis]*rest[parent]['Scale3D'][label] for axis, label in enumerate('XYZ')]
            parent = bones[parent]['ParentIndex']
        parent_scales.append(scale)
    results = []
    for record in report['results']:
        name = record['name']
        raw = read_anim(repair/name/(name+'.raw-delta.ueanim'))
        source = next(item for item in json.loads(source_by_name[name].read_text()) if item['Type'] == 'AnimSequence')['Properties']
        assert raw['additive'] == {'AAT_LocalSpaceBase': 1, 'AAT_RotationOffsetMeshSpace': 2}[source['AdditiveAnimType']]
        assert raw['base_type'] == {'ABPT_AnimScaled': 2, 'ABPT_AnimFrame': 3}[source['RefPoseType']]
        assert len(raw['tracks']) == len(bones) == 415
        assert raw['frames'] == source['NumFrames']
        if raw['frames'] > 1:
            assert abs((raw['frames']-1)/raw['fps']-source['SequenceLength']) < 1e-5
        result = {'name': name, 'status': record['status'], 'raw_metadata_matches_source': True}
        if record['status'] == 'raw_delta_only':
            result['reason'] = record['reason']
            results.append(result)
            continue
        full = read_anim(repair/name/(name+'.reference-reconstructed.ueanim'))
        base_name = record['baseAsset'].rsplit('.', 1)[-1]
        base = read_anim(source_by_name[base_name].with_suffix('').with_suffix('.ueanim'))
        assert full['additive'] == full['base_type'] == 0
        assert full['frames'] == raw['frames']
        maxima = {'position_cm': 0, 'rotation_degrees': 0, 'scale': 0}
        for frame in range(raw['frames']):
            base_frame = (frame/(raw['frames']-1)*(base['frames']-1) if raw['frames'] > 1 else 0) if raw['base_type'] == 2 else raw['base_frame']
            base_pose, raw_pose, full_pose = poses(base, base_frame), poses(raw, frame), poses(full, frame)
            base_mesh = mesh_rotations(base_pose, bones)
            full_mesh = mesh_rotations(full_pose, bones)
            for index, bone in enumerate(bones):
                name_bone = bone['Name']
                actual = full_pose[name_bone]
                basis, delta = base_pose[name_bone], raw_pose[name_bone]
                translation = [basis[0][axis]+delta[0][axis]*parent_scales[index][axis] for axis in range(3)]
                scale = [basis[2][axis]*(1+delta[2][axis]) for axis in range(3)]
                expected_rotation = multiply(delta[1], base_mesh[name_bone] if raw['additive'] == 2 else basis[1])
                rotation = full_mesh[name_bone] if raw['additive'] == 2 else unit(actual[1])
                angle = math.degrees(2*math.acos(min(1.0, abs(sum(x*y for x, y in zip(rotation, expected_rotation))))))
                values = {'position_cm': math.dist(actual[0], translation), 'rotation_degrees': angle,
                          'scale': max(abs(x-y) for x, y in zip(actual[2], scale))}
                for key, value in values.items():
                    assert math.isfinite(value)
                    maxima[key] = max(maxima[key], value)
                assert all(math.isfinite(value) for channels in actual for value in channels)
                assert min(abs(value) for value in actual[2]) > 1e-5
        result['every_key_maximum_errors_against_archived_base'] = maxima
        # The old exporter drops unchanged consecutive keys. Sampling that sparse
        # archive at fractional frames can differ slightly from the compressed
        # original sampled by the repair executable; retain measured errors.
        result['success'] = maxima['position_cm'] < 0.002 and maxima['rotation_degrees'] < 0.1 and maxima['scale'] < 0.001
        results.append(result)
    return {'success': all(item.get('success', True) for item in results), 'clips': results,
            'method': 'Independent stdlib parser and double-precision quaternion math; every reconstructed key compared with original ordinary base UEAnim from archive',
            'limits': {'position_cm': 0.002, 'rotation_degrees': 0.1, 'scale': 0.001},
            'reference_resampling_note': 'Original archive omits repeated constant keys; fractional-frame interpolation can differ slightly from sampling the original compressed base directly',
            'visual_validation': 'Not performed', 'archive': str(archive), 'repair': str(repair)}


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--repair', type=Path, required=True)
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    options = parser.parse_args()
    validation = verify(options.repair.resolve(), options.archive.resolve())
    options.out.write_text(json.dumps(validation, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'success': validation['success'], 'clips': len(validation['clips'])}))
    raise SystemExit(0 if validation['success'] else 1)
