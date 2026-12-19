"""Verify install-time APK contracts without claiming headset execution."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile


def verify(apk: Path, worlds: Path | None) -> dict:
    with zipfile.ZipFile(apk) as archive:
        names = archive.namelist()
        # On Windows ZipInfo.filename normalizes backslashes; Android does not.
        assert all("\\" not in entry.orig_filename and "\x00" not in entry.orig_filename for entry in archive.infolist()), "Raw Android ZIP paths must use forward slashes"

        assert len(names) == len(set(names)), "Duplicate ZIP entries"
        required = {"classes.dex", "AndroidManifest.xml", "lib/arm64-v8a/liblink_quest.so", "lib/arm64-v8a/libc++_shared.so", "assets/worlds.index", "assets/licenses/LICENSE", "assets/licenses/NOTICE", "assets/licenses/ASSET_LICENSE.md", "assets/licenses/cgltf/LICENSE", "assets/licenses/stb_image/LICENSE", "assets/licenses/openxr/LICENSE", "assets/licenses/openxr/jsoncpp-LICENSE", "assets/licenses/openxr/jnipp-LICENSE", "assets/licenses/android-ndk-libcxx-NOTICE"}
        assert required <= set(names), "Missing boot assets or dependency notices"
        assert archive.read("classes.dex").startswith(b"dex\n"), "Invalid DEX"
        files = archive.read("assets/worlds.index").decode("utf-8-sig").splitlines()
        assert files and len(files) == len(set(files)) and len(files) <= 4096, "Invalid world asset index"
        for name in files:
            assert name and not name.startswith("/") and ".." not in name.split("/") and "\\" not in name, "Unsafe asset path"
            body = archive.read("assets/worlds/" + name)
            assert len(body) <= 16 * 1024 * 1024, "Oversized bundled asset"
            if worlds:
                assert body == (worlds / name).read_bytes(), "APK asset differs from source: " + name
        assert not any(n.endswith((".keystore", ".sqlite3", ".bak", ".log")) for n in names), "Private build/data artifact in APK"
        libraries = []
        for name in ("liblink_quest.so", "libc++_shared.so"):
            entry = archive.getinfo("lib/arm64-v8a/" + name)
            assert entry.compress_type == zipfile.ZIP_STORED, "Android native library must be ZIP STORED: " + name
            body = archive.read(entry)
            assert body[:7] == b"\x7fELF\x02\x01\x01", "Native library is not little-endian ELF64"
            assert struct.unpack_from("<H", body, 18)[0] == 183, "Native library is not AArch64"
            offset = struct.unpack_from("<Q", body, 32)[0]
            size, count = struct.unpack_from("<HH", body, 54)
            assert size >= 56 and 0 < count < 1024 and offset + size * count <= len(body), "Invalid ELF program headers"
            alignments = [struct.unpack_from("<Q", body, offset + i * size + 48)[0] for i in range(count) if struct.unpack_from("<I", body, offset + i * size)[0] == 1]
            assert alignments and min(alignments) >= 16384, "Native load segments need 16 KiB alignment"
            if name == "liblink_quest.so":
                assert b"ANativeActivity_onCreate\x00" in body and b"android_main\x00" in body, "NativeActivity entry point missing"
            libraries.append({"name": name, "bytes": len(body), "elfLoadAlignment": min(alignments), "zipStored": True})
    return {"passed": True, "headsetVerified": False, "apk": apk.name, "bytes": apk.stat().st_size, "sha256": hashlib.sha256(apk.read_bytes()).hexdigest(), "worlds": sorted({n.split("/", 1)[0] for n in files}), "worldFiles": len(files), "libraries": libraries, "dex": True, "allWorldAssetsMatchSource": bool(worlds), "privateArtifactsExcluded": True}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--worlds", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    report = verify(args.apk.resolve(), args.worlds.resolve() if args.worlds else None)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("PASS Quest APK: DEX, native entry points, ARM64, ZIP STORED libraries, 16 KiB ELF alignment, world assets and dependency notices; no headset claim")


if __name__ == "__main__":
    main()
