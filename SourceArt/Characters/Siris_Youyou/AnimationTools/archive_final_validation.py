"""Archive explicitly selected successful reports without invoking Unreal.

Example (only after the final reports exist):
  python archive_final_validation.py --report <successful.json> \
    --support <mapping.json> --support <preparation-input.json> \
    --evidence <process-exit-log.txt> --out <new Validation/run-folder>

Report gates cover JSON contents only. Process exit, runtime routing and visual
results remain separate evidence; copying a report never certifies deployment.
Original bytes are retained alongside readable copies with relocated references.
"""
import argparse
import datetime
import hashlib
import json
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[4]


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def canonical(value):
    return str(value).replace("\\", "/").rstrip("/").casefold()


def read_entry(path, kind):
    path = path.resolve(strict=True)
    raw = path.read_bytes()
    data = None
    if kind in ("report", "support"):
        data = json.loads(raw.decode("utf-8-sig"))
    if kind == "report":
        if not isinstance(data, dict) or data.get("success") is not True:
            raise ValueError(f"Report is not explicitly successful: {path}")
        if data.get("errors") or data.get("error"):
            raise ValueError(f"Successful report contains errors: {path}")
    return {"path": path, "kind": kind, "raw": raw, "data": data}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", action="append", required=True, type=Path,
                        help="Required JSON report with success=true and no errors")
    parser.add_argument("--support", action="append", default=[], type=Path,
                        help="Mapping/input JSON copied as provenance, without a success claim")
    parser.add_argument("--evidence", action="append", default=[], type=Path,
                        help="Process logs or other exact-byte supporting files")
    parser.add_argument("--out", type=Path,
                        help="New output directory; defaults to Docs/.../Validation/<UTC timestamp>")
    args = parser.parse_args()
    # Preflight everything before creating any output. Never pick a report by
    # filename alone or silently replace a failed final check with an older one.
    entries = [read_entry(p, kind) for kind, paths in
               (("report", args.report), ("support", args.support), ("evidence", args.evidence))
               for p in paths]
    paths = [canonical(x["path"]) for x in entries]
    if len(paths) != len(set(paths)):
        raise ValueError("A source file was selected more than once")
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S%fZ")
    out = (args.out or PROJECT / "Docs/SirisYouyouAnimation/Validation" / stamp).resolve()
    if out.exists():
        raise FileExistsError(f"Archive output must be a new directory: {out}")
    if any(out == x["path"] or x["path"] in out.parents for x in entries):
        raise ValueError("Output cannot be inside a selected file")
    names = [x["path"].name.casefold() for x in entries]
    if len(names) != len(set(names)):
        raise ValueError("Selected inputs must have distinct basenames")

    selected = {}
    for entry in entries:
        relative = Path("Evidence") / entry["path"].name if entry["kind"] == "evidence" else Path(entry["path"].name)
        entry["review_path"] = out / relative
        selected[canonical(entry["path"])] = entry["review_path"]
    source_art = PROJECT / "SourceArt/Characters/Siris_Youyou/ExtractedAnimations"
    saved = PROJECT / "Saved/SirisYouyouAnimation"
    prefix_rules = [
        (saved / "SirisFreefinFBX", source_art / "FBX"),
        (saved / "SirisFreefinUEFormat", source_art / "UEFormat"),
    ]
    rewrites = []
    unresolved_saved_paths = set()

    def relocate(value):
        if isinstance(value, dict):
            return {k: relocate(v) for k, v in value.items()}
        if isinstance(value, list):
            return [relocate(v) for v in value]
        if not isinstance(value, str):
            return value
        key = canonical(value)
        target = selected.get(key)
        if target is None:
            for old, new in prefix_rules:
                prefix = canonical(old)
                if key.startswith(prefix + "/"):
                    suffix = value.replace("\\", "/")[len(str(old).replace("\\", "/")) + 1:]
                    candidate = new / suffix
                    if candidate.is_file():
                        target = candidate
                    break
        if target is not None:
            result = str(target)
            if result != value:
                rewrites.append({"from": value, "to": result})
            return result
        if key.startswith(canonical(saved) + "/"):
            unresolved_saved_paths.add(value)
        return value

    writes = []
    records = []
    for entry in entries:
        raw_path = out / "Originals" / entry["path"].name
        writes.append((raw_path, entry["raw"]))
        if entry["data"] is None:
            review_bytes = entry["raw"]
        else:
            review_bytes = (json.dumps(relocate(entry["data"]), ensure_ascii=False, indent=2) + "\n").encode("utf-8")
        writes.append((entry["review_path"], review_bytes))
        records.append({
            "kind": entry["kind"], "source": str(entry["path"]),
            "original": str(raw_path), "original_sha256": sha256(entry["raw"]),
            "review": str(entry["review_path"]), "review_sha256": sha256(review_bytes),
            "source_bytes": len(entry["raw"]),
            "report_json_gate_passed": entry["kind"] == "report",
        })
    manifest = {
        "scope": "Report preservation only; not a deployment/runtime/visual success claim",
        "generated_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "project": str(PROJECT), "files": records, "reference_rewrites": rewrites,
        "unresolved_saved_references": sorted(unresolved_saved_paths),
        "originals_are_exact_bytes": True,
    }
    writes.append((out / "archive-validation-manifest.json",
                   (json.dumps(manifest, ensure_ascii=False, indent=2) + "\n").encode("utf-8")))
    out.mkdir(parents=True, exist_ok=False)
    for path, raw in writes:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as stream:
            stream.write(raw)
        if sha256(path.read_bytes()) != sha256(raw):
            raise OSError(f"Archive verification failed: {path}")
    print(json.dumps({"archive": str(out), "selected_files": len(entries),
                      "report_json_gates": len(args.report), "reference_rewrites": len(rewrites),
                      "unresolved_saved_references": len(unresolved_saved_paths),
                      "deployment_status": "not determined by this script"}, ensure_ascii=False))


if __name__ == "__main__":
    main()
