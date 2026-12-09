"""Download selected official client files from verified VFS metadata, without installation.

Each 1 MiB block is gzip-decoded, checked against the official SHA256, then
assembled under its original relative name. The completed file is verified
against the manifest SHA256 and length before the temporary file is renamed.
"""
import argparse
import base64
import concurrent.futures
import gzip
import hashlib
import json
import os
import re
import time
import urllib.request
import zlib
from pathlib import Path, PurePosixPath


def digest_name(data):
    return base64.b32encode(hashlib.sha256(data).digest()).decode().rstrip("=")


def record_receipt(metadata, entry):
    # Different selectors may download in separate processes. Lock the shared
    # receipt journal so their successful downloads cannot overwrite a line.
    with (metadata / "downloaded-files.lock").open("a+b") as lock:
        lock.seek(0, 2)
        if not lock.tell():
            lock.write(b"\0")
            lock.flush()
        lock.seek(0)
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX)
        try:
            with (metadata / "downloaded-files.jsonl").open("a", encoding="utf-8") as receipt:
                receipt.write(json.dumps(entry) + "\n")
        finally:
            lock.seek(0)
            if os.name == "nt":
                msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)
            else:
                fcntl.flock(lock.fileno(), fcntl.LOCK_UN)


def download_block(task):
    url, expected_hash, expected_size = task
    for attempt in range(4):
        try:
            with urllib.request.urlopen(url, timeout=45) as response:
                data = response.read()
            if data[:2] == b"\x1f\x8b":
                data = gzip.decompress(data)
            if digest_name(data) != expected_hash or len(data) != expected_size:
                raise ValueError("Official block hash or length mismatch: " + url)
            return data
        except Exception:
            if attempt == 3:
                raise
            time.sleep(attempt + 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--metadata", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--select", required=True, help="Regex matched against original relative file path")
    parser.add_argument("--workers", type=int, default=16)
    parser.add_argument("--base", default="https://cbjq-client.xoyocdn.com/games/cbjq")
    parser.add_argument("--plan", action="store_true")
    args = parser.parse_args()
    manifest = json.loads((args.metadata / "publish-table.json").read_text(encoding="utf-8-sig"))
    checksums = json.loads((args.metadata / "publish-checksums.json").read_text(encoding="utf-8-sig"))
    checksum_map = {x["FileChecksum"]: x for x in checksums["FilesChunkChecksum"]}
    selected = [x for x in manifest["PublishFiles"] if re.search(args.select, x["RelPath"], re.IGNORECASE)]
    selected.sort(key=lambda x: int(x["FileSize"]))
    print(json.dumps({"selected_files": len(selected), "selected_bytes": sum(int(f["FileSize"]) for f in selected)}, ensure_ascii=False), flush=True)
    if args.plan:
        for item in selected:
            print(item["FileSize"], item["RelPath"])
        return
    log = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as executor:
        for item in selected:
            relative = PurePosixPath(item["RelPath"])
            if relative.is_absolute() or ".." in relative.parts or ":" in str(relative):
                raise ValueError("Unsafe original relative path")
            destination = args.out.joinpath(*relative.parts)
            expected_size = int(item["FileSize"])
            expected_hash = item["HashValue"]
            if destination.is_file() and destination.stat().st_size == expected_size:
                with destination.open("rb") as stream:
                    actual_hash = base64.b32encode(hashlib.file_digest(stream, "sha256").digest()).decode().rstrip("=")
                if actual_hash == expected_hash:
                    print("VERIFIED_EXISTING " + str(destination), flush=True)
                    continue
            group = zlib.crc32(expected_hash.encode()) % 100
            prefix = f"{args.base.rstrip('/')}/PublishFiles/{manifest['SubPath']}/{group}/{expected_hash}"
            checksum = checksum_map[expected_hash]
            block_size = int(manifest["BlockSize"])
            chunks = sorted(checksum["Checksums"], key=lambda x: int(x.get("ChunkOffset", 0)))
            tasks = []
            for index, chunk in enumerate(chunks):
                if int(chunk.get("ChunkOffset", 0)) != index:
                    raise ValueError("Noncontiguous official block metadata")
                block_hash = base64.b32encode(base64.b64decode(chunk["StrongChecksum"])).decode().rstrip("=")
                size = min(block_size, expected_size - index * block_size)
                tasks.append((prefix + "/" + block_hash + ".vbin", block_hash, size))
            destination.parent.mkdir(parents=True, exist_ok=True)
            temporary = destination.with_suffix(destination.suffix + ".official-download")
            whole_hash = hashlib.sha256()
            total = 0
            started = time.time()
            with temporary.open("wb") as stream:
                for data in executor.map(download_block, tasks):
                    stream.write(data)
                    whole_hash.update(data)
                    total += len(data)
            if total != expected_size or base64.b32encode(whole_hash.digest()).decode().rstrip("=") != expected_hash:
                raise ValueError("Official whole-file verification failed: " + item["RelPath"])
            temporary.replace(destination)
            entry = {"path": str(destination), "original_relative_path": item["RelPath"], "bytes": total,
                     "sha256_base32": expected_hash, "publish_id": manifest["Id"], "block_count": len(tasks)}
            log.append(entry)
            record_receipt(args.metadata, entry)
            print(f"VERIFIED {total} bytes {time.time()-started:.1f}s {destination}", flush=True)


if __name__ == "__main__":
    main()
