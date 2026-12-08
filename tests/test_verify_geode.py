import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from ci.verify_geode import (
    MOD_ID,
    check_binary,
    expected_sprite_files,
    validate_manifest,
    validate_package,
)


class VerifyGeodeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.repo_root = Path(__file__).resolve().parents[1]
        cls.manifest = json.loads((cls.repo_root / "mod.json").read_text(encoding="utf-8"))

    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp_dir.cleanup)
        self.package = Path(self.temp_dir.name) / f"{MOD_ID}.geode"

    @staticmethod
    def make_elf64(machine=183):
        """Return a minimal ELF64 shared-object header for architecture tests."""
        data = bytearray(64)
        data[0:4] = b"\x7fELF"
        data[4] = 2  # ELFCLASS64
        data[5] = 1  # little-endian
        data[6] = 1  # current ELF identification version
        data[16:18] = (3).to_bytes(2, "little")  # ET_DYN
        data[18:20] = machine.to_bytes(2, "little")
        return bytes(data)

    def write_package(self, manifest=None, binary=None, prefix="", include_resources=True):
        manifest = self.manifest if manifest is None else manifest
        binary = self.make_elf64() if binary is None else binary
        with zipfile.ZipFile(self.package, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(f"{prefix}mod.json", json.dumps(manifest))
            archive.writestr(f"{prefix}{MOD_ID}.android64.so", binary)
            if include_resources:
                for resource in expected_sprite_files(manifest):
                    archive.writestr(f"{prefix}{resource}", b"test-png-payload")
        return self.package

    def test_current_manifest_uses_geode_6_dependency_object(self):
        self.assertIsInstance(self.manifest["dependencies"], dict)
        self.assertEqual(validate_manifest(self.manifest), [])

    def test_goal_label_default_is_exactly_goal_exclamation(self):
        setting = self.manifest["settings"]["goal-label"]
        self.assertEqual(setting["type"], "string")
        self.assertEqual(setting["default"], "Goal!")

    def test_legacy_dependency_array_is_rejected(self):
        legacy = dict(self.manifest)
        legacy["dependencies"] = [
            {
                "id": "geode.node-ids",
                "version": ">=v1.24.0",
                "importance": "required",
            }
        ]
        errors = validate_manifest(legacy)
        self.assertTrue(any('"dependencies" must be an object' in error for error in errors))

    def test_legacy_importance_key_is_rejected_in_geode6_dependency_object(self):
        legacy = dict(self.manifest)
        legacy["dependencies"] = {
            "geode.node-ids": {
                "version": ">=v1.24.0",
                "importance": "required",
            }
        }
        errors = validate_manifest(legacy)
        self.assertTrue(any("unknown Geode 6 field" in error for error in errors))

    def test_valid_android64_package_passes_structure_crc_manifest_and_abi_checks(self):
        self.write_package()
        lines, errors = validate_package(
            self.package, required_platforms=["android64"], android64_only=True
        )
        self.assertEqual(errors, [])
        self.assertTrue(any("ELF64 little-endian AArch64" in line for line in lines))

    def test_android64_rejects_arm32_binary(self):
        self.write_package(binary=self.make_elf64(machine=40))
        _, errors = validate_package(self.package, required_platforms=["android64"])
        self.assertTrue(any("expected 183" in error for error in errors))

    def test_missing_manifest_sprite_resource_fails_validation(self):
        self.write_package(include_resources=False)
        _, errors = validate_package(self.package, required_platforms=["android64"])
        self.assertTrue(any("manifest sprite resource is missing" in error for error in errors))

    def test_android64_artifact_rejects_desktop_binary(self):
        self.write_package()
        with zipfile.ZipFile(self.package, "a", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(f"{MOD_ID}.dll", b"MZ" + bytes(64))
        _, errors = validate_package(
            self.package, required_platforms=["android64"], android64_only=True
        )
        self.assertTrue(any("must not contain desktop" in error for error in errors))

    def test_nested_wrapper_directory_is_not_accepted(self):
        self.write_package(prefix="nested/")
        _, errors = validate_package(self.package, required_platforms=["android64"])
        self.assertTrue(any("mod.json is missing at the package root" in error for error in errors))

    def test_corrupt_or_non_zip_file_is_rejected(self):
        self.package.write_bytes(b"not a Geode package")
        _, errors = validate_package(self.package, required_platforms=["android64"])
        self.assertTrue(errors)

    def test_member_crc_corruption_is_reported(self):
        with zipfile.ZipFile(self.package, "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr("entry.bin", b"CRC_PAYLOAD_CONTENT")
        contents = bytearray(self.package.read_bytes())
        offset = contents.index(b"CRC_PAYLOAD_CONTENT")
        contents[offset] ^= 0x01
        self.package.write_bytes(contents)
        _, errors = validate_package(self.package)
        self.assertTrue(any("ZIP CRC check failed" in error for error in errors))

    def test_android64_binary_checker_requires_elf64_aarch64(self):
        self.assertIn("AArch64", check_binary("android64", self.make_elf64()))
        with self.assertRaisesRegex(ValueError, "expected 183"):
            check_binary("android64", self.make_elf64(machine=40))


if __name__ == "__main__":
    unittest.main()
