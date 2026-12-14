"""Bind two verified sets of UE captures to the local, standalone comparison viewer."""
from argparse import ArgumentParser
import csv
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
IN = ROOT / "Saved/PixelShift"
OUT = ROOT / "Docs/PixelShift/05-qa"
MODES = ["Gemini", "Falcon", "Tide", "GeminiNear", "FalconNear", "TideNear", "Box", "Free"]


def capture(start, mode, destination):
    clip = IN / f"Film{start}-Art{mode}.mp4"
    log = (IN / f"Film{start}.log").read_text(encoding="utf-8-sig")
    with (IN / f"Film{start}.csv").open(encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    meta = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-of", "json", str(clip)
    ]))["streams"]
    if len(meta) != 1 or meta[0]["codec_name"] != "h264":
        raise ValueError(f"Expected a single H.264 video in {clip}")
    v = meta[0]
    frames = int(v["nb_frames"])
    if (v["width"], v["height"], v["avg_frame_rate"]) != (1600, 900, "60/1"):
        raise ValueError(f"Wrong frame size or rate in {clip}")
    if f"PixelShift FILM frames={frames}" not in log or "PixelShift END ART " not in log:
        raise ValueError(f"Missing game completion in {clip}")
    if len(rows) != log.count("PixelShift ART ") or any(
        int(row["Frame"]) >= frames or row["Mode"] != "Art" + mode for row in rows
    ):
        raise ValueError(f"Missing or unexpected event in {clip}")
    events = [[int(r["Frame"]), r["Event"], float(r["Amount"])] for r in rows]
    digest = sha256(clip.read_bytes()).hexdigest()
    return {"run": start, "frames": frames, "path": f"img/reel/{destination}.mp4",
            "sha": digest, "events": events}, clip


def main():
    args = ArgumentParser()
    args.add_argument("--before", type=int, default=160)
    args.add_argument("--after", type=int, required=True)
    p = args.parse_args()
    data = []
    sources = []
    for i, mode in enumerate(MODES):
        a, old = capture(p.before + i, mode, f"before-{mode}")
        b, new = capture(p.after + i, mode, f"after-{mode}")
        if a["events"] != b["events"] or a["frames"] != b["frames"]:
            raise ValueError(f"Timeline mismatch in {mode}. Do not imply the runs are synchronized.")
        if a["sha"] == b["sha"]:
            raise ValueError(f"Duplicated media in {mode}")
        sources.extend(((old, a), (new, b)))
        data.append([a, b])
    for src, info in sources:
        dest = OUT / info["path"]
        dest.parent.mkdir(parents=True, exist_ok=True)
        if not dest.is_file() or sha256(dest.read_bytes()).hexdigest() != info["sha"]:
            shutil.copyfile(src, dest)
        if sha256(dest.read_bytes()).hexdigest() != info["sha"]:
            raise ValueError(f"Copy error for {dest}")
    page = OUT / "effects.html"
    text = page.read_text(encoding="utf-8")
    joined = json.dumps(data, separators=(",", ":"))
    text, changes = re.subn(r'(<script id="takes" type="application/json">).*?(</script>)',
                            lambda m: m[1]+joined+m[2], text, flags=re.S)
    if changes != 1:
        raise ValueError("Missing comparison data marker.")
    page.write_text(text, encoding="utf-8", newline="\n")
    print(f"{len(sources)} clips, {sum(d['frames'] for f,d in sources)} frames. "
          f"{sum(len(t[0]['events']) for t in data)} matched timeline entries.")


if __name__ == "__main__":
    main()
