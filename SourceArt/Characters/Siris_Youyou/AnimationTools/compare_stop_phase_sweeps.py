"""Compare captured Cycle-to-Stop upper-body motion across identical stimuli.

Input manifest: {"stock": {"0.0": "path.json", ...}, "v1": {...}, "v2": {...}}.
Only reads traces; does not launch Unreal or modify assets. Relative hand/chest
rotation separates arm-pose changes from pelvis/torso movement. The comparison
is diagnostic, not a replacement for final user-visible animation acceptance.
"""
import argparse
import hashlib
import json
from pathlib import Path

from select_upper_gait_cycle import angle, inverse, mul


def percentile(values, fraction):
    if not values:
        return None
    values = sorted(values)
    position = (len(values)-1)*fraction
    left = int(position)
    return values[left] + (values[min(left+1, len(values)-1)]-values[left])*(position-left)


def weights(frame):
    machines = [m for m in frame['state_machines'] if m['machine'] == 'LocomotionSM']
    if len(machines) != 1:
        raise ValueError('Expected one LocomotionSM')
    return machines[0]['weights']


def pose(frame, bone, relative=False):
    component = frame['source_bones'][bone]['component']
    q = component['quaternion_xyzw']
    if relative:
        chest = frame['source_bones']['spine_03']['component']['quaternion_xyzw']
        q = mul(inverse(chest), q)
    return q


def summarize(run):
    frames = run['frames']
    overlap = [i for i, frame in enumerate(frames)
               if weights(frame).get('Cycle', 0) > 1e-5 and weights(frame).get('Stop', 0) > 1e-5]
    # Split episodes so independently tested stops are never collapsed together.
    episodes = []
    for index in overlap:
        if not episodes or index != episodes[-1][-1]+1:
            episodes.append([])
        episodes[-1].append(index)
    results = []
    for episode in episodes:
        start, end = episode[0], episode[-1]
        stable = 0.0
        cursor = start-1
        while cursor > 0 and weights(frames[cursor]).get('Cycle', 0) > .99:
            stable += frames[cursor]['time_seconds']-frames[cursor-1]['time_seconds']
            cursor -= 1
        metrics = {}
        for bone in ('spine_03', 'hand_l', 'hand_r'):
            for relative in ((False,) if bone == 'spine_03' else (False, True)):
                samples = []
                # Include the last overlap -> pure Stop step to catch its edge.
                for index in range(max(1, start), min(end+2, len(frames))):
                    before, after = frames[index-1], frames[index]
                    dt = after['time_seconds']-before['time_seconds']
                    if dt <= 0:
                        raise ValueError('Non-positive sample interval')
                    step = angle(pose(before, bone, relative), pose(after, bone, relative))
                    speed = step/dt
                    samples.append({'frame': after['frame'], 'degrees_s': speed, 'degrees_step': step})
                key = bone + ('_relative_spine_03' if relative else '_component')
                peak = max(samples, key=lambda x: x['degrees_s'])
                metrics[key] = {'count': len(samples), 'p95_degrees_s': percentile([s['degrees_s'] for s in samples], .95),
                                'max_degrees_s': peak['degrees_s'], 'peak_frame': peak['frame'],
                                'max_degrees_step': max(s['degrees_step'] for s in samples), 'samples': samples}
        results.append({'first_frame': frames[start]['frame'], 'last_frame': frames[end]['frame'],
                        'stimulus': frames[start]['stimulus'], 'prior_stable_cycle_seconds': stable,
                        'stable_cycle_requirement_met': stable >= .5-1e-5, 'metrics': metrics})
    stimulus_keys = ('frame', 'time_seconds', 'stimulus', 'velocity_cm_s', 'acceleration_cm_s2',
                     'actor_yaw_degrees', 'movement_mode', 'ground_distance_cm')
    payload = [{key: f[key] for key in stimulus_keys} for f in frames]
    signature = hashlib.sha256(json.dumps(payload, sort_keys=True).encode('utf-8')).hexdigest()
    return {'style': run['style'], 'stimulus_sha256': signature, 'episodes': results,
            'valid_stop_capture': bool(results) and all(e['stable_cycle_requirement_met'] for e in results),
            'finite_observations': run.get('finite_observations'),
            'missing_bone_samples': run.get('missing_bone_samples')}


