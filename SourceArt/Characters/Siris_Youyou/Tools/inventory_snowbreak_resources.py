"""Read-only archive inventory and asset-name shortlist; no game launch required.

The Pak footer layout is checked against this workspace's UE 5.8 source. A
missing/invalid standard footer is reported as unknown, never as unencrypted.
This does not decrypt archives or identify a character from an unverified ID.
"""

import argparse
import json
import re
import struct
from pathlib import Path


def pak_footer(path):
    size = path.stat().st_size
    with path.open("rb") as stream:
        stream.seek(max(0, size - 4096))
        tail = stream.read()
    magic = struct.pack("<I", 0x5A6F12E1)
    cursor = len(tail)
    while (cursor := tail.rfind(magic, 0, cursor)) >= 0:
        if cursor + 44 > len(tail):
            continue
        version, index_offset, index_size = struct.unpack_from("<iqq", tail, cursor + 4)
        if not (1 <= version <= 12 and 0 <= index_offset <= size and 0 <= index_size <= size - index_offset):
            continue
        if cursor < 1 or tail[cursor - 1] not in (0, 1):
            continue
        result = {
            "standard_footer": True,
            "pak_version": version,
            "index_offset": index_offset,
            "index_size": index_size,
            "encrypted_index": bool(tail[cursor - 1]) if version >= 4 else False,
            "index_sha1": tail[cursor + 24:cursor + 44].hex(),
        }
        if version >= 7 and cursor >= 17:
            result["encryption_key_guid_bytes"] = tail[cursor - 17:cursor - 1].hex()
        if version >= 8:
            compression_start = cursor + 44 + (1 if version == 9 else 0)
            methods = tail[compression_start:compression_start + 160]
            result["compression_methods"] = [
                methods[i:i + 32].split(b"\0", 1)[0].decode("ascii", errors="replace")
                for i in range(0, len(methods), 32) if methods[i:i + 32].strip(b"\0")
            ]
        return result
    return {"standard_footer": False, "encrypted_index": None,
            "note": "Standard UE Pak footer absent or invalid; inspect game-specific format."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resource_root", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--asset-index", type=Path, help="Optional tool-produced text/JSON asset listing.")
    args = parser.parse_args()
    if not args.resource_root.is_dir():
        parser.error("resource_root must be an existing directory")
    archives = []
    for path in sorted(args.resource_root.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in (".pak", ".utoc", ".ucas", ".sig"):
            continue
        entry = {"path": str(path.resolve()), "relative_path": str(path.relative_to(args.resource_root)),
                 "size_bytes": path.stat().st_size, "extension": path.suffix.lower()}
        if path.suffix.lower() == ".pak":
            entry.update(pak_footer(path))
        archives.append(entry)
    report = {"resource_root": str(args.resource_root.resolve()), "archives": archives,
              "archive_count": len(archives), "total_bytes": sum(x["size_bytes"] for x in archives)}
    if args.asset_index:
        lines = args.asset_index.read_text(encoding="utf-8-sig", errors="replace").splitlines()
        character = re.compile(r"siris|freefin|youyou|girl133|瑟瑞[丝斯]|悠游", re.IGNORECASE)
        animation = re.compile(r"animsequence|animation|(?:^|[/_\\])(?:anim|idle|walk|run|sprint|jump|reload|fire|aim|turn|roll|dodge|crouch)(?:[/_\\.]|$)", re.IGNORECASE)
        report["explicit_character_matches"] = [x for x in lines if character.search(x)]
        report["animation_candidate_lines"] = [x for x in lines if animation.search(x)]
        report["identification_note"] = "Candidate names are not proof of character ownership; verify skeleton and references."
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"archives": len(archives), "bytes": report["total_bytes"], "output": str(args.output)}, ensure_ascii=False))


if __name__ == "__main__":
    main()
