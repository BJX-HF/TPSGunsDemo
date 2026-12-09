"""Run the unchanged independent compressed-pose verifier against V3 only."""
import importlib.util
from pathlib import Path

spec = importlib.util.spec_from_file_location(
    'quality_readonly_v3', Path(__file__).with_name('verify_animation_quality_candidates.py'))
V = importlib.util.module_from_spec(spec)
spec.loader.exec_module(V)
review = V.OUT
V.INPUT = review / 'quality-candidate-preparation-v3.json'
V.OUTPUT = review / 'candidate-verification-v3.json'
V.OUT = review / 'VerificationV3'
prepared = V.read(V.INPUT)
if prepared.get('version') != 3:
    raise RuntimeError('V3 preparation required')
if any('/CandidatesV3/' not in x['candidate'] for x in prepared['clips']):
    raise RuntimeError('Mixed candidate versions')
V.main()