def compare(manifest):
    inputs, traces = {}, {}
    for variant, phases in manifest.items():
        traces[variant] = {}
        for phase, filename in phases.items():
            path = Path(filename)
            raw = path.read_bytes()
            inputs[str(path)] = hashlib.sha256(raw).hexdigest()
            data = json.loads(raw.decode('utf-8-sig'))
            if not data.get('success') or data.get('errors'):
                raise ValueError(f'Unsuccessful trace: {path}')
            traces[variant][phase] = {r['style']: summarize(r) for r in data['runs']}
    baseline = 'stock' if 'stock' in traces else next(iter(traces))
    comparisons, worst = [], {}
    for variant, phases in traces.items():
        if variant == baseline:
            continue
        for phase, styles in phases.items():
            for style, result in styles.items():
                original = traces[baseline].get(phase, {}).get(style)
                compatible = original is not None and result['stimulus_sha256'] == original['stimulus_sha256']
                record = {'variant': variant, 'phase': phase, 'style': style, 'identical_stimuli': compatible,
                          'valid_stop_capture': result['valid_stop_capture'],
                          'baseline_valid_stop_capture': bool(original and original['valid_stop_capture']),
                          'same_episode_count': bool(original and len(result['episodes']) == len(original['episodes'])),
                          'episodes': []}
                if compatible and len(result['episodes']) == len(original['episodes']):
                    for index, (now, old) in enumerate(zip(result['episodes'], original['episodes'])):
                        metrics = {}
                        for key, measurement in now['metrics'].items():
                            reference = old['metrics'][key]
                            ratio = measurement['max_degrees_s']/max(reference['max_degrees_s'], 1e-9)
                            metrics[key] = {'max_ratio': ratio,
                                            'max_delta_degrees_s': measurement['max_degrees_s']-reference['max_degrees_s'],
                                            'p95_delta_degrees_s': measurement['p95_degrees_s']-reference['p95_degrees_s']}
                            worst_key = variant + '/' + style + '/' + key
                            if worst_key not in worst or ratio > worst[worst_key]['max_ratio']:
                                worst[worst_key] = {'phase': phase, 'episode': index, **metrics[key]}
                        record['episodes'].append(metrics)
                comparisons.append(record)
    envelope = {}
    for variant, phases in traces.items():
        grouped = {}
        for phase, styles in phases.items():
            for style, result in styles.items():
                for episode in result['episodes']:
                    for key, metric in episode['metrics'].items():
                        grouped.setdefault(style + '/' + key, []).extend(
                            [dict(sample, phase=phase) for sample in metric['samples']])
        envelope[variant] = {}
        for key, samples in grouped.items():
            peak = max(samples, key=lambda sample: sample['degrees_s'])
            envelope[variant][key] = {'pooled_sample_count': len(samples),
                'max_degrees_s': peak['degrees_s'], 'max_degrees_step': max(s['degrees_step'] for s in samples),
                'p95_degrees_s': percentile([s['degrees_s'] for s in samples], .95),
                'peak_phase': peak['phase'], 'peak_frame': peak['frame']}
    envelope_comparison = {}
    for variant, metrics in envelope.items():
        if variant == baseline:
            continue
        envelope_comparison[variant] = {}
        for key, metric in metrics.items():
            reference = envelope[baseline][key]
            envelope_comparison[variant][key] = {
                'max_ratio': metric['max_degrees_s']/max(reference['max_degrees_s'], 1e-9),
                'within_baseline_sampled_peak_envelope': metric['max_degrees_s'] <= reference['max_degrees_s'],
                'p95_ratio': metric['p95_degrees_s']/max(reference['p95_degrees_s'], 1e-9)}
    pairwise = {}
    variants = list(envelope)
    for index, variant in enumerate(variants):
        for previous in variants[:index]:
            pairwise[variant + '_vs_' + previous] = {
                key: {'max_delta_degrees_s': metric['max_degrees_s']-envelope[previous][key]['max_degrees_s'],
                      'max_ratio': metric['max_degrees_s']/max(envelope[previous][key]['max_degrees_s'], 1e-9),
                      'p95_delta_degrees_s': metric['p95_degrees_s']-envelope[previous][key]['p95_degrees_s'],
                      'p95_ratio': metric['p95_degrees_s']/max(envelope[previous][key]['p95_degrees_s'], 1e-9)}
                for key, metric in envelope[variant].items()}
    return {'scope': 'Captured source upper-body Cycle-to-Stop angular motion; no visual acceptance claim.',
            'baseline': baseline, 'traces': traces, 'comparisons': comparisons,
            'identical_phase_coverage': all(set(phases) == set(traces[baseline]) for phases in traces.values()),
            'all_comparison_captures_valid': all(c['identical_stimuli'] and c['valid_stop_capture'] and
                c['baseline_valid_stop_capture'] and c['same_episode_count'] for c in comparisons),
            'worst_phase_by_metric': worst, 'input_sha256': inputs,
            'pooled_phase_envelopes': envelope, 'pooled_phase_envelope_comparison': envelope_comparison,
            'pooled_pairwise_comparisons': pairwise,
            'limitations': ['Same stimuli do not guarantee same internal sync phase; this sweep compares the resulting behavior.',
                           'Same-time-offset ratios are diagnostic only: stock and native gaits have different periods. Compare pooled phase envelopes before calling a regression.',
                           'Sampled phase envelopes are bounded evidence and do not prove unsampled phases stay within the envelope.',
                           'Angular velocity is a diagnostic, not an aesthetic pass/fail threshold.',
                           'Source bones do not prove target retarget output or final rendered weapon contact.']}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    report = compare(json.loads(args.manifest.read_text(encoding='utf-8-sig')))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf-8')
    print(str(args.out))
    for key, value in report['worst_phase_by_metric'].items():
        if key.endswith('hand_r_relative_spine_03'):
            print(key, value)


if __name__ == '__main__':
    main()
