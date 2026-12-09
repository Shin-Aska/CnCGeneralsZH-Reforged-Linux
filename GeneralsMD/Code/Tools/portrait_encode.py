"""Author compact portrait derivatives. Packaging never imports Pillow or runs this tool.

Requires an already installed Pillow. Preserve the tracked TGA masters; regenerate
and review Compact plus compact-manifest.json together after editing artwork.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import tempfile

from portrait_pack import (CANONICAL_SOURCE, COMPACT_RELATIVE, COMPACT_MANIFEST,
                           MEMBER, RECIPE, file_digest, validate_tga, validate_image)


def write_manifest(source, compact, *, encoder_version, destination=None):
    rows = []
    for master in sorted(source.iterdir()):
        data = master.read_bytes()
        validate_tga(data[:18], len(data), master.name)
        encoded = compact / (master.name if data[16] == 32 else master.stem + ".jpg")
        dimensions = struct.unpack_from("<HH", data, 12)
        if validate_image(encoded.read_bytes(), encoded.name) != dimensions:
            raise ValueError(f"Encoded portrait dimensions differ from master: {encoded}")
        rows.append({"master": master.name, "master_sha256": file_digest(master),
                     "encoded": encoded.name, "encoded_sha256": file_digest(encoded),
                     "dimensions": list(dimensions)})
    manifest = destination or source.parent.parent / COMPACT_MANIFEST
    manifest.write_text(json.dumps({"version": 1, "recipe": RECIPE,
                                   "encoder_version": encoder_version, "portraits": rows},
                                  indent=2) + "\n", encoding="utf-8", newline="\n")


def encode(source=CANONICAL_SOURCE):
    import PIL
    from PIL import Image
    source = Path(source)
    root = source.parent.parent
    compact, manifest = root / COMPACT_RELATIVE, root / COMPACT_MANIFEST
    owned = {}
    if manifest.exists():
        record = json.loads(manifest.read_text(encoding="utf-8"))
        if (not isinstance(record, dict) or record.get("version") != 1
                or record.get("recipe") != RECIPE or not isinstance(record.get("portraits"), list)):
            raise ValueError("Invalid prior compact portrait manifest; cannot determine owned derivatives")
        for row in record["portraits"]:
            name = row.get("encoded") if isinstance(row, dict) else None
            match = MEMBER.fullmatch("Art/Textures/" + name) if isinstance(name, str) else None
            if not match or ".." in match[1] or name in owned:
                raise ValueError("Invalid prior compact portrait manifest ownership")
            owned[name] = row.get("encoded_sha256")
    # Encode and validate every master before touching the previous derivatives or
    # manifest. A malformed edited master must leave the last successful output intact.
    with tempfile.TemporaryDirectory(prefix=".portrait-encode-", dir=root) as temporary:
        staged = Path(temporary) / "members"
        staged.mkdir()
        seen = set()
        for master in sorted(source.iterdir()):
            match = MEMBER.fullmatch("Art/Textures/" + master.name)
            if (not match or match[2].lower() != "tga" or ".." in match[1]
                    or match[1].lower() in seen or master.is_symlink() or not master.is_file()):
                raise ValueError(f"Unexpected or duplicate portrait master: {master}")
            seen.add(match[1].lower())
            data = master.read_bytes()
            validate_tga(data[:18], len(data), master.name)
            if data[16] == 32:
                shutil.copyfile(master, staged / master.name)
            else:
                with Image.open(master) as image:
                    image.convert("RGB").save(staged / (master.stem + ".jpg"), format="JPEG",
                                              quality=80, subsampling=0, optimize=True, progressive=False)
        if not seen:
            raise ValueError("Missing finished portrait artwork: source is empty")
        staged_manifest = Path(temporary) / COMPACT_MANIFEST
        write_manifest(source, staged, encoder_version=PIL.__version__, destination=staged_manifest)
        for file in staged.iterdir():
            target = compact / file.name
            if file.name not in owned and (target.exists() or target.is_symlink()):
                # A failed final manifest replacement may leave an already-generated
                # target behind. Exact bytes make that retry safe; preserve edits.
                if (target.is_symlink() or not target.is_file()
                        or file_digest(target) != file_digest(file)):
                    raise ValueError(f"Refusing to overwrite unowned portrait derivative: {target}")
        stale = []
        for name in owned.keys() - {file.name for file in staged.iterdir()}:
            previous = compact / name
            if not previous.exists() and not previous.is_symlink():
                continue
            if (previous.is_symlink() or not previous.is_file()
                    or file_digest(previous) != owned[name]):
                raise ValueError(f"Refusing to remove modified prior portrait derivative: {previous}")
            stale.append(previous)
        # Only stale files whose exact bytes the previous manifest owned are removed.
        # Unknown files remain untouched for the normal package audit to report.
        compact.mkdir(parents=True, exist_ok=True)
        for file in staged.iterdir():
            os.replace(file, compact / file.name)
        for previous in stale:
            previous.unlink()
        os.replace(staged_manifest, manifest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", nargs="?", type=Path, default=CANONICAL_SOURCE)
    args = parser.parse_args()
    encode(args.source)
