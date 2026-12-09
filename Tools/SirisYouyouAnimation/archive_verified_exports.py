"""Copy confirmed source artifacts while retaining working files, and verify every copy by SHA256."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil

parser = argparse.ArgumentParser()
parser.add_argument('--saved', type=Path, required=True)
parser.add_argument('--destination', type=Path, required=True)
options = parser.parse_args()
options.saved = options.saved.resolve()
options.destination = options.destination.resolve()
scopes = [
    ('SirisFreefinUEFormat/Base', 'UEFormat/Base'),
    ('SirisFreefinUEFormat/Props', 'UEFormat/Props'),
    ('SirisFreefinUEFormat/CorrectivePoses', 'UEFormat/CorrectivePoses'),
    ('SirisFreefinRaw/Base', 'Cooked/Base'),
    ('SirisFreefinRaw/Props', 'Cooked/Props'),
    ('SirisFreefinFBX/Locomotion', 'FBX/Locomotion'),
    ('SirisFreefinFBX/LocomotionAdditional', 'FBX/LocomotionAdditional'),
]
body_archive = options.saved / 'SirisFreefinFBX/BodyArchive'
if (body_archive / 'conversion-report.json').exists():
    scopes.append(('SirisFreefinFBX/BodyArchive', 'FBX/BodyArchive'))

def io_path(path):
    return '\\\\?\\' + str(path) if os.name == 'nt' else str(path)

def sha256(path):
    digest = hashlib.sha256()
    with open(io_path(path), 'rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()

report = {'scope': 'Confirmed default girl013b, its separate prop, corrective support, and verified FBX conversions',
          'source': str(options.saved.resolve()), 'destination': str(options.destination.resolve()),
          'algorithm': 'SHA256', 'copies': [], 'errors': []}
for source_relative, destination_relative in scopes:
    source = options.saved / source_relative
    if not source.is_dir():
        raise FileNotFoundError(source)
    destination = options.destination / destination_relative
    for path in sorted(source.rglob('*')):
        if not path.is_file():
            continue
        target = destination / path.relative_to(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        # CopyFile2 needs explicit extended paths for long animation package names on Windows.
        shutil.copy2(io_path(path), io_path(target))
        source_hash, target_hash = sha256(path), sha256(target)
        entry = {'source': str(path.resolve()), 'path': str(target.relative_to(options.destination)),
                 'bytes': os.stat(io_path(target)).st_size, 'sha256': target_hash}
        report['copies'].append(entry)
        if source_hash != target_hash:
            report['errors'].append({'path': str(target), 'source_sha256': source_hash, 'destination_sha256': target_hash})
report['verified_file_count'] = len(report['copies'])
report['verified_bytes'] = sum(item['bytes'] for item in report['copies'])
(options.destination / 'archive-integrity.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps({'verified_files': report['verified_file_count'], 'bytes': report['verified_bytes'], 'errors': len(report['errors'])}))
raise SystemExit(1 if report['errors'] else 0)
