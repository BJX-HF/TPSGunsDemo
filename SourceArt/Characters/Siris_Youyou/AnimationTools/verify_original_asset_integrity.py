"""Compare all 740 initially audited assets, allowing only explicit routing edits."""
import hashlib
import json
from pathlib import Path

project = Path(__file__).resolve().parents[4]
out = project / "Saved/SirisYouyouAnimation"
initial = json.loads((out / "project-animation-audit.json").read_text(encoding="utf-8"))["file_hashes_before"]
allowed = {"Content/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart.uasset",
    "Plugins/GameFeatures/ShooterCore/Content/Weapons/Rifle/B_WeaponInstance_ak47.uasset",
    "Plugins/GameFeatures/ShooterCore/Content/Weapons/Rifle/B_WeaponInstance_Rifle.uasset"}
result = {"checked_count":len(initial),"unchanged_count":0,"intended_routing_changes":[],"errors":[]}
for name,expected in initial.items():
    filename = project / name
    actual = hashlib.sha256(filename.read_bytes()).hexdigest() if filename.exists() else None
    if actual == expected:
        result["unchanged_count"] += 1
    elif name.replace("\\","/") in allowed:
        result["intended_routing_changes"].append({"path":name,"before_sha256":expected,"after_sha256":actual})
    else:
        result["errors"].append({"path":name,"before_sha256":expected,"after_sha256":actual})
result["success"] = not result["errors"]
(out / "final-original-asset-integrity.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
print(json.dumps(result,indent=2))
if not result["success"]:
    raise SystemExit(1)
