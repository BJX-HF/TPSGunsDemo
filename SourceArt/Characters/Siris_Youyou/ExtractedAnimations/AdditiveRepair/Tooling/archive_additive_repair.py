"""Append an independently hashed AdditiveRepair directory; preserve original files."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil


def digest(path):
    with open('\\\\?\\'+str(path) if os.name == 'nt' else path, 'rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def archive_repair(experiment, archive, tooling):
    target = archive/'AdditiveRepair'
    if target.exists():
        raise FileExistsError('Refusing to overwrite repair archive: '+str(target))
    repair = json.loads((experiment/'repair-report.json').read_text())
    verification = json.loads((experiment/'independent-verification.json').read_text())
    conversion = json.loads((experiment/'FBX/conversion-report.json').read_text())
    assert not repair['failures'] and verification['success']
    assert len(repair['results']) == 17 and len(conversion['clips']) == 11
    original_integrity = json.loads((archive/'archive-integrity.json').read_text())
    original_mismatches = [item['path'] for item in original_integrity['copies']
                           if digest(archive/item['path']) != item['sha256']]
    if original_mismatches:
        raise ValueError('Existing source archive integrity changed: '+str(original_mismatches))
    target.mkdir()
    files = []

    def copy(source, relative):
        destination = target/relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
        expected = digest(source)
        if digest(destination) != expected:
            raise ValueError('Copied SHA256 mismatch: '+str(destination))
        files.append({'path': str(relative), 'source': str(source), 'bytes': destination.stat().st_size,
                      'sha256': expected})

    for source in experiment.rglob('*'):
        if source.is_file():
            copy(source, source.relative_to(experiment))
    source_names = {item['name'] for item in repair['results']}
    base_names = {item['baseAsset'].rsplit('.', 1)[-1] for item in repair['results'] if item.get('baseAsset')}
    original_properties = {path.name.removesuffix('.uasset.json'): path
                           for path in (archive/'UEFormat/Base').rglob('*.uasset.json')}
    for name in sorted(source_names | base_names):
        copy(original_properties[name], Path('OriginalMetadata')/(name+'.uasset.json'))
        if name in base_names-source_names:
            copy(original_properties[name].with_suffix('').with_suffix('.ueanim'), Path('ReferenceBases')/(name+'.ueanim'))
    skeleton = next((archive/'UEFormat/Base').rglob('girl013b_wp04a_001_aim_shoot_add.uasset.*.skeleton.json'))
    copy(skeleton, Path('ReferenceBases')/'girl013b_body01_skm_Skeleton.json')
    for relative in ['SnowbreakAdditiveRepair/Program.cs', 'SnowbreakAdditiveRepair/SnowbreakAdditiveRepair.csproj',
                     'verify_additive_repair.py', 'archive_additive_repair.py']:
        copy(tooling/relative, Path('Tooling')/relative)
    manifest = {'scope': 'Appended repair derivatives; original 217 source AnimSequences remain unchanged',
                'source_experiment': str(experiment), 'raw_delta_count': 17, 'reference_reconstructed_count': 11,
                'unresolved_base_count': 6, 'fbx_count': 11, 'files': files,
                'original_archive_files_verified': len(original_integrity['copies']),
                'original_archive_sha256_mismatches': original_mismatches,
                'algorithm': 'SHA256', 'copied_file_count': len(files),
                'copied_bytes': sum(item['bytes'] for item in files),
                'limitations': ['Raw delta UEAnim requires a consumer that applies additive semantics; the pinned Blender plugin does not.',
                                'Reference-reconstructed UEAnim and FBX are ordinary poses against the declared source reference, not runtime additive layers.',
                                'Self-referencing or recursively additive bases have no fabricated absolute reconstruction.',
                                'No UE asset import, project Content modification, visual preview or game weapon animation replacement was performed.']}
    (target/'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({key: manifest[key] for key in ['copied_file_count', 'copied_bytes', 'raw_delta_count', 'reference_reconstructed_count', 'fbx_count', 'original_archive_files_verified']}))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--experiment', required=True, type=Path)
    parser.add_argument('--archive', required=True, type=Path)
    options = parser.parse_args()
    archive_repair(options.experiment.resolve(), options.archive.resolve(), Path(__file__).resolve().parent)
