#!/usr/bin/env python3
"""Validate a built Zetkrieg .geode package before CI uploads it.

A Geode package is a ZIP archive with ``mod.json`` and platform binaries at
its root. For Android64 the binary must be an ELF64 little-endian AArch64
shared object (Android ABI ``arm64-v8a``). This validator also checks the
Geode 6+ manifest schema, ZIP integrity, resource payloads, and platform set.

Usage:
  python3 ci/verify_geode.py build/kaito.zetkrieg.geode \
    --require android64 --android64-only
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import zipfile
from pathlib import Path, PurePosixPath
from typing import Any

MOD_ID = "kaito.zetkrieg"
NODE_IDS_DEPENDENCY = "geode.node-ids"

# Platform -> package-root binary filename.
PLATFORMS = {
    "android64": f"{MOD_ID}.android64.so",
    "android32": f"{MOD_ID}.android32.so",
    "win": f"{MOD_ID}.dll",
    "mac": f"{MOD_ID}.dylib",
    "ios": f"{MOD_ID}.ios.dylib",
}

# The Geode 6 runtime requires IDs to have two lowercase segments separated by
# one dot. The CLI still reads the older dependencies-array syntax, but the
# runtime does not: dependencies must be an object keyed by mod ID.
GEODE_ID_RE = re.compile(r"^[a-z0-9_-]+\.[a-z0-9_-]+$")
SEMVER_RE = re.compile(
    r"^v?(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)"
    r"(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?"
    r"(?:\+([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?$"
)
DEPENDENCY_VERSION_RE = re.compile(
    r"^(?:\*|(?:>=|>|=|<=|<|\^|~)?\s*v?(?:0|[1-9][0-9]*)"
    r"\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
    r"(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?"
    r"(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)$"
)

EM_ARM = 40
EM_AARCH64 = 183
ET_DYN = 3


def _nonempty_string(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def check_semver(value: Any) -> bool:
    return isinstance(value, str) and SEMVER_RE.fullmatch(value) is not None


def validate_manifest(mod: Any) -> list[str]:
    """Return manifest validation errors for the runtime's Geode 6 schema."""
    errors: list[str] = []
    if not isinstance(mod, dict):
        return ["mod.json must contain a JSON object"]

    mod_id = mod.get("id")
    if mod_id != MOD_ID:
        errors.append(f"mod id is {mod_id!r}, expected {MOD_ID!r}")
    if not isinstance(mod_id, str) or not GEODE_ID_RE.fullmatch(mod_id):
        errors.append(f"mod id {mod_id!r} is not a valid Geode ID")

    if not _nonempty_string(mod.get("name")):
        errors.append("mod.json name must be a non-empty string")
    if not check_semver(mod.get("version")):
        errors.append("mod.json version must be a semantic version (for example v1.1.0)")
    if not check_semver(mod.get("geode")):
        errors.append("mod.json geode must be a semantic version (for example 6.1.0)")

    has_developer = "developer" in mod
    has_developers = "developers" in mod
    if has_developer and has_developers:
        errors.append('mod.json must not define both "developer" and "developers"')
    elif has_developer:
        if not _nonempty_string(mod.get("developer")):
            errors.append('mod.json "developer" must be a non-empty string')
    elif has_developers:
        developers = mod.get("developers")
        if (
            not isinstance(developers, list)
            or not developers
            or any(not _nonempty_string(developer) for developer in developers)
        ):
            errors.append('mod.json "developers" must be a non-empty list of strings')
    else:
        errors.append('mod.json must define "developer" or "developers"')

    gd = mod.get("gd")
    if not isinstance(gd, dict):
        errors.append('mod.json "gd" must be an object')
    else:
        android_gd = gd.get("android")
        if not _nonempty_string(android_gd) or (
            android_gd != "*" and re.fullmatch(r"[0-9]+(?:\.[0-9]+)*", android_gd) is None
        ):
            errors.append('mod.json "gd.android" must be a numeric GD version or "*"')

    dependencies = mod.get("dependencies", {})
    if not isinstance(dependencies, dict):
        errors.append(
            'mod.json "dependencies" must be an object keyed by mod ID; '
            "the legacy array format is rejected by Geode 6 runtime metadata parsing"
        )
    else:
        if NODE_IDS_DEPENDENCY not in dependencies:
            errors.append(f"required dependency {NODE_IDS_DEPENDENCY!r} is missing")
        for dependency_id, specification in dependencies.items():
            if not isinstance(dependency_id, str) or not GEODE_ID_RE.fullmatch(dependency_id):
                errors.append(f"dependency ID {dependency_id!r} is not a valid Geode ID")
                continue

            if isinstance(specification, str):
                version = specification
            elif isinstance(specification, dict):
                version = specification.get("version")
                allowed_keys = {"version", "required", "settings", "platforms"}
                unknown_keys = sorted(set(specification) - allowed_keys)
                if unknown_keys:
                    errors.append(
                        f"dependency {dependency_id!r} has unknown Geode 6 field(s): "
                        + ", ".join(unknown_keys)
                    )
                if "required" in specification and not isinstance(specification["required"], bool):
                    errors.append(f"dependency {dependency_id!r} field 'required' must be boolean")
                if "platforms" in specification and (
                    not isinstance(specification["platforms"], list)
                    or any(not _nonempty_string(platform) for platform in specification["platforms"])
                ):
                    errors.append(f"dependency {dependency_id!r} field 'platforms' must be a list of strings")
                if "settings" in specification and not isinstance(specification["settings"], dict):
                    errors.append(f"dependency {dependency_id!r} field 'settings' must be an object")
            else:
                version = None

            if not isinstance(version, str) or not DEPENDENCY_VERSION_RE.fullmatch(version.strip()):
                errors.append(
                    f"dependency {dependency_id!r} must be a Geode version string or an object "
                    "with a valid 'version' string"
                )

    resources = mod.get("resources", {})
    if not isinstance(resources, dict):
        errors.append('mod.json "resources" must be an object')
    elif "sprites" in resources:
        sprites = resources["sprites"]
        if not isinstance(sprites, list) or any(not _nonempty_string(sprite) for sprite in sprites):
            errors.append('mod.json "resources.sprites" must be a list of paths')

    return errors


