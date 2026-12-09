"""Read official launcher metadata and its embedded protobuf schema.

Requires google.protobuf. This never launches the installer or game and never
loads the launcher DLL as executable code. Pass the ssgvfsdownloader.dll from
the official installer extracted by 7-Zip.
"""
import argparse
import gzip
import json
import urllib.request
from pathlib import Path

from google.protobuf import descriptor_pb2, descriptor_pool, json_format, message_factory


def fetch(url, destination):
    with urllib.request.urlopen(url, timeout=45) as response:
        data = response.read()
    destination.write_bytes(data)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--launcher-dll", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--base", default="https://cbjq-client.xoyocdn.com/games/cbjq")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    dll = args.launcher_dll.read_bytes()
    start = dll.index(b"\n\x0cvfspak.proto")
    end = dll.index(b"proto3", start, start + 32768) + 6
    descriptor_data = dll[start:end]
    descriptor = descriptor_pb2.FileDescriptorProto.FromString(descriptor_data)
    if descriptor.name != "vfspak.proto" or descriptor.package != "vfspak":
        raise ValueError("Unexpected official schema")
    (args.output / "vfspak-descriptor.pb").write_bytes(descriptor_data)
    (args.output / "vfspak-schema.txt").write_text(str(descriptor), encoding="utf-8")
    pool = descriptor_pool.DescriptorPool()
    pool.Add(descriptor)
    base = args.base.rstrip("/")
    sync = json.loads(fetch(base + "/SyncEntrys/cbjq_SyncEntry.json", args.output / "official-syncentry.json"))
    packages = [x for x in sync["DownloadPackage"] if x.get("Default") and x.get("Branch") == "Production"]
    if len(packages) != 1:
        raise ValueError("Official Production package selection is ambiguous")
    package = packages[0]
    publish_id = package["PublishId"]
    if len(publish_id) != 24 or not all(x in "0123456789abcdef" for x in publish_id):
        raise ValueError("Unexpected publish ID")
    for suffix, message_type, output_name in (
        ("vbt", "PublishTable", "publish-table.json"),
        ("vbtchecksum", "PublishChecksumTable", "publish-checksums.json"),
    ):
        data = fetch(f"{base}/PublishVFS/{publish_id}.{suffix}", args.output / f"{publish_id}.{suffix}")
        if data[:2] == b"\x1f\x8b":
            data = gzip.decompress(data)
        cls = message_factory.GetMessageClass(pool.FindMessageTypeByName("vfspak." + message_type))
        decoded = json_format.MessageToDict(cls.FromString(data), preserving_proto_field_name=True)
        (args.output / output_name).write_text(json.dumps(decoded, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({"game_version": package["GameVersion"], "publish_id": publish_id,
                      "install_bytes": package["InstallSize"], "output": str(args.output)}, ensure_ascii=False))


if __name__ == "__main__":
    main()
