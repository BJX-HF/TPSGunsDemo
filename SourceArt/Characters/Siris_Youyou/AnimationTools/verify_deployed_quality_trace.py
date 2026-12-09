"""Compare persisted runtime layers with their selected candidate under identical stimuli."""
import argparse
import hashlib
import json
import math
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', type=int, choices=[2, 3], required=True)
    args = parser.parse_args()
    out = Path(__file__).resolve().parents[4] / 'Saved/SirisAnimationReview_20261209'
    candidate = 'extended-candidate-v2.json' if args.version == 2 else 'extended-v3.json'
    deployed = f'deployed-extended-v{args.version}.json'
    candidate_root = f'/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/LayersV{args.version}'
    runtime_root = '/Game/Characters/Siris_Youyou/Animations/SnowbreakLayers'
    report = {'success': False, 'errors': [], 'candidate_version': args.version, 'numeric_tolerance': 0.0001,
              'scope': 'All captured pose, curve, state, transition and stimulus fields; only the expected layer-class namespace is normalized.',
              'visual_inspection_performed': False, 'input_sha256': {}, 'numeric_values_checked': 0,
              'maximum_numeric_difference': 0.0, 'maximum_difference_path': None}
    def read(name):
        raw = (out / name).read_bytes()
        report['input_sha256'][name] = hashlib.sha256(raw).hexdigest()
        return json.loads(raw.decode('utf-8-sig'))
    a, b = read(candidate), read(deployed)
    if not (a.get('success') is True and b.get('success') is True and
            a.get('layer_root') == candidate_root and b.get('layer_root') == runtime_root):
        raise RuntimeError('Successful candidate and default runtime traces required')
    def mismatch(path, left, right):
        if len(report['errors']) < 30:
            report['errors'].append({'path': path, 'candidate': left, 'deployed': right})
    def compare(left, right, path):
        if isinstance(left, dict) and isinstance(right, dict):
            if left.keys() != right.keys():
                mismatch(path, sorted(left), sorted(right))
                return
            for key in left:
                compare(left[key], right[key], path + '/' + key)
        elif isinstance(left, list) and isinstance(right, list):
            if len(left) != len(right):
                mismatch(path + '/length', len(left), len(right))
                return
            for index, (x, y) in enumerate(zip(left, right)):
                compare(x, y, path + '/' + str(index))
        elif type(left) in (int, float) and type(right) in (int, float):
            report['numeric_values_checked'] += 1
            difference = abs(left - right)
            if difference > report['maximum_numeric_difference']:
                report['maximum_numeric_difference'] = difference
                report['maximum_difference_path'] = path
            if not (math.isfinite(left) and math.isfinite(right)) or difference > report['numeric_tolerance']:
                mismatch(path, left, right)
        elif isinstance(left, str) and isinstance(right, str):
            if left.replace(candidate_root, runtime_root) != right:
                mismatch(path, left, right)
        elif type(left) is not type(right) or left != right:
            mismatch(path, left, right)
    compare(a, b, '')
    report['success'] = not report['errors']
    (out / 'deployed-trace-equivalence.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))
    if not report['success']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