def expected_sprite_files(mod: dict[str, Any]) -> list[str]:
    """Get the package resource files generated by Geode CLI for literal sprites.

    Geode CLI emits base, -hd, and -uhd variants below resources/<mod-id>/.
    Glob entries are skipped here because their concrete files depend on the
    repository contents; the CI build itself still packages those via the CLI.
    """
    resources = mod.get("resources", {})
    if not isinstance(resources, dict):
        return []
    sprites = resources.get("sprites", [])
    if not isinstance(sprites, list):
        return []

    expected: list[str] = []
    for sprite in sprites:
        if not isinstance(sprite, str) or any(char in sprite for char in "*?["):
            continue
        base = PurePosixPath(sprite).stem
        if not base:
            continue
        for suffix in ("", "-hd", "-uhd"):
            expected.append(f"resources/{MOD_ID}/{base}{suffix}.png")
    return expected


def check_elf(data: bytes, bits: int, machine: int) -> str:
    if len(data) < 20:
        raise ValueError(f"ELF header is truncated ({len(data)} bytes)")
    if data[:4] != b"\x7fELF":
        raise ValueError("not an ELF file")
    if data[4] != (2 if bits == 64 else 1):
        raise ValueError(f"ELF class {data[4]}, expected {bits}-bit")
    if data[5] != 1:
        raise ValueError("ELF is not little-endian")
    if data[6] != 1:
        raise ValueError("unsupported ELF identification version")

    e_type = int.from_bytes(data[16:18], "little")
    if e_type != ET_DYN:
        raise ValueError(f"e_type={e_type}, expected {ET_DYN} (shared object)")
    e_machine = int.from_bytes(data[18:20], "little")
    if e_machine != machine:
        raise ValueError(f"e_machine={e_machine}, expected {machine}")
    architecture = "AArch64" if machine == EM_AARCH64 else "ARM"
    return f"ELF{bits} little-endian {architecture} shared object"


def check_pe(data: bytes) -> str:
    if len(data) < 64 or data[:2] != b"MZ":
        raise ValueError("not a complete PE file")
    pe_offset = int.from_bytes(data[0x3C:0x40], "little")
    if pe_offset + 6 > len(data) or data[pe_offset : pe_offset + 4] != b"PE\0\0":
        raise ValueError("missing PE signature")
    machine = int.from_bytes(data[pe_offset + 4 : pe_offset + 6], "little")
    if machine != 0x8664:
        raise ValueError(f"PE machine=0x{machine:04x}, expected x86-64 (0x8664)")
    optional_magic_offset = pe_offset + 24
    if optional_magic_offset + 2 > len(data):
        raise ValueError("truncated PE optional header")
    optional_magic = int.from_bytes(data[optional_magic_offset : optional_magic_offset + 2], "little")
    if optional_magic != 0x20B:
        raise ValueError(f"PE optional-header magic=0x{optional_magic:04x}, expected PE32+ (0x20b)")
    return "PE32+ x86-64 (Windows DLL)"


