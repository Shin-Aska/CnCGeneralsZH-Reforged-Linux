"""Synthetic-only portrait archive and shared release-staging regressions."""
import contextlib
import base64
import json
from functools import partial
import importlib.util
import io
import os
from pathlib import Path
import struct
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

TOOLS = Path(__file__).resolve().parents[1] / "Tools"
sys.path.insert(0, str(TOOLS))
from bigfile import write_archive
from portrait_pack import (PACK_RELATIVE, SOURCE_RELATIVE, validate_pack, require_identical,
                           audit_overlay, source_members, assemble_pack, COMPACT_RELATIVE,
                           COMPACT_MANIFEST, validate_image)
from portrait_encode import write_manifest, encode
from stage_overlay import stage


# A real optimized baseline 4:4:4 RGB JPEG, 20x16. No image library in packaging CI.
JPEG = base64.b64decode(
    '/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAYEBQYFBAYGBQYHBwYIChAKCgkJChQODwwQFxQYGBcUFhYa'
    'HSUfGhsjHBYWICwgIyYnKSopGR8tMC0oMCUoKSj/2wBDAQcHBwoIChMKChMoGhYaKCgoKCgoKCgoKCgo'
    'KCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCj/wAARCAAQABQDAREAAhEBAxEB/8QA'
    'FQABAQAAAAAAAAAAAAAAAAAAAAf/xAAUEAEAAAAAAAAAAAAAAAAAAAAA/8QAFgEBAQEAAAAAAAAAAAAA'
    'AAAAAAUG/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8AlTSogAAAAD//2Q==')


