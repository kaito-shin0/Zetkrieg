#!/usr/bin/env python3
"""Verifies a Geode package (.geode zip) produced by CI.

Checks:
  * the file is a zip containing mod.json with the expected mod id
  * every required platform binary is present
  * every binary has the right executable format / architecture
    (android64 must be an ELF64 AArch64 shared object = arm64-v8a)

Usage:
  python3 ci/verify_geode.py path/to/kaito.zetkrieg.geode --require android64
"""

import argparse
import json
import os
import sys
import zipfile

MOD_ID = "kaito.zetkrieg"

# platform -> (file name inside the package, checker description)
PLATFORMS = {
    "android64": f"{MOD_ID}.android64.so",
    "android32": f"{MOD_ID}.android32.so",
    "win": f"{MOD_ID}.dll",
    "mac": f"{MOD_ID}.dylib",
    "ios": f"{MOD_ID}.ios.dylib",
}

EM_ARM = 40
EM_AARCH64 = 183


def check_elf(data: bytes, bits: int, machine: int) -> str:
    if data[:4] != b"\x7fELF":
        raise ValueError("not an ELF file")
    ei_class = data[4]
    if ei_class != (2 if bits == 64 else 1):
        raise ValueError(f"ELF class {ei_class}, expected {bits}-bit")
    if data[5] != 1:
        raise ValueError("not little-endian")
    e_type = int.from_bytes(data[16:18], "little")
    if e_type != 3:
        raise ValueError(f"e_type={e_type}, expected 3 (shared object)")
    e_machine = int.from_bytes(data[18:20], "little")
    if e_machine != machine:
        raise ValueError(f"e_machine={e_machine}, expected {machine}")
    return f"ELF{bits} {'AArch64' if machine == EM_AARCH64 else 'ARM'} shared object"


def check_pe(data: bytes) -> str:
    if data[:2] != b"MZ":
        raise ValueError("not a PE file")
    return "PE (Windows DLL)"


def check_macho(data: bytes) -> str:
    magic = data[:4]
    if magic == b"\xcf\xfa\xed\xfe":
        return "Mach-O 64-bit"
    if magic == b"\xca\xfe\xba\xbe":
        return "Mach-O universal"
    raise ValueError(f"not a Mach-O file (magic {magic.hex()})")


def check_binary(platform: str, data: bytes) -> str:
    if platform == "android64":
        return check_elf(data, 64, EM_AARCH64)
    if platform == "android32":
        return check_elf(data, 32, EM_ARM)
    if platform == "win":
        return check_pe(data)
    return check_macho(data)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("package")
    parser.add_argument("--require", action="append", default=[], choices=sorted(PLATFORMS))
    args = parser.parse_args()

    errors = []
    lines = []
    try:
        with zipfile.ZipFile(args.package) as z:
            names = set(z.namelist())
            if "mod.json" not in names:
                raise ValueError("mod.json is missing")
            mod = json.loads(z.read("mod.json"))
            if mod.get("id") != MOD_ID:
                errors.append(f"mod id is {mod.get('id')!r}, expected {MOD_ID!r}")
            lines.append(f"Package: {os.path.basename(args.package)} ({os.path.getsize(args.package)} bytes)")
            lines.append(f"Mod: {mod.get('name')} {mod.get('version')} ({mod.get('id')}) by {mod.get('developer')}")
            lines.append(f"Geode {mod.get('geode')} / GD {json.dumps(mod.get('gd'))}")

            found = []
            for platform, file_name in PLATFORMS.items():
                if file_name not in names:
                    if platform in args.require:
                        errors.append(f"required binary {file_name} is missing")
                    continue
                try:
                    kind = check_binary(platform, z.read(file_name))
                    found.append(platform)
                    lines.append(f"  [ok] {platform:9s} {file_name} - {kind}")
                except ValueError as exc:
                    errors.append(f"{file_name}: {exc}")
            if not found:
                errors.append("the package contains no platform binary")
            lines.append(f"Platforms: {', '.join(found) if found else 'none'}")
    except (zipfile.BadZipFile, ValueError, json.JSONDecodeError, FileNotFoundError) as exc:
        errors.append(str(exc))

    report = "\n".join(lines + [f"  [error] {e}" for e in errors])
    print(report)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as fh:
            fh.write("```\n" + report + "\n```\n")
    for e in errors:
        print(f"::error::{e}")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