def check_macho(data: bytes) -> str:
    magic = data[:4]
    if magic in (b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf"):
        return "Mach-O 64-bit"
    if magic in (b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca", b"\xca\xfe\xba\xbf", b"\xbf\xba\xfe\xca"):
        return "Mach-O universal"
    raise ValueError(f"not a 64-bit Mach-O file (magic {magic.hex()})")


def check_binary(platform: str, data: bytes) -> str:
    if platform == "android64":
        return check_elf(data, 64, EM_AARCH64)
    if platform == "android32":
        return check_elf(data, 32, EM_ARM)
    if platform == "win":
        return check_pe(data)
    return check_macho(data)


def _validate_zip_paths(infos: list[zipfile.ZipInfo]) -> list[str]:
    errors: list[str] = []
    seen: set[str] = set()
    for info in infos:
        name = info.filename
        if name in seen:
            errors.append(f"duplicate ZIP entry: {name}")
        seen.add(name)

        path = PurePosixPath(name)
        if "\\" in name or path.is_absolute() or ".." in path.parts:
            errors.append(f"unsafe ZIP entry path: {name!r}")
    return errors


def validate_package(
    package: str | os.PathLike[str],
    required_platforms: list[str] | None = None,
    android64_only: bool = False,
) -> tuple[list[str], list[str]]:
    """Return (report lines, errors) for a .geode package."""
    package_path = Path(package)
    required_platforms = required_platforms or []
    errors: list[str] = []
    lines: list[str] = []

    try:
        if not package_path.is_file():
            raise FileNotFoundError(f"package does not exist or is not a file: {package_path}")
        package_size = package_path.stat().st_size
        if package_size == 0:
            raise ValueError("package is empty")

        with zipfile.ZipFile(package_path) as archive:
            infos = archive.infolist()
            if not infos:
                raise ValueError("ZIP archive contains no entries")

            errors.extend(_validate_zip_paths(infos))
            names = {info.filename for info in infos if not info.is_dir()}
            if "mod.json" not in names:
                errors.append("mod.json is missing at the package root (nested wrapper directories are not valid)")

            # Read every member and verify its CRC. CI disables ZIP Zstandard
            # output so the standard-library verifier can fully inspect files.
            try:
                bad_member = archive.testzip()
                if bad_member is not None:
                    errors.append(f"ZIP CRC check failed for {bad_member}")
            except (NotImplementedError, RuntimeError, zipfile.BadZipFile, EOFError) as exc:
                errors.append(f"could not fully validate ZIP members: {exc}")

            mod: Any = None
            if "mod.json" in names:
                try:
                    mod = json.loads(archive.read("mod.json"))
                    errors.extend(validate_manifest(mod))
                    if isinstance(mod, dict):
                        lines.append(
                            f"Mod: {mod.get('name')} {mod.get('version')} "
                            f"({mod.get('id')}) by {mod.get('developer', mod.get('developers'))}"
                        )
                        lines.append(f"Geode {mod.get('geode')} / GD {json.dumps(mod.get('gd'))}")
                        for resource in expected_sprite_files(mod):
                            if resource not in names:
                                errors.append(f"manifest sprite resource is missing from package: {resource}")
                except (zipfile.BadZipFile, KeyError, UnicodeDecodeError, json.JSONDecodeError, NotImplementedError) as exc:
                    errors.append(f"unable to read or parse root mod.json: {exc}")

            found: list[str] = []
            for platform, file_name in PLATFORMS.items():
                if file_name not in names:
                    if platform in required_platforms:
                        errors.append(f"required root binary {file_name} is missing")
                    continue

                try:
                    data = archive.read(file_name)
                    kind = check_binary(platform, data)
                    found.append(platform)
                    lines.append(f"  [ok] {platform:9s} {file_name} - {kind} ({len(data)} bytes)")
                except (ValueError, zipfile.BadZipFile, KeyError, NotImplementedError, RuntimeError) as exc:
                    errors.append(f"{file_name}: {exc}")

            if not found:
                errors.append("the package contains no recognized platform binary")
            if android64_only:
                unexpected = [
                    file_name
                    for platform, file_name in PLATFORMS.items()
                    if platform != "android64" and file_name in names
                ]
                if unexpected:
                    errors.append(
                        "Android64 artifact must not contain desktop or other-ABI binaries: "
                        + ", ".join(unexpected)
                    )
            lines.append(f"Platforms: {', '.join(found) if found else 'none'}")
            lines.insert(0, f"Package: {package_path.name} ({package_size} bytes)")

    except (zipfile.BadZipFile, OSError, ValueError) as exc:
        errors.append(str(exc))

    return lines, errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", help="path to a .geode ZIP package")
    parser.add_argument(
        "--require",
        action="append",
        default=[],
        choices=sorted(PLATFORMS),
        help="require a platform binary (may be repeated)",
    )
    parser.add_argument(
        "--android64-only",
        action="store_true",
        help="reject any binary other than the Android64 binary",
    )
    args = parser.parse_args()

    lines, errors = validate_package(args.package, args.require, args.android64_only)
    report = "\n".join(lines + [f"  [error] {error}" for error in errors])
    print(report)

    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as handle:
            handle.write("```text\n" + report + "\n```\n")
    for error in errors:
        print(f"::error::{error}")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