def synthetic_tga(path, width=20, height=16, depth=24, kind=2, origin=0x20):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    header = bytearray(18)
    header[2] = kind
    struct.pack_into("<HH", header, 12, width, height)
    header[16], header[17] = depth, origin
    path.write_bytes(header + bytes([71]) * width * height * (depth // 8))


def synthetic_sources(directory, **options):
    synthetic_tga(Path(directory) / "HDPortrait_SyntheticUnit.tga", **options)
    (Path(directory).parent.parent / "required.tsv").write_text("# Synthetic metadata only\nSyntheticUnit\t10\t8\n")


def synthetic_pack(path, members=None, **options):
    members = members or ["Art/Textures/HDPortrait_SyntheticUnit.tga"]
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temporary:
        image = Path(temporary) / "synthetic.tga"
        synthetic_tga(image, **options)
        write_archive(path, [(name, image) for name in members], report=False)


class PortraitPackTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.data = self.root / "Code/Data"
        (self.data / "INI").mkdir(parents=True)
        self.source = self.data.parent / SOURCE_RELATIVE
        self.archive = self.root / "input.big"
        self.out = self.root / "package"

    def expected_bytes(self):
        stream = io.BytesIO()
        write_archive(stream, source_members(self.source), report=False)
        return stream.getvalue()

    def compact_sources(self):
        synthetic_sources(self.source)
        synthetic_tga(self.source / "HDPortrait_Alpha.tga", depth=32)
        compact = self.source.parent.parent / COMPACT_RELATIVE
        compact.mkdir(parents=True)
        (compact / "HDPortrait_SyntheticUnit.jpg").write_bytes(JPEG)
        shutil.copyfile(self.source / "HDPortrait_Alpha.tga", compact / "HDPortrait_Alpha.tga")
        write_manifest(self.source, compact, encoder_version="test fixture")
        return compact, self.source.parent.parent / COMPACT_MANIFEST

    def test_compact_shared_staging_full_dimensions_and_alpha_preservation(self):
        compact, _ = self.compact_sources()
        stage(self.data, self.out, require_portraits=True)
        members = source_members(self.source, require_coverage=True)
        self.assertEqual({p.suffix for _, p in members}, {".jpg", ".tga"})
        self.assertEqual(validate_image(JPEG, "portrait.jpg"), (20, 16))
        self.assertEqual((compact / "HDPortrait_Alpha.tga").read_bytes(),
                         (self.source / "HDPortrait_Alpha.tga").read_bytes())
        require_identical(self.out / PACK_RELATIVE, self.source)
        first = (self.out / PACK_RELATIVE).read_bytes()
        assemble_pack(self.out / PACK_RELATIVE, self.source)
        self.assertEqual((self.out / PACK_RELATIVE).read_bytes(), first)

    def test_compact_stale_master_and_encoded_bytes_fail_the_release_gate(self):
        compact, _ = self.compact_sources()
        synthetic_tga(self.source / "HDPortrait_SyntheticUnit.tga", origin=0)
        with self.assertRaisesRegex(ValueError, "differs from manifest/master"):
            stage(self.data, self.out, require_portraits=True)
        synthetic_sources(self.source)
        encoded = compact / "HDPortrait_SyntheticUnit.jpg"
        encoded.write_bytes(JPEG[:-2] + b"extra" + JPEG[-2:])
        with self.assertRaisesRegex(ValueError, "differs from manifest/master"):
            source_members(self.source, require_coverage=True)

    def test_compact_missing_duplicate_and_unlisted_artwork_is_rejected(self):
        compact, manifest = self.compact_sources()
        original = manifest.read_text()
        record = json.loads(original)
        record["portraits"].append(record["portraits"][0])
        manifest.write_text(json.dumps(record))
        with self.assertRaisesRegex(ValueError, "duplicate"):
            source_members(self.source)
        record["portraits"] = record["portraits"][:1]
        manifest.write_text(json.dumps(record))
        with self.assertRaisesRegex(ValueError, "coverage"):
            source_members(self.source)
        manifest.write_text(original)
        extra = compact / "HDPortrait_Unlisted.jpg"
        extra.write_bytes(JPEG)
        with self.assertRaisesRegex(ValueError, "coverage"):
            source_members(self.source)
        extra.unlink()
        manifest.unlink()
        with self.assertRaisesRegex(ValueError, "Missing compact"):
            source_members(self.source)

    def test_canonical_release_requires_compact_derivatives(self):
        synthetic_sources(self.source)
        with patch("portrait_pack.CANONICAL_SOURCE", self.source):
            with self.assertRaisesRegex(ValueError, "Missing compact"):
                source_members(self.source, require_coverage=True)
        source_members(self.source, require_coverage=True)  # custom legacy artwork remains supported

    def test_archive_rejects_same_stem_with_different_format(self):
        synthetic_sources(self.source)
        jpeg = self.root / "test.jpg"
        jpeg.write_bytes(JPEG)
        write_archive(self.archive, [("Art/Textures/HDPortrait_SyntheticUnit.jpg", jpeg),
                                    ("Art/Textures/hdportrait_syntheticunit.TGA",
                                     self.source / "HDPortrait_SyntheticUnit.tga")], report=False)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            validate_pack(self.archive)

    def test_jpeg_rejects_progressive_subsampling_bad_dimensions_and_truncation(self):
        start = JPEG.index(b"\xff\xc0")
        for delta, replacement in ((1, b"\xc2"), (11, b"\x22"), (7, b"\x00\x00")):
            modified = JPEG[:start + delta] + replacement + JPEG[start + delta + len(replacement):]
            with self.assertRaises(ValueError):
                validate_image(modified, "portrait.jpg")
        for payload in (JPEG[:-1], JPEG[:start + 8] + b"\xff\xd9", b"not JPEG"):
            with self.assertRaises(ValueError):
                validate_image(payload, "portrait.jpg")

    def test_jpeg_requires_tables_one_baseline_scan_and_final_eoi(self):
        sos = JPEG.index(b"\xff\xda")
        scan = sos + 2 + int.from_bytes(JPEG[sos + 2:sos + 4], "big")
        invalid = [
            JPEG[:scan] + b"\xff\xd9",  # the complete header alone is not an image
            JPEG[:scan] + b"\xff\xd0\xff\xd9",  # restart markers are not entropy
            JPEG[:scan] + b"\xff\xff\xd9",  # fill markers are not entropy
            JPEG[:scan] + b"\x01\xff\xc0\xff\xd9",  # another frame inside the scan
            JPEG[:scan] + b"\x01\xff\xda\xff\xd9",  # multiple scans are not packaged
            JPEG[:-2] + b"\xff\x01\xff\xd9",  # unexpected scan marker
            JPEG + b"trailing",  # EOI must end the member
            JPEG[:scan - 3] + b"\x01\x3f\x00" + JPEG[scan:],
            JPEG[:scan - 3] + b"\x00\x3e\x00" + JPEG[scan:],
            JPEG[:scan - 3] + b"\x00\x3f\x01" + JPEG[scan:],
        ]
        # Remove all DQT or DHT segments while leaving every other segment intact.
        for unwanted in (0xdb, 0xc4):
            kept, offset = [JPEG[:2]], 2
            while offset < sos:
                length = int.from_bytes(JPEG[offset + 2:offset + 4], "big")
                end = offset + 2 + length
                if JPEG[offset + 1] != unwanted:
                    kept.append(JPEG[offset:end])
                offset = end
            invalid.append(b"".join(kept) + JPEG[sos:])
        for payload in invalid:
            with self.subTest(payload=payload[-20:]):
                with self.assertRaisesRegex(ValueError, "portrait JPEG"):
                    validate_image(payload, "portrait.jpg")

    def test_jpeg_scan_accepts_stuffed_ff_and_restart_marker_grammar(self):
        # Structure checking does not decode Huffman coefficients. Hash verification
        # separately fixes the exact authored bytes accepted by release packaging.
        payload = JPEG[:-2] + b"\xff\x00\xff\xd0\xff\xff\xd9"
        self.assertEqual(validate_image(payload, "portrait.jpg"), (20, 16))

    def test_authoring_retries_remove_only_stale_owned_derivatives(self):
        try:
            import PIL
        except ImportError:
            self.skipTest("Pillow not preinstalled; authoring is optional")
        synthetic_sources(self.source)
        optional = self.source / "HDPortrait_Optional.tga"
        synthetic_tga(optional)
        encode(self.source)
        compact = self.source.parent.parent / COMPACT_RELATIVE
        for depth, suffix in ((32, ".tga"), (24, ".jpg")):
            synthetic_sources(self.source, depth=depth)
            encode(self.source)
            names = {p.name for p in compact.iterdir()}
            self.assertEqual(names, {"HDPortrait_SyntheticUnit" + suffix, "HDPortrait_Optional.jpg"})
            source_members(self.source, require_coverage=True)
        optional.unlink()
        encode(self.source)
        self.assertFalse((compact / "HDPortrait_Optional.jpg").exists())
        source_members(self.source, require_coverage=True)
        unknown = compact / "HDPortrait_UserOwned.jpg"
        unknown.write_bytes(b"unknown user artwork")
        synthetic_sources(self.source, depth=32)
        encode(self.source)
        self.assertEqual(unknown.read_bytes(), b"unknown user artwork")
        self.assertFalse((compact / "HDPortrait_SyntheticUnit.jpg").exists())

    def test_authoring_invalid_master_and_modified_stale_file_preserve_prior_output(self):
        try:
            import PIL
        except ImportError:
            self.skipTest("Pillow not preinstalled; authoring is optional")
        synthetic_sources(self.source)
        encode(self.source)
        root = self.source.parent.parent
        compact = root / COMPACT_RELATIVE
        manifest = root / COMPACT_MANIFEST

        def snapshot():
            return {p.name: p.read_bytes() for p in compact.iterdir()}, manifest.read_bytes()

        previous = snapshot()
        # This comes after the valid master alphabetically, so encoding must not
        # publish earlier results before discovering the malformed master.
        synthetic_sources(self.source, width=40, height=32)
        malformed = self.source / "HDPortrait_ZInvalid.tga"
        malformed.write_bytes(b"malformed TGA")
        with self.assertRaises(ValueError):
            encode(self.source)
        self.assertEqual(snapshot(), previous)
        malformed.unlink()
        modified = compact / "HDPortrait_SyntheticUnit.jpg"
        modified.write_bytes(b"user edited prior derivative")
        previous = snapshot()
        synthetic_sources(self.source, depth=32)
        with self.assertRaisesRegex(ValueError, "Refusing to remove modified"):
            encode(self.source)
        self.assertEqual(snapshot(), previous)
        # A new master must not overwrite an existing file the prior manifest
        # never owned, even if its name matches the newly requested derivative.
        synthetic_sources(self.source)
        collision = self.source / "HDPortrait_Collision.tga"
        synthetic_tga(collision)
        unowned = compact / "HDPortrait_Collision.jpg"
        unowned.write_bytes(b"unowned user artwork")
        previous = snapshot()
        with self.assertRaisesRegex(ValueError, "Refusing to overwrite unowned"):
            encode(self.source)
        self.assertEqual(snapshot(), previous)

    def test_authoring_manifest_publication_failure_can_retry_without_overwriting_edits(self):
        try:
            import PIL
        except ImportError:
            self.skipTest("Pillow not preinstalled; authoring is optional")
        synthetic_sources(self.source)
        encode(self.source)
        root = self.source.parent.parent
        compact, manifest = root / COMPACT_RELATIVE, root / COMPACT_MANIFEST
        previous_manifest = manifest.read_bytes()
        synthetic_sources(self.source, depth=32)
        replace = os.replace

        def fail_final_manifest(source, destination):
            if Path(destination) == manifest:
                raise OSError("injected final manifest publication failure")
            replace(source, destination)

        with patch("portrait_encode.os.replace", side_effect=fail_final_manifest):
            with self.assertRaisesRegex(OSError, "injected final manifest"):
                encode(self.source)
        installed = compact / "HDPortrait_SyntheticUnit.tga"
        generated = installed.read_bytes()
        self.assertEqual(generated, (self.source / installed.name).read_bytes())
        self.assertFalse((compact / "HDPortrait_SyntheticUnit.jpg").exists())
        self.assertEqual(manifest.read_bytes(), previous_manifest)
        installed.write_bytes(b"user edited after publication failed")
        with self.assertRaisesRegex(ValueError, "Refusing to overwrite unowned"):
            encode(self.source)
        self.assertEqual(installed.read_bytes(), b"user edited after publication failed")
        self.assertEqual(manifest.read_bytes(), previous_manifest)
        installed.write_bytes(generated)
        encode(self.source)
        source_members(self.source, require_coverage=True)
        self.assertEqual({p.name for p in compact.iterdir()}, {installed.name})

    def test_partial_checkout_build_stage_and_release_gate(self):
        with contextlib.redirect_stderr(io.StringIO()) as messages:
            stage(self.data, self.out)
        self.assertIn("partial checkout", messages.getvalue())
        self.assertFalse((self.out / PACK_RELATIVE).exists())
        self.source.parent.parent.mkdir(parents=True, exist_ok=True)
        (self.source.parent.parent / "required.tsv").write_text("SyntheticUnit\t10\t8\n")
        with self.assertRaisesRegex(ValueError, "1 required HD portraits missing"):
            stage(self.data, self.out, require_portraits=True)

    def test_shared_staging_and_portable_archive_preserve_exact_bytes(self):
        synthetic_sources(self.source)
        synthetic_tga(self.source / "HDPortrait_AnotherUnit.tga", depth=32)
        # Windows staging and POSIX staging call this same implementation.
        stage(self.data, self.out, require_portraits=True)
        self.assertEqual((self.out / PACK_RELATIVE).read_bytes(), self.expected_bytes())
        if sys.platform != "win32":
            self.assertEqual((self.out / PACK_RELATIVE).stat().st_mode & 0o777, 0o644)
        audit_overlay(self.out, self.source)
        linux_overlay = self.root / "linux/share/generals-modernized/overlay"
        stage(self.data, linux_overlay, require_portraits=True)
        self.assertEqual((linux_overlay / PACK_RELATIVE).read_bytes(), (self.out / PACK_RELATIVE).read_bytes())
        archive = self.root / "portable.zip"
        with zipfile.ZipFile(archive, "w") as stream:
            stream.write(self.out / PACK_RELATIVE, PACK_RELATIVE.as_posix())
        with zipfile.ZipFile(archive) as stream:
            self.assertEqual(stream.read(PACK_RELATIVE.as_posix()), self.expected_bytes())
        # A valid differently authored image is still forbidden if its bytes differ.
        synthetic_pack(self.out / PACK_RELATIVE, width=40, height=32)
        with self.assertRaisesRegex(ValueError, "differs from canonical"):
            audit_overlay(self.out, self.source)

    def test_posix_shell_staging_installs_same_canonical_archive(self):
        if sys.platform == "win32":
            self.skipTest("POSIX shell staging")
        synthetic_sources(self.source)
        subprocess.run(["bash", TOOLS / "stage-overlay.sh", self.data, "", self.out], check=True)
        require_identical(self.out / PACK_RELATIVE, self.source)

    def test_unrelated_archives_remain_forbidden(self):
        synthetic_sources(self.source)
        stage(self.data, self.out, require_portraits=True)
        for name in ("INIZH.big", "ReforgedUSA.big", "Portraits/other.big"):
            extra = self.out / name
            extra.parent.mkdir(parents=True, exist_ok=True)
            extra.write_bytes(b"forbidden synthetic marker")
            with self.assertRaisesRegex(ValueError, "Unrelated or retail"):
                audit_overlay(self.out, self.source)
            extra.unlink()

    def test_original_edition_requires_an_overlay_free_of_archives(self):
        with self.assertRaisesRegex(ValueError, "Missing release overlay"):
            audit_overlay(self.out, original_portraits=True)
        synthetic_sources(self.source)
        stage(self.data, self.out, require_portraits=True)
        pack = self.out / PACK_RELATIVE
        pack.unlink()
        audit_overlay(self.out, original_portraits=True)
        for path in (pack, pack.with_name("other.BIG")):
            path.write_bytes(b"unexpected archive")
            with self.assertRaisesRegex(ValueError, "Original Portraits"):
                audit_overlay(self.out, original_portraits=True)
            path.unlink()

    def test_windows_standalones_embed_distinct_payloads_and_use_separate_caches(self):
        spec = importlib.util.spec_from_file_location("windows_package", TOOLS.parents[2] / "Tools/WindowsPackage/package.py")
        packager = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(packager)
        synthetic_sources(self.source)
        stage(self.data, self.out, require_portraits=True)
        (self.out / "generals.exe").write_bytes(b"synthetic game binary")
        (self.out / "runtime.dll").write_bytes(b"synthetic runtime")
        full = self.root / "release/GeneralsModernized.exe"
        original = full.with_name("GeneralsModernized-OriginalPortraits.exe")
        snapshots = {}

        def capture_compiler_input(command, check):
            defines = dict(arg[2:].split("=", 1) for arg in command if arg.startswith("/D"))
            folder, output = Path(defines["STAGE"]), Path(defines["OUTPUT"])
            snapshots[output.name] = {p.relative_to(folder): p.read_bytes() for p in folder.rglob("*") if p.is_file()}
            output.write_text(defines["PACKAGE_ID"])

        with contextlib.redirect_stdout(io.StringIO()), \
             patch.object(packager, "audit_overlay", partial(audit_overlay, source=self.source)), \
             patch.object(packager, "stage_notices"), \
             patch.object(packager.subprocess, "run", side_effect=capture_compiler_input):
            packager.package(self.out, full, self.root, "test compiler")
            hd_key, original_key = full.read_text(), original.read_text()
            self.assertNotEqual(hd_key, original_key)
            hd_files = snapshots[full.name].copy()
            self.assertEqual(hd_files.pop(PACK_RELATIVE), self.expected_bytes())
            self.assertEqual(snapshots[original.name], hd_files)
            self.assertEqual((self.out / PACK_RELATIVE).read_bytes(), self.expected_bytes())  # portable ZIP input

            # Editing only the portraits must invalidate only the full edition's extracted cache.
            synthetic_sources(self.source, width=40, height=32)
            assemble_pack(self.out / PACK_RELATIVE, self.source)
            packager.package(self.out, full, self.root, "test compiler")
            self.assertNotEqual(full.read_text(), hd_key)
            self.assertEqual(original.read_text(), original_key)

    def test_source_directory_rejects_empty_unexpected_and_case_colliding_files(self):
        self.source.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, "empty"):
            source_members(self.source)
        synthetic_sources(self.source)
        extra = self.source / "HDPortrait_SyntheticUnit.dds"
        extra.write_bytes(b"not a TGA")
        with self.assertRaisesRegex(ValueError, "Unexpected"):
            source_members(self.source)
        extra.unlink()
        synthetic_tga(self.source / "hdportrait_syntheticunit.TGA")
        with self.assertRaisesRegex(ValueError, "duplicate"):
            source_members(self.source)

    def test_release_catalogue_requires_coverage_increased_size_and_matching_framing(self):
        synthetic_sources(self.source)
        catalog = self.source.parent.parent / "required.tsv"
        catalog.write_text("# Synthetic expected pictures\nSyntheticUnit\t10\t8\nMissingOther\t20\t16\n")
        with self.assertRaisesRegex(ValueError, "1 required HD portraits missing.*MissingOther"):
            source_members(self.source, require_coverage=True)
        # Partial edited development art still stages without a release coverage claim.
        stage(self.data, self.out)
        catalog.write_text("SyntheticUnit\t10\t8\n")
        for dimensions in ((10, 8), (10, 16), (20, 20)):
            synthetic_tga(self.source / "HDPortrait_SyntheticUnit.tga", width=dimensions[0], height=dimensions[1])
            with self.assertRaisesRegex(ValueError, "undersized/incompatible framing"):
                stage(self.data, self.out, require_portraits=True)
        synthetic_tga(self.source / "HDPortrait_SyntheticUnit.tga", width=21, height=16)
        stage(self.data, self.out, require_portraits=True)  # one source-pixel aspect rounding
        catalog.write_text("SyntheticUnit\t10\t8\nsyntheticunit\t10\t8\n")
        with self.assertRaisesRegex(ValueError, "duplicate"):
            source_members(self.source, require_coverage=True)

    def test_members_cannot_supply_ini_retail_atlases_dds_or_traversal(self):
        for member in ("Data/INI/CommandButton.ini", "Art/Textures/SAUserInterface.tga",
                       "Art/Textures/HDPortrait_Unit.dds", "../Art/Textures/HDPortrait_Unit.tga",
                       "Art/Textures/subdir/HDPortrait_Unit.tga"):
            synthetic_pack(self.archive, [member])
            with self.assertRaisesRegex(ValueError, "Unexpected or duplicate"):
                validate_pack(self.archive)
        synthetic_pack(self.archive, ["Art/Textures/HDPortrait_Unit.tga", "art/textures/hdportrait_unit.TGA"])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            validate_pack(self.archive)

    def test_tga_format_truncation_and_member_bounds(self):
        for options in ({"kind": 10}, {"depth": 8}, {"width": 0}, {"width": 4097},
                        {"origin": 0x40}, {"origin": 0x21}):
            synthetic_pack(self.archive, **options)
            with self.assertRaisesRegex(ValueError, "Unsupported"):
                validate_pack(self.archive)
        synthetic_pack(self.archive)
        self.archive.write_bytes(self.archive.read_bytes()[:-1])
        with self.assertRaises(ValueError):
            validate_pack(self.archive)
        synthetic_pack(self.archive)
        payload = bytearray(self.archive.read_bytes())
        struct.pack_into(">I", payload, 16, 16)  # payload points into its own member index
        self.archive.write_bytes(payload)
        with self.assertRaisesRegex(ValueError, "overlaps index"):
            validate_pack(self.archive)

    def test_standard_optional_tga_footer_is_accepted(self):
        synthetic_pack(self.archive)
        payload = bytearray(self.archive.read_bytes())
        footer = bytes(8) + b"TRUEVISION-XFILE.\0"
        struct.pack_into("<I", payload, 4, len(payload) + len(footer))
        size, = struct.unpack_from(">I", payload, 20)
        struct.pack_into(">I", payload, 20, size + len(footer))
        self.archive.write_bytes(payload + footer)
        self.assertEqual(len(validate_pack(self.archive)), 1)

    def test_all_standard_pixel_origins_are_accepted(self):
        for origin in (0, 0x10, 0x20, 0x30):
            synthetic_pack(self.archive, origin=origin)
            self.assertEqual(len(validate_pack(self.archive)), 1)

    def test_png_to_tga_with_preinstalled_pillow(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest("Pillow not preinstalled; footer and RGB/RGBA format checked by synthetic fixtures")
        for mode, color in (("RGB", (30, 70, 120)), ("RGBA", (30, 70, 120, 170))):
            png, tga = self.root / "source.png", self.root / "portrait.tga"
            Image.new(mode, (20, 16), color).save(png)
            with Image.open(png) as image:
                image.convert(mode).save(tga, compression=None)
            self.archive.parent.mkdir(parents=True, exist_ok=True)
            with contextlib.redirect_stdout(io.StringIO()):
                write_archive(self.archive, [("Art/Textures/HDPortrait_SyntheticUnit.tga", tga)])
            self.assertEqual(len(validate_pack(self.archive)), 1)

    def test_stale_pack_does_not_mask_missing_source(self):
        synthetic_sources(self.source)
        stage(self.data, self.out, require_portraits=True)
        shutil.rmtree(self.source)
        with self.assertRaises(ValueError):
            stage(self.data, self.out, update_package=True, require_portraits=True)
        with contextlib.redirect_stderr(io.StringIO()):
            stage(self.data, self.out, update_package=True)
        self.assertFalse((self.out / PACK_RELATIVE).exists())


if __name__ == "__main__":
    unittest.main()
