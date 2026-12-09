"""Apply verified candidate references to the two existing Siris Lyra layers only."""
import importlib.util
import json
from pathlib import Path
import unreal

spec=importlib.util.spec_from_file_location('quality_contract',Path(__file__).with_name('animation_quality_deployment_contract.py'))
G=importlib.util.module_from_spec(spec)
spec.loader.exec_module(G)
D=G.D
root=Path(unreal.Paths.project_dir()).resolve()
out=root/'Saved/SirisAnimationReview_20261209'
def read(name):
    return json.loads((out/name).read_text(encoding='utf-8-sig'))

def main():
    version=G.requested_version()
    report={'success':False,'errors':[],'modified_assets':[],'candidate_version':version,
            'layer_snapshots_before':{},'stage':'prerequisites',
            'scope':'Only two existing Siris concrete layer CDO animation references; Lyra architecture unchanged.'}
    try:
        preparation,gate_hashes=G.prerequisites(version)
        report['prerequisite_sha256']=gate_hashes
        for item in read('Backup/manifest.json')['files']:
            if D.sha256(root/item['path'])!=item['sha256']:
                raise RuntimeError('Deployed asset changed since review baseline: '+item['path'])
        for path,record in preparation['assets'].items():
            if D.sha256(D.asset_file(path))!=record['sha256']:
                raise RuntimeError('Candidate changed after preparation: '+path)
        protected={p:D.sha256(D.asset_file(p)) for p in [D.PART,*D.WEAPONS,
            '/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base',
            '/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase']}
        report['protected_assets_before']=protected
        replacements={D.object_path(x['previous_deployed']):D.load(x['candidate'],unreal.AnimSequence) for x in preparation['clips']}
        report['stage']='validate_layer_configuration'
        layers=[]
        # Validate every reference before mutating either layer.
        for item in preparation['layers']:
            current=D.load(item['source'],unreal.AnimBlueprint)
            candidate=D.load(item['candidate'],unreal.AnimBlueprint)
            before_snapshot=G.layer_snapshot(current)
            proposed_snapshot=G.layer_snapshot(candidate)
            G.require(before_snapshot['local_animation_node_count']==proposed_snapshot['local_animation_node_count']==0,'Unexpected local animation graph')
            G.require(before_snapshot['exposed_graph_inventory']==proposed_snapshot['exposed_graph_inventory'],'Candidate graph inventory changed')
            G.require(before_snapshot['configuration']==proposed_snapshot['configuration'] and
                      before_snapshot['unreadable_properties']==proposed_snapshot['unreadable_properties'],'Non-reference candidate configuration changed')
            if unreal.BlueprintEditorLibrary.get_blueprint_parent_class(current)!=unreal.BlueprintEditorLibrary.get_blueprint_parent_class(candidate):
                raise RuntimeError('Lyra parent mismatch')
            old=D.cdo_reference_properties(current)
            proposed=D.cdo_reference_properties(candidate)
            G.require(set(old)==set(proposed),'Unexpected reference property set')
            for name,value in old.items():
                expected=D.references(D.replace_value(value,replacements))
                if name not in proposed or D.references(proposed[name])!=expected:
                    raise RuntimeError('Unexpected candidate reference difference: '+name)
            report['layer_snapshots_before'][item['source']]=before_snapshot
            layers.append((current,old,proposed_snapshot))
        (out/'quality-deployment.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
        report['stage']='apply_layers'
        for current,old,proposed_snapshot in layers:
            cdo=unreal.get_default_object(current.generated_class())
            for name,value in old.items():
                cdo.set_editor_property(name,D.replace_value(value,replacements))
            D.compile_blueprint(current)
            unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
            G.require(G.layer_snapshot(current)==proposed_snapshot,'Applied CDO differs from candidate')
            if not unreal.EditorAssetLibrary.save_loaded_asset(current,False):
                raise RuntimeError('Failed to save layer')
            report['modified_assets'].append({'path':D.package(current),'sha256':D.sha256(D.asset_file(D.package(current)))})
        if any(D.sha256(D.asset_file(p))!=h for p,h in protected.items()):
            raise RuntimeError('Protected architecture/routing changed')
        report['success']=True
        report['stage']='complete'
        report['protected_assets_unchanged']=protected
        print('SIRIS_QUALITY_LAYERS_APPLIED')
    except Exception as exc:
        report['errors'].append(repr(exc))
        raise
    finally:
        (out/'quality-deployment.json').write_text(json.dumps(report,indent=2),encoding='utf-8')

if __name__=='__main__':
    main()
