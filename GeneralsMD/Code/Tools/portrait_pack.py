"""Stage deterministic, pre-encoded portraits; image encoders are authoring tools only."""
import argparse
import hashlib
import filecmp
import json
from pathlib import Path
import re
import struct
import os
import tempfile

from bigfile import _read_index, write_archive, archive_digest

PACK_RELATIVE = Path("Portraits/modernizedimageportraits.big")
SOURCE_RELATIVE = Path("Portraits/Art/Textures")
CANONICAL_SOURCE = Path(__file__).resolve().parents[1] / SOURCE_RELATIVE
LINUX_PACK = Path("share/generals-modernized/overlay") / PACK_RELATIVE
MEMBER = re.compile(r"Art/Textures/HDPortrait_([A-Za-z0-9_.-]+)\.(tga|jpg)\Z", re.IGNORECASE)
COMPACT_RELATIVE = Path("Compact/Art/Textures")
COMPACT_MANIFEST = "compact-manifest.json"
RECIPE = {"encoder": "Pillow", "mode": "RGB", "format": "JPEG", "quality": 80,
          "subsampling": 0, "optimize": True, "progressive": False,
          "alpha": "copy original 32-bit TGA bytes", "resize": False}


def validate_pack(path):
    path = Path(path)
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"Missing regular finished portrait pack: {path}; supply project-owned artwork before packaging")
    with path.open("rb") as stream:
        entries = list(_read_index(stream))
        index_end = stream.tell()
        if not entries:
            raise ValueError(f"Portrait pack is empty: {path}")
        names, stems, spans = set(), set(), []
        for name, offset, size in entries:
            portable = name.replace("\\", "/")
            match = MEMBER.fullmatch(portable)
            if (not match or ".." in match[1] or len(match[1]) >= 128
                    or match[1].lower() in stems):
                raise ValueError(f"Unexpected or duplicate portrait member: {name}")
            names.add(portable.lower())
            stems.add(match[1].lower())
            if offset < index_end or size < 18:
                raise ValueError(f"Portrait member overlaps index or is truncated: {name}")
            spans.append((offset, offset + size))
            stream.seek(offset)
            validate_image(stream.read(size), name)
        for left, right in zip(sorted(spans), sorted(spans)[1:]):
            if left[1] > right[0]:
                raise ValueError("Portrait members overlap")
    return names


