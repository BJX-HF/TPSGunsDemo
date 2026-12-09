"""Read-only persisted layer verification after an explicit quality deployment.

UE 5.9.0 commandlet: -run=pythonscript -unattended -nullrhi
-SirisQualityVersion=2 (or newer). No save, compile, import or asset mutations.
"""
import importlib.util
import json
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location('quality_contract', Path(__file__).with_name('animation_quality_deployment_contract.py'))
G = importlib.util.module_from_spec(spec)
spec.loader.exec_module(G)
D, ROOT, OUT = G.D, G.ROOT, G.OUT


def main():
    version = G.requested_version()
    report = {'success': False, 'errors': [], 'checks': [], 'layers': [],
              'candidate_version': version, 'read_only': True, 'visual_inspection_performed': False,
              'scope': 'Persisted concrete Lyra layer CDO references/configuration, protected routing and original/candidate asset hashes.'}
    initial_hashes = {}
    def check(ok, name, detail=None):
        record = {'passed': bool(ok), 'check': name}
        if detail is not None:
            record['detail'] = detail
        report['checks'].append(record)
        if not ok:
            report['errors'].append(record)
    def hash_file(filename):
        filename = Path(filename).resolve()
        digest = D.sha256(filename)
        initial_hashes.setdefault(str(filename), digest)
        return digest
    def load(path):
        hash_file(D.asset_file(path))
        return D.load(path, unreal.AnimBlueprint)
    try:
        preparation, gate_hashes = G.prerequisites(version, after_deployment=True)
        deployment = G.read('quality-deployment.json')
        G.successful(deployment, 'quality-deployment.json')
        G.require(deployment.get('candidate_version') == version, 'Deployment version mismatch')
        G.require(deployment.get('prerequisite_sha256') == gate_hashes, 'Deployment prerequisites changed after applying')
        report['prerequisite_sha256'] = gate_hashes
        sources = {x['source'] for x in preparation['layers']}
        source_files = {D.asset_file(path).resolve() for path in sources}
        check({x['path'] for x in deployment['modified_assets']} == sources, 'Only the two requested runtime layers were deployed')
        for item in deployment['modified_assets']:
            check(hash_file(D.asset_file(item['path'])) == item['sha256'], 'Persisted deployment hash: ' + item['path'])
        for item in preparation['layers']:
            actual = load(item['source'])
            candidate = load(item['candidate'])
            current, expected = G.layer_snapshot(actual), G.layer_snapshot(candidate)
            before = deployment['layer_snapshots_before'][item['source']]
            check('BS_UP_TO_DATE' in str(actual.status), 'Deployed layer compiled: ' + item['kind'])
            check(current['references'] == expected['references'], 'Every persisted CDO animation reference equals selected candidate: ' + item['kind'])
            check(current['parent'] == expected['parent'] == before['parent'], 'Lyra parent unchanged: ' + item['kind'])
            check(current['local_animation_node_count'] == expected['local_animation_node_count'] == before['local_animation_node_count'] == 0,
                  'No new local animation graph nodes: ' + item['kind'])
            check(current['exposed_graph_inventory'] == expected['exposed_graph_inventory'] == before['exposed_graph_inventory'],
                  'Exposed graph inventory unchanged: ' + item['kind'], current['exposed_graph_inventory'])
            check(current['configuration'] == expected['configuration'] == before['configuration'],
                  'All readable non-reference configuration preserved, including members inside reference structs: ' + item['kind'])
            check(current['unreadable_properties'] == expected['unreadable_properties'] == before['unreadable_properties'],
                  'Property readability unchanged: ' + item['kind'])
            report['layers'].append({**item, 'snapshot': current})
        originals = []
        for item in G.read('Backup/manifest.json')['files']:
            filename = (ROOT/item['path']).resolve()
            if filename in source_files:
                continue
            check(hash_file(filename) == item['sha256'], 'Original pre-review animation retained: ' + item['path'])
            originals.append(item['path'])
        check(len(originals) == 17, 'All 17 original animations remain byte-identical')
        expected_originals = {D.asset_file(item['previous_deployed']).resolve() for item in preparation['clips']}
        check(expected_originals == {(ROOT/path).resolve() for path in originals}, 'Backup originals match all replacement source slots')
        for path, record in preparation['assets'].items():
            check(hash_file(D.asset_file(path)) == record['sha256'], 'Selected candidate hash retained: ' + path)
        protected_required = {D.PART, *D.WEAPONS,
            '/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base',
            '/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase'}
        protected = deployment['protected_assets_before']
        check(set(protected) == protected_required, 'Character part, weapons and shared Lyra bases all protected')
        for path, digest in protected.items():
            check(hash_file(D.asset_file(path)) == digest, 'Routing/architecture unchanged: ' + path)
        for filename, digest in preparation['protected_input_hashes'].items():
            if Path(filename).resolve() not in source_files:
                check(hash_file(filename) == digest, 'Other preparation input preserved: ' + filename)
    except Exception as exc:
        report['errors'].append({'exception': repr(exc)})
    finally:
        for filename, digest in initial_hashes.items():
            check(D.sha256(Path(filename)) == digest, 'Verifier did not mutate asset: ' + filename)
        report['observed_asset_sha256'] = initial_hashes
        report['success'] = not report['errors']
        (OUT/'quality-deployment-verification.json').write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf-8')
    if not report['success']:
        raise RuntimeError('Quality deployment verification failed; see quality-deployment-verification.json')
    print('SIRIS_QUALITY_DEPLOYMENT_VERIFIED version=' + str(version))


if __name__ == '__main__':
    main()
