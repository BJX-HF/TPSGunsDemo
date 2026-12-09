"""Shared read-only version/hash gates and CDO snapshots for quality deployment."""
import importlib.util
import json
import re
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location('quality_deploy_helpers', Path(__file__).with_name('deploy_snowbreak_animation_layers.py'))
D = importlib.util.module_from_spec(spec)
spec.loader.exec_module(D)
ROOT = Path(unreal.Paths.project_dir()).resolve()
OUT = ROOT / 'Saved/SirisAnimationReview_20261209'
DELEGATES = {
    'OnMontageBlendingOut': 'OnMontageBlendingOutStartedMCDelegate',
    'OnMontageBlendedIn': 'OnMontageBlendedInEndedMCDelegate',
    'OnMontageStarted': 'OnMontageStartedMCDelegate',
    'OnMontageEnded': 'OnMontageEndedMCDelegate',
    'OnAllMontageInstancesEnded': 'OnAllMontageInstancesEndedMCDelegate',
    'OnMontageSectionChanged': 'OnMontageSectionChangedMCDelegate',
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def read(name):
    return json.loads((OUT / name).read_text(encoding='utf-8-sig'))


def successful(report, name):
    require(report.get('success') is True and not report.get('errors'), 'Unsuccessful prerequisite: ' + name)


def requested_version():
    command = unreal.SystemLibrary.get_command_line()
    require(unreal.SystemLibrary.get_engine_version().startswith('5.9.0-60738873'), 'Requires project UE 5.9.0 build 60738873')
    require(all(x in command.lower() for x in ['-run=pythonscript', '-unattended', '-nullrhi']), 'Requires unattended background commandlet')
    matches = re.findall(r'(?:^|\s)-SirisQualityVersion=(\d+)(?=\s|$)', command, re.I)
    require(len(matches) == 1 and int(matches[0]) >= 2, 'Explicit -SirisQualityVersion=2 (or newer) is required')
    return int(matches[0])


def prerequisites(version, after_deployment=False):
    """Validate the selected current report version; never silently choose V1."""
    layer_root = '/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/LayersV' + str(version)
    clip_root = '/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/CandidatesV' + str(version) + '/'
    prep_name = 'quality-candidate-preparation.json' if version == 2 else 'quality-candidate-preparation-v' + str(version) + '.json'
    verify_name = 'candidate-verification.json' if version == 2 else 'candidate-verification-v' + str(version) + '.json'
    extended_name = 'extended-candidate-v2.json' if version == 2 else 'extended-v' + str(version) + '.json'
    process_name = 'StopSweep/v' + str(version) + '-processes.json'
    comparison_name = 'StopSweep/comparison-v' + str(version) + '-stock-v' + str(version-1) + '.json'
    prep, verified, extended = read(prep_name), read(verify_name), read(extended_name)
    for name, report in [(prep_name, prep), (verify_name, verified), (extended_name, extended)]:
        successful(report, name)
    require(prep.get('version') == version, 'Preparation version mismatch')
    clips, layers = prep['clips'], prep['layers']
    require(len(clips) == 17 and len(layers) == 2, 'Requires 17 clips and two layers')
    require(len({x['previous_deployed'] for x in clips}) == 17, 'Duplicate original replacement slots')
    require({x['source'] for x in layers} == set(D.LAYER_DESTINATIONS.values()), 'Unexpected runtime layer destinations')
    require({x['kind'] for x in layers} == {'rifle', 'unarmed'}, 'Missing concrete layer style')
    require(all(D.LAYER_DESTINATIONS[x['kind']] == x['source'] for x in layers), 'Concrete layer style/destination mismatch')
    require(all(x['candidate'].startswith(clip_root) for x in clips), 'Candidate clip version mismatch')
    require(all(x['candidate'] == layer_root + '/' + x['source'].rsplit('/', 1)[-1] for x in layers), 'Candidate layer version mismatch')
    assets = {x['candidate'] for x in clips + layers}
    require(len(assets) == 19 and set(prep['assets']) == assets, 'Unexpected candidate asset set')
    require({x['asset'] for x in verified['clips']} == {x['candidate'] for x in clips}, 'Verification clip set mismatch')
    require(len(verified['clips']) == 17 and len(verified['layers']) == 2, 'Duplicate or incomplete verification rows')
    require(all(x.get('success') is True for x in verified['clips']), 'Clip verification failed')
    require({(x['source'], x['candidate']) for x in verified['layers']} == {(x['source'], x['candidate']) for x in layers}, 'Verification layer set mismatch')
    require(all(x.get('passed') is True for x in verified['checks']), 'Independent verification contains failed checks')
    sampled = {str(Path(x['path']).resolve()): x['sha256'] for x in verified['sampled_files']}
    for path, record in prep['assets'].items():
        filename = D.asset_file(path)
        require(D.sha256(filename) == record['sha256'], 'Candidate changed after preparation: ' + path)
        require(sampled.get(str(filename.resolve())) == record['sha256'], 'Verification sampled different candidate content: ' + path)
    source_files = {D.asset_file(x['source']).resolve() for x in layers}
    for filename, digest in {**prep['protected_input_hashes'], **prep['configuration_hashes']}.items():
        if after_deployment and Path(filename).resolve() in source_files:
            continue
        require(D.sha256(Path(filename)) == digest, 'Protected input changed: ' + filename)
    expected_classes = {D.object_path(x['candidate']) + '_C' for x in layers}
    expected_evidence = {'version': version, 'preparation_path': str((OUT/prep_name).resolve()),
        'preparation_sha256': D.sha256(OUT/prep_name),
        'candidate_sha256': {path: item['sha256'] for path, item in prep['assets'].items()}}
    def valid_process_evidence(process, report_name):
        require(process.get('candidate_evidence_before') == expected_evidence and
                process.get('candidate_evidence_after') == expected_evidence and
                process.get('candidate_evidence_unchanged') is True and not process.get('evidence_error'),
                'Process did not capture the current unchanged candidate content: ' + report_name)
        output = process.get('output_evidence', {})
        require(output.get('exists') is True and output.get('fresh') is True and
                Path(output.get('path', '')).resolve() == (OUT/report_name).resolve() and
                output.get('sha256') == D.sha256(OUT/report_name), 'Process output content mismatch: ' + report_name)
    def valid_runs(trace, label):
        require(trace.get('layer_root') == layer_root and trace.get('stock_layers') is False, 'Wrong layer root: ' + label)
        require({x['layer_class'] for x in trace['runs']} == expected_classes, 'Wrong concrete classes: ' + label)
        require({x['style'] for x in trace['runs']} == {'Rifle', 'Unarmed'}, 'Missing style: ' + label)
        require(len(trace['runs']) == 2, 'Duplicate style traces: ' + label)
        require(all(x.get('finite_observations') is True and x.get('missing_bone_samples') == 0 for x in trace['runs']), 'Invalid bone observations: ' + label)
    valid_runs(extended, 'extended')
    require(extended.get('extended_review') is True and extended.get('only_stop_phase') is False, 'Not an extended review')
    processes = read(process_name)
    require(len(processes) == 7 and {round(float(x['phase_offset']), 3) for x in processes} == {i/10 for i in range(7)}, 'Incomplete phase process records')
    for process in processes:
        require(process.get('exit_code') == 0 and process.get('success') is True, 'Failed stop process')
        index = round(float(process['phase_offset'])*10)
        name = 'StopSweep/v' + str(version) + '-' + str(index) + '.json'
        require(Path(process['report']).resolve() == (OUT/name).resolve(), 'Phase process report path mismatch')
        trace = read(name)
        if version >= 3:
            require(process.get('version') == version and process.get('layer_root') == layer_root, 'Phase process version mismatch')
            valid_process_evidence(process, name)
        successful(trace, name)
        valid_runs(trace, name)
        require(trace.get('only_stop_phase') is True and abs(float(trace['stop_phase_offset_seconds'])-index/10) < 1e-6, 'Wrong stop phase stimulus')
        require(all(x.get('longest_stable_cycle_seconds', {}).get('phase_forward', 0) >= .5
                    for x in trace['runs']), 'No stable Cycle before Stop')
    comparison = read(comparison_name)
    require(comparison.get('all_comparison_captures_valid') is True and comparison.get('identical_phase_coverage') is True, 'Invalid phase comparison')
    require(set(comparison['traces']) == {'stock', 'v'+str(version-1), 'v'+str(version)} and
            all(len(phases) == 7 for phases in comparison['traces'].values()), 'Comparison must contain stock and both complete requested versions')
    def input_path(filename):
        path = Path(filename)
        return path.resolve() if path.is_absolute() else (ROOT/path).resolve()
    for filename, digest in comparison['input_sha256'].items():
        require(D.sha256(input_path(filename)) == digest, 'Stale comparison trace: ' + filename)
    # Bind all seven selected process reports to the comparison, not merely any
    # old traces with a successful report header.
    comparison_inputs = {str(input_path(p)): h for p, h in comparison['input_sha256'].items()}
    for index in range(7):
        p = OUT / ('StopSweep/v'+str(version)+'-'+str(index)+'.json')
        require(comparison_inputs.get(str(p.resolve())) == D.sha256(p), 'Requested phase is absent from comparison')
    names = [prep_name, verify_name, extended_name, process_name, comparison_name]
    if version >= 3:
        for stage in ['prepare', 'verify', 'extended']:
            name = stage + '-v' + str(version) + '-process.json'
            process = read(name)
            require(process.get('exit_code') == 0 and process.get('version') == version and
                    process.get('stage') == stage, 'Failed or mismatched prerequisite process: ' + name)
            if stage == 'extended':
                valid_process_evidence(process, extended_name)
            elif stage == 'verify' and 'candidate_evidence_before' in process:
                valid_process_evidence(process, verify_name)
            names.append(name)
    return prep, {name: D.sha256(OUT/name) for name in names}


def canonical_value(value):
    # Verify numeric/bool members even inside structures containing references.
    if isinstance(value, unreal.AnimationAsset):
        return '<animation-reference>'
    if isinstance(value, unreal.StructBase):
        return D.ANIMATION_PATH.sub("'<animation-reference>'", value.export_text())
    if isinstance(value, (unreal.Array, list, tuple)):
        return [canonical_value(x) for x in value]
    if isinstance(value, unreal.Object):
        return value.get_path_name()
    return str(value)


def layer_snapshot(blueprint):
    cdo = unreal.get_default_object(blueprint.generated_class())
    configuration, unreadable = {}, []
    for name in sorted(set(D.property_names(blueprint)) | {'root_motion_mode'}):
        try:
            value = cdo.get_editor_property(name)
        except Exception:
            require(name != 'root_motion_mode', 'Required root motion policy is unreadable')
            unreadable.append(name)
            continue
        if name in DELEGATES:
            expected = getattr(unreal, DELEGATES[name], None)
            require(expected is not None and type(value) is expected and not value.is_bound(), 'Unexpected montage delegate: ' + name)
            configuration[name] = {'delegate_type': DELEGATES[name], 'is_bound': False}
        else:
            configuration[name] = canonical_value(value)
    graphs = {}
    for name in ['ubergraph_pages', 'function_graphs', 'macro_graphs', 'delegate_signature_graphs']:
        try:
            graphs[name] = sorted(str(graph.get_name()) for graph in blueprint.get_editor_property(name))
        except Exception:
            graphs[name] = None
    parent = unreal.BlueprintEditorLibrary.get_blueprint_parent_class(blueprint)
    return {'parent': parent.get_path_name(),
            'local_animation_node_count': len(blueprint.get_nodes_of_class(unreal.AnimGraphNode_Base)),
            'exposed_graph_inventory': graphs,
            'configuration': configuration, 'unreadable_properties': unreadable,
            'references': {n: D.references(v) for n, v in D.cdo_reference_properties(blueprint).items()}}
