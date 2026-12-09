"""Run one explicit background UE quality stage and retain its actual process exit."""
import argparse
import datetime
import json
from pathlib import Path
import subprocess
from quality_candidate_evidence import snapshot, output_evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', choices=['prepare', 'verify', 'extended', 'apply', 'deployment-verify', 'deployed-extended', 'runtime'])
    parser.add_argument('--version', type=int, choices=[2, 3], required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[4]
    out = root / 'Saved/SirisAnimationReview_20261209'
    out.mkdir(parents=True, exist_ok=True)
    scripts = Path(__file__).parent
    label = f'{args.stage}-v{args.version}'
    extended_output = 'extended-candidate-v2.json' if args.stage == 'extended' and args.version == 2 else label + '.json'
    prerequisites = []
    if args.stage in ('verify', 'extended'):
        prerequisites.append('quality-candidate-preparation.json' if args.version == 2 else f'quality-candidate-preparation-v{args.version}.json')
    if args.stage == 'extended':
        prerequisites.append('candidate-verification.json' if args.version == 2 else f'candidate-verification-v{args.version}.json')
    if args.stage in ('deployment-verify', 'deployed-extended', 'runtime'):
        prerequisites.append('quality-deployment.json')
    for name in prerequisites:
        report = json.loads((out / name).read_text(encoding='utf-8-sig'))
        if report.get('success') is not True or report.get('errors'):
            raise RuntimeError('Unsuccessful prerequisite: ' + name)
    cmd = ['E:/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe', str(root / 'TPSGunsDemo.uproject'),
           '-unattended', '-nullrhi', '-NoSound', '-stdout', '-abslog=' + str(out / (label + '.log')),
           '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocolEngine.ModelContextProtocolSettings]:bAutoStartServer=False',
           f'-SirisQualityVersion={args.version}']
    filenames = {'prepare': 'prepare_animation_quality_candidates', 'verify': 'verify_animation_quality_candidates',
                 'apply': 'apply_animation_quality_layers', 'deployment-verify': 'verify_animation_quality_deployment'}
    if args.stage in filenames:
        suffix = '_v3' if args.version == 3 and args.stage in ('prepare', 'verify') else ''
        script = scripts / (filenames[args.stage] + suffix + '.py')
        if not script.is_file():
            raise FileNotFoundError(script)
        cmd += ['-run=pythonscript', '-script=' + str(script)]
    elif args.stage in ('extended', 'deployed-extended'):
        cmd += ['-run=LyraSirisPhysics', '-ValidateTransitions', '-SirisExtendedReview',
                '-SirisReviewOutput=' + str(out / extended_output)]
        if args.stage == 'extended':
            cmd += [f'-SirisLayerRoot=/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/LayersV{args.version}']
    else:
        listing = out / ('VerificationV3/candidate-runtime-list.txt' if args.version == 3 else 'candidate-runtime-list.txt')
        cmd += ['-run=LyraSirisPhysics', '-ValidateRuntime', '-ValidateSnowbreakRouting', '-SirisAnimationList=' + str(listing)]
    bound = args.stage in ('verify', 'extended', 'apply', 'deployment-verify', 'deployed-extended', 'runtime')
    before = snapshot(root, args.version) if bound else None
    started_time = datetime.datetime.now(datetime.timezone.utc)
    started = started_time.isoformat()
    with (out / (label + '.stdout.txt')).open('wb') as stream:
        process = subprocess.run(cmd, cwd=root, stdout=stream, stderr=subprocess.STDOUT,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
    record = {'stage': args.stage, 'version': args.version, 'command': cmd, 'started_utc': started,
              'finished_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(), 'exit_code': process.returncode}
    evidence_error = None
    if bound:
        record['candidate_evidence_before'] = before
        try:
            record['candidate_evidence_after'] = snapshot(root, args.version)
            record['candidate_evidence_unchanged'] = before == record['candidate_evidence_after']
            if not record['candidate_evidence_unchanged']:
                evidence_error = 'Candidate inputs changed during process'
        except Exception as exc:
            evidence_error = repr(exc)
    outputs = {'prepare': 'quality-candidate-preparation.json' if args.version == 2 else f'quality-candidate-preparation-v{args.version}.json',
               'verify': 'candidate-verification.json' if args.version == 2 else f'candidate-verification-v{args.version}.json',
               'extended': extended_output, 'deployed-extended': extended_output,
               'apply': 'quality-deployment.json', 'deployment-verify': 'quality-deployment-verification.json'}
    if args.stage in outputs:
        record['output_evidence'] = output_evidence(out / outputs[args.stage], started_time.timestamp())
        if not record['output_evidence']['fresh']:
            evidence_error = 'Expected output missing or older than this process'
    record['evidence_error'] = evidence_error
    (out / (label + '-process.json')).write_text(json.dumps(record, indent=2), encoding='utf-8')
    print(json.dumps(record), flush=True)
    raise SystemExit(process.returncode or (1 if evidence_error else 0))


if __name__ == '__main__':
    main()
