"""Pure-Python immutable candidate evidence for background UE process runners."""
import hashlib
import json
from pathlib import Path


def sha256(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def snapshot(root, version):
    root = Path(root).resolve()
    review = root / 'Saved/SirisAnimationReview_20261209'
    name = 'quality-candidate-preparation.json' if version == 2 else f'quality-candidate-preparation-v{version}.json'
    path = review / name
    prepared = json.loads(path.read_text(encoding='utf-8-sig'))
    if prepared.get('success') is not True or prepared.get('errors') or prepared.get('version') != version:
        raise RuntimeError('Cannot bind unsuccessful or different preparation version')
    base = '/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/'
    allowed = (base + f'CandidatesV{version}/', base + f'LayersV{version}/')
    assets = prepared['assets']
    expected = {x['candidate'] for x in prepared['clips'] + prepared['layers']}
    if len(assets) != 19 or set(assets) != expected or any(not p.startswith(allowed) for p in assets):
        raise RuntimeError('Unexpected version-bound candidate asset set')
    hashes = {}
    for package, record in assets.items():
        filename = (root / 'Content' / (package[len('/Game/'):] + '.uasset')).resolve()
        if not filename.is_relative_to(root / 'Content'):
            raise RuntimeError('Candidate path escapes project Content')
        hashes[package] = sha256(filename)
        if hashes[package] != record['sha256']:
            raise RuntimeError('Candidate differs from preparation: ' + package)
    return {'version': version, 'preparation_path': str(path), 'preparation_sha256': sha256(path),
            'candidate_sha256': hashes}


def output_evidence(path, started_timestamp):
    path = Path(path).resolve()
    if not path.is_file():
        return {'path': str(path), 'exists': False, 'fresh': False}
    return {'path': str(path), 'exists': True, 'sha256': sha256(path),
            'mtime': path.stat().st_mtime, 'fresh': path.stat().st_mtime >= started_timestamp - 1.0}