def validate_tga(header, size, name):
    if len(header) != 18:
        raise ValueError(f"Truncated portrait TGA: {name}")
    width, height = struct.unpack_from("<HH", header, 12)
    depth = header[16]
    if not (header[1] == 0 and header[2] == 2 and depth in (24, 32)
            and not header[17] & 0xc0 and (header[17] & 15) <= depth - 24
            and 0 < width <= 4096 and 0 < height <= 4096
            and size >= 18 + header[0] + width * height * (depth // 8)):
        raise ValueError(f"Unsupported/truncated portrait TGA: {name}")


def validate_image(data, name):
    """Check TGA or one-scan baseline 8-bit 4:4:4 JPEG structure without decoding."""
    if name.lower().endswith(".tga"):
        validate_tga(data[:18], len(data), name)
        return struct.unpack_from("<HH", data, 12)
    if not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
        raise ValueError(f"Unsupported/truncated portrait JPEG: {name}")
    offset, dimensions = 2, None
    quantization, huffman = False, False
    while offset < len(data) - 2:
        if data[offset] != 255:
            break
        while offset < len(data) and data[offset] == 255:
            offset += 1
        if offset + 3 > len(data):
            break
        marker = data[offset]
        if marker in (0, 0xd8, 0xd9) or 0xd0 <= marker <= 0xd7:
            break
        length = int.from_bytes(data[offset + 1:offset + 3], "big")
        if length < 2 or offset + 1 + length > len(data):
            break
        segment = data[offset + 3:offset + 1 + length]
        if 0xc0 <= marker <= 0xcf and marker != 0xc4:
            if (marker != 0xc0 or dimensions is not None or len(segment) != 15
                    or segment[0] != 8 or segment[5] != 3
                    or any(segment[i] != 0x11 for i in (7, 10, 13))):
                raise ValueError(f"Unsupported portrait JPEG (requires baseline RGB 4:4:4): {name}")
            height, width = struct.unpack_from(">HH", segment, 1)
            if not (0 < width <= 4096 and 0 < height <= 4096):
                raise ValueError(f"Unsupported portrait JPEG dimensions: {name}")
            dimensions = width, height
        if marker == 0xdb:
            quantization = True
        elif marker == 0xc4:
            huffman = True
        elif marker == 0xda:
            if (dimensions is None or not quantization or not huffman
                    or len(segment) != 10 or segment[0] != 3
                    or segment[-3:] != b"\x00\x3f\x00"):
                break
            # Check every scan marker. Stuffed FF and restart markers are allowed;
            # a later frame/scan cannot change the dimensions validated above.
            scan, entropy = offset + 1 + length, False
            while scan < len(data):
                if data[scan] != 255:
                    entropy = True
                    scan += 1
                    continue
                scan += 1
                while scan < len(data) and data[scan] == 255:
                    scan += 1
                if scan == len(data):
                    break
                code = data[scan]
                scan += 1
                if code == 0:
                    entropy = True
                    continue
                if 0xd0 <= code <= 0xd7:
                    continue
                if code == 0xd9 and scan == len(data) and entropy:
                    return dimensions
                break
            break
        offset += 1 + length
    raise ValueError(f"Unsupported/truncated portrait JPEG: {name}")


def file_digest(path):
    result = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(chunk)
    return result.hexdigest()


def compact_members(source, masters):
    """Verify encoded bytes and their one-to-one relationship to untouched masters."""
    root = source.parent.parent
    manifest = root / COMPACT_MANIFEST
    compact = root / COMPACT_RELATIVE
    if manifest.is_symlink() or not manifest.is_file() or compact.is_symlink() or not compact.is_dir():
        raise ValueError(f"Missing compact portrait artwork or manifest: {root}")
    try:
        record = json.loads(manifest.read_text(encoding="utf-8"))
    except (ValueError, UnicodeError) as error:
        raise ValueError(f"Invalid compact portrait manifest: {manifest}") from error
    if (not isinstance(record, dict) or record.get("version") != 1 or record.get("recipe") != RECIPE
            or not isinstance(record.get("portraits"), list)):
        raise ValueError(f"Invalid compact portrait manifest schema/recipe: {manifest}")
    expected = {file.name: file for _, file in masters}
    members, seen, encoded_names = [], set(), set()
    for row in record["portraits"]:
        if not isinstance(row, dict):
            raise ValueError("Invalid compact portrait manifest row")
        master_name, encoded_name = row.get("master"), row.get("encoded")
        if not isinstance(encoded_name, str) or not isinstance(master_name, str):
            raise ValueError("Invalid compact portrait manifest name")
        match = MEMBER.fullmatch("Art/Textures/" + encoded_name)
        if (master_name not in expected or master_name in seen or not match
                or ".." in match[1] or len(match[1]) >= 128
                or encoded_name.lower() in encoded_names
                or Path(encoded_name).stem != Path(master_name).stem):
            raise ValueError(f"Unexpected or duplicate compact portrait: {encoded_name}")
        master, encoded = expected[master_name], compact / encoded_name
        if not encoded.is_file() or encoded.is_symlink():
            raise ValueError(f"Missing regular compact portrait: {encoded}")
        dimensions = validate_image(encoded.read_bytes(), encoded.name)
        with master.open("rb") as stream:
            header = stream.read(18)
        master_dimensions = struct.unpack_from("<HH", header, 12)
        if (list(dimensions) != row.get("dimensions") or dimensions != master_dimensions
                or (header[16] == 32) != encoded_name.lower().endswith(".tga")
                or file_digest(master) != row.get("master_sha256")
                or file_digest(encoded) != row.get("encoded_sha256")
                or (header[16] == 32 and not filecmp.cmp(master, encoded, shallow=False))):
            raise ValueError(f"Compact portrait differs from manifest/master: {encoded_name}")
        seen.add(master_name)
        encoded_names.add(encoded_name.lower())
        members.append(("Art\\Textures\\" + encoded_name, encoded))
    actual_files = {file.name for file in compact.iterdir()}
    expected_files = {Path(name.replace("\\", "/")).name for name, _ in members}
    if seen != set(expected) or actual_files != expected_files:
        raise ValueError("Compact portrait coverage differs from master artwork")
    return members


def required_portraits(catalog):
    required = {}
    if not Path(catalog).is_file():
        raise ValueError(f"Missing required portrait catalogue: {catalog}")
    for line_number, line in enumerate(Path(catalog).read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) != 3:
            raise ValueError(f"Invalid portrait catalogue row {catalog}:{line_number}")
        name, width, height = fields
        match = MEMBER.fullmatch("Art/Textures/HDPortrait_" + name + ".tga")
        if not match or ".." in name or len(name) >= 128 or name.lower() in required:
            raise ValueError(f"Invalid/duplicate portrait catalogue name: {name}")
        try:
            width, height = int(width), int(height)
        except ValueError:
            raise ValueError(f"Invalid portrait catalogue dimensions: {name}") from None
        if not (0 < width <= 4096 and 0 < height <= 4096):
            raise ValueError(f"Invalid portrait catalogue dimensions: {name}")
        required[name.lower()] = (name, width, height)
    if not required:
        raise ValueError(f"Required portrait catalogue is empty: {catalog}")
    return required


def missing_portraits(missing):
    return ValueError(f"{len(missing)} required HD portraits missing (examples: {', '.join(sorted(missing)[:5])})")


def source_members(source=CANONICAL_SOURCE, require_coverage=False):
    source = Path(source)
    required = required_portraits(source.parent.parent / "required.tsv") if require_coverage else {}
    if not source.is_dir() or source.is_symlink():
        if required:
            raise missing_portraits([row[0] for row in required.values()])
        raise ValueError(f"Missing finished portrait source directory: {source}; supply project-owned artwork before packaging")
    members, seen = [], set()
    for file in sorted(source.iterdir()):
        member = "Art/Textures/" + file.name
        match = MEMBER.fullmatch(member)
        if (not file.is_file() or file.is_symlink() or not match or ".." in match[1]
                or len(match[1]) >= 128 or match[2].lower() != "tga" or match[1].lower() in seen):
            raise ValueError(f"Unexpected or duplicate portrait source: {file}")
        seen.add(match[1].lower())
        if file.stat().st_size >= 100 * 1024 * 1024:
            raise ValueError(f"Portrait source exceeds GitHub's individual blob limit: {file}")
        with file.open("rb") as stream:
            validate_tga(stream.read(18), file.stat().st_size, file.name)
        members.append((member.replace("/", "\\"), file))
    if not members:
        if required:
            raise missing_portraits([row[0] for row in required.values()])
        raise ValueError(f"Missing finished portrait artwork: {source} is empty")
    if required:
        present = {MEMBER.fullmatch(name.replace("\\", "/"))[1].lower(): file for name, file in members}
        missing = [row[0] for key, row in required.items() if key not in present]
        if missing:
            raise missing_portraits(missing)
        incompatible = []
        for key, (name, original_width, original_height) in required.items():
            with present[key].open("rb") as stream:
                width, height = struct.unpack_from("<HH", stream.read(18), 12)
            if (width <= original_width or height <= original_height
                    or abs(width * original_height - height * original_width) > max(original_width, original_height)):
                incompatible.append(f"{name}: {width}x{height} vs original {original_width}x{original_height}")
        if incompatible:
            raise ValueError(f"{len(incompatible)} HD portraits have undersized/incompatible framing (examples: {'; '.join(incompatible[:5])})")
    compact_root = source.parent.parent
    if (compact_root / "Compact").exists() or (compact_root / COMPACT_MANIFEST).exists():
        return compact_members(source, members)
    if require_coverage and source.resolve() == CANONICAL_SOURCE.resolve():
        raise ValueError(f"Missing compact portrait artwork or manifest: {compact_root}")
    return members


def assemble_pack(destination, source=CANONICAL_SOURCE):
    members = source_members(source)
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=destination.parent, delete=False) as temporary:
        name = temporary.name
    try:
        write_archive(name, members, report=False)
        os.chmod(name, 0o644)  # packaged resources must be readable by every installed-game user
        # Leave identical staging output untouched, including its incremental-build timestamp.
        if destination.is_file() and not destination.is_symlink() and filecmp.cmp(destination, name, shallow=False):
            return
        os.replace(name, destination)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def require_identical(pack, source=CANONICAL_SOURCE):
    members = source_members(source, require_coverage=True)
    validate_pack(pack)
    if file_digest(pack) != archive_digest(members):
        raise ValueError(f"Pack differs from canonical finished artwork: {pack}")


def audit_overlay(folder, source=CANONICAL_SOURCE, *, original_portraits=False):
    folder = Path(folder)
    if not folder.is_dir():
        raise ValueError(f"Missing release overlay: {folder}")
    if not original_portraits:
        require_identical(folder / PACK_RELATIVE, source)
    for path in folder.rglob("*"):
        if path.suffix.lower() != ".big":
            continue
        if original_portraits:
            raise ValueError(f"Original Portraits edition contains an archive: {path}")
        if path.relative_to(folder) != PACK_RELATIVE:
            raise ValueError(f"Unrelated or retail archive forbidden in release overlay: {path}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("validate", "validate-source", "assemble", "verify",
                                              "audit-overlay", "audit-original-overlay"))
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    try:
        if args.operation == "validate":
            validate_pack(args.path)
        elif args.operation == "validate-source":
            source_members(args.path, require_coverage=True)
        elif args.operation == "assemble":
            assemble_pack(args.path)
        elif args.operation == "verify":
            require_identical(args.path)
        else:
            audit_overlay(args.path, original_portraits=args.operation == "audit-original-overlay")
    except (OSError, ValueError) as error:
        parser.exit(1, f"portrait pack: {error}\n")
