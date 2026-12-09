"""Run isolated, headless controlled Lyra stop probes, retaining process exits."""
import argparse
import json
from pathlib import Path
import subprocess
import datetime
import re
from quality_candidate_evidence import snapshot, output_evidence

parser=argparse.ArgumentParser()
parser.add_argument('--label',required=True)
parser.add_argument('--layer-root')
parser.add_argument('--stock',action='store_true')
args=parser.parse_args()
if not args.label.replace('-','').isalnum():
    raise ValueError('Simple output label required')
if args.stock and args.layer_root:
    raise ValueError('Choose stock or one explicit layer root')
version = None
if args.layer_root:
    match = re.fullmatch(r'/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/LayersV(2|3)', args.layer_root)
    if match:
        version = int(match.group(1))
        if args.label != 'v' + str(version):
            raise ValueError('Output label must match explicit candidate version')
    elif args.layer_root != '/Game/Characters/Siris_Youyou/Animations/QualityReview20261209/Layers':
        raise ValueError('Unrecognized candidate layer root')
if not args.stock and not args.layer_root:
    raise ValueError('An explicit candidate layer root or --stock is required')
root=Path(__file__).resolve().parents[4]
out=root/'Saved/SirisAnimationReview_20261209/StopSweep'
out.mkdir(parents=True,exist_ok=True)
records=[]
for i in range(7):
    name=f'{args.label}-{i}'
    command=['D:/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe',str(root/'TPSGunsDemo.uproject'),
        '-run=LyraSirisPhysics','-ValidateTransitions','-SirisOnlyStopPhase',f'-SirisStopPhaseOffset={i/10:.1f}',
        '-SirisReviewOutput='+str(out/(name+'.json')),
        '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocolEngine.ModelContextProtocolSettings]:bAutoStartServer=False',
        '-unattended','-nullrhi','-NoSound','-stdout','-abslog='+str(out/(name+'.log'))]
    if args.stock: command.append('-SirisStockLayers')
    if args.layer_root: command.append('-SirisLayerRoot='+args.layer_root)
    if version is not None: command.append('-SirisQualityVersion='+str(version))
    before = snapshot(root, version) if version is not None else None
    started = datetime.datetime.now(datetime.timezone.utc)
    with (out/(name+'.stdout.txt')).open('wb') as stream:
        result=subprocess.run(command,cwd=root,stdout=stream,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
    report=json.loads((out/(name+'.json')).read_text(encoding='utf-8-sig')) if (out/(name+'.json')).exists() else {}
    record={'phase_offset':i/10,'exit_code':result.returncode,'report':str(out/(name+'.json')),'success':report.get('success') is True,
            'version':version,'layer_root':args.layer_root,'command':command,'started_utc':started.isoformat(),
            'finished_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
            'output_evidence':output_evidence(out/(name+'.json'), started.timestamp())}
    evidence_error = None
    if before is not None:
        record['candidate_evidence_before'] = before
        try:
            record['candidate_evidence_after'] = snapshot(root, version)
            record['candidate_evidence_unchanged'] = before == record['candidate_evidence_after']
            if not record['candidate_evidence_unchanged']:
                evidence_error = 'Candidate inputs changed during process'
        except Exception as exc:
            evidence_error = repr(exc)
    if not record['output_evidence']['fresh']:
        evidence_error = 'Trace missing or older than this process'
    record['evidence_error'] = evidence_error
    records.append(record)
    (out/(args.label+'-processes.json')).write_text(json.dumps(records,indent=2),encoding='utf-8')
    print(name,result.returncode,report.get('success'),flush=True)
    if result.returncode or report.get('success') is not True or evidence_error:
        raise SystemExit(1)
