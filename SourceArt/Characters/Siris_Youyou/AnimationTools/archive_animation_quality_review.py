"""Archive final background review evidence with source and archive hashes."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(chunk)
    return result.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', type=int, choices=[2, 3], required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[4]
    source = root / 'Saved/SirisAnimationReview_20261209'
    archive = root / 'Docs/SirisYouyouAnimation/Validation/QualityReview-20261209'
    checks = ['quality-deployment.json', 'quality-deployment-verification.json', f'deployed-extended-v{args.version}.json']
    for name in checks:
        report = json.loads((source / name).read_text(encoding='utf-8-sig'))
        if report.get('success') is not True or report.get('errors'):
            raise RuntimeError('Cannot archive an unsuccessful final report: ' + name)
    deployment = json.loads((source / checks[0]).read_text(encoding='utf-8-sig'))
    if deployment.get('candidate_version') != args.version:
        raise RuntimeError('Final deployment version mismatch')
    for stage in ('apply', 'deployment-verify', 'deployed-extended', 'runtime'):
        name = f'{stage}-v{args.version}-process.json'
        record = json.loads((source / name).read_text(encoding='utf-8-sig'))
        if record.get('exit_code') != 0:
            raise RuntimeError('Failed final process: ' + name)
    filenames = set(checks + list(deployment['prerequisite_sha256']))
    filenames.update(['Backup/manifest.json', 'quality-candidate-preparation-v1.json',
                      'quality-candidate-preparation.json', 'candidate-verification-v1.json', 'candidate-verification.json',
                      'BasisProbe/basis-probe-report.json', 'support-trajectory-calibration.json', 'upper-cycle-selection.json',
                      'loop-height-seam-analysis.json', 'loop-height-seam-findings.md', 'support-tail-v2-analysis.json',
                      'support-final-recommendation.md', 'deployed-trace-equivalence.json'])
    if args.version == 3:
        filenames.add('FailedV3Attempt1/archive-manifest.json')
    for pattern in ('*-process.json', '*comparison*.json', 'extended-*.json', 'support-*v3*.json',
                    'support-*v3*.md', 'StopSweep/*.json', '*deployment*.json', 'deployed-*.txt',
                    'RuntimeInitialScopeFailure/*.json', 'RuntimeInitialScopeFailure/runtime-validation.txt'):
        filenames.update(str(p.relative_to(source)) for p in source.glob(pattern))
    for name in ('build.stdout.txt', 'build-target-bones.stdout.txt', 'build-extended.stdout.txt', 'build-runtime-scope.stdout.txt'):
        filenames.add(name)
    manifest = {'candidate_version': args.version, 'visual_inspection_performed': False,
                'scope': 'Background compressed-pose, controlled real animation graph and routing evidence; no player-input or visual acceptance.',
                'files': []}
    filenames = {Path(name).as_posix() for name in filenames}
    for name in filenames:
        if not (source / name).is_file():
            raise FileNotFoundError(source / name)
    for name in sorted(filenames):
        src = source / name
        if not src.is_file():
            raise FileNotFoundError(src)
        compressed = src.stat().st_size > 1024 * 1024
        dest = archive / (name + '.gz' if compressed else name)
        existing = dest.exists()
        if existing:
            if compressed:
                with gzip.open(dest, 'rb') as restored:
                    existing_source_hash = hashlib.sha256(restored.read()).hexdigest()
            else:
                existing_source_hash = digest(dest)
            if existing_source_hash != digest(src):
                raise FileExistsError('Existing archive differs; refusing overwrite: ' + str(dest))
        dest.parent.mkdir(parents=True, exist_ok=True)
        if compressed and not existing:
            with src.open('rb') as incoming, dest.open('wb') as outgoing:
                with gzip.GzipFile(filename='', mode='wb', fileobj=outgoing, mtime=0) as gz:
                    shutil.copyfileobj(incoming, gz)
            with gzip.open(dest, 'rb') as restored:
                restored_hash = hashlib.sha256(restored.read()).hexdigest()
            if restored_hash != digest(src):
                raise RuntimeError('Archive roundtrip mismatch: ' + name)
        elif not existing:
            shutil.copy2(src, dest)
            if digest(src) != digest(dest):
                raise RuntimeError('Archive copy mismatch: ' + name)
        manifest['files'].append({'source': str(src.relative_to(root)), 'source_sha256': digest(src),
                                  'archive': str(dest.relative_to(archive)), 'archive_sha256': digest(dest),
                                  'source_bytes': src.stat().st_size, 'archive_bytes': dest.stat().st_size,
                                  'gzip': compressed})
    manifest['file_count'] = len(manifest['files'])
    archive.mkdir(parents=True, exist_ok=True)
    (archive / 'archive-manifest.json').write_text(json.dumps(manifest, indent=2), encoding='utf-8')
    print(json.dumps({'files': manifest['file_count'], 'archive': str(archive)}))


if __name__ == '__main__':
    main()
