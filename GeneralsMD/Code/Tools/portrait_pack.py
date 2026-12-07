"""Assemble/verify finished tracked TGA portraits without transforming their pixels."""
import argparse
import hashlib
import filecmp
from pathlib import Path
import re
import struct
import os
import tempfile

from bigfile import _read_index, write_archive, archive_digest

PACK_RELATIVE = Path("Portraits/modernizedimageportraits.big")
SOURCE_RELATIVE = Path("Portraits/Art/Textures")
CANONICAL_SOURCE = Path(__file__).resolve().parents[1] / SOURCE_RELATIVE
LINUX_PACK = Path("share/zero-hour-reforged/overlay") / PACK_RELATIVE
MEMBER = re.compile(r"Art/Textures/HDPortrait_([A-Za-z0-9_.-]+)\.tga\Z", re.IGNORECASE)


def validate_pack(path):
    path = Path(path)
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"Missing regular finished portrait pack: {path}; supply project-owned artwork before packaging")
    with path.open("rb") as stream:
        entries = list(_read_index(stream))
        index_end = stream.tell()
        if not entries:
            raise ValueError(f"Portrait pack is empty: {path}")
        names, spans = set(), []
        for name, offset, size in entries:
            portable = name.replace("\\", "/")
            match = MEMBER.fullmatch(portable)
            if (not match or ".." in match[1] or len(match[1]) >= 128
                    or portable.lower() in names):
                raise ValueError(f"Unexpected or duplicate portrait member: {name}")
            names.add(portable.lower())
            if offset < index_end or size < 18:
                raise ValueError(f"Portrait member overlaps index or is truncated: {name}")
            spans.append((offset, offset + size))
            stream.seek(offset)
            header = stream.read(18)
            validate_tga(header, size, name)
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
                or len(match[1]) >= 128 or member.lower() in seen):
            raise ValueError(f"Unexpected or duplicate portrait source: {file}")
        seen.add(member.lower())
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
    result = hashlib.sha256()
    with Path(pack).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            result.update(chunk)
    if result.hexdigest() != archive_digest(members):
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
