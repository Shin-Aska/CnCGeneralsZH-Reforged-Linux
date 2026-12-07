"""Embed a freshly staged Windows runtime in a single GUI executable."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parents[1]
CODE = REPO / "GeneralsMD/Code"
sys.path.insert(0, str(CODE / "Tools"))
from portrait_pack import audit_overlay


def stage_notices(stage, compiler_bin):
    licenses = stage / "licenses"
    licenses.mkdir()
    for name in ("LICENSE.md", "NOTICE.md"):
        shutil.copyfile(REPO / name, licenses / name)
    sources = CODE / "Libraries/Source"
    for library, source in {
        "FFmpeg": "FFmpeg/dist/LICENSE.txt",
        "SDL3": "SDL3/LICENSE.txt",
        "SDL_shadercross": "SDL_shadercross/LICENSE.txt",
        "glslang": "glslang/LICENSE.txt",
        "SPIRV-Cross": "SPIRV-Cross/LICENSE",
        "miniaudio": "miniaudio/LICENSE",
        "GameSpy": "GameSpy/LICENSE",
        "mbedTLS": "mbedtls/LICENSE",
    }.items():
        shutil.copyfile(sources / source, licenses / (library + ".txt"))
    for library, header in (("zlib", "Compression/ZLib/zlib.h"),
                            ("LZH-Light", "Compression/LZHCompress/CompLibHeader/lzhl.h")):
        text = (sources / header).read_bytes()
        notice, end, _ = text.partition(b"*/")
        if not end or not notice.startswith(b"/*"):
            raise ValueError(f"Missing license header in {header}")
        (licenses / (library + ".txt")).write_bytes(notice + end + b"\n")
    for library in ("gcc", "mcfgthread", "mingw-w64"):
        shutil.copytree(compiler_bin.parent / "licenses" / library, licenses / library)


def package(stage, output, compiler_bin, configured_nsis=None):
    # Both the installer and the portable ZIP consume this same checked staging tree.
    audit_overlay(stage)
    makensis = configured_nsis or os.environ.get("MAKENSIS") or shutil.which("makensis")
    if not makensis:
        for key in ("ProgramFiles(x86)", "ProgramFiles"):
            candidate = Path(os.environ.get(key, "")) / "NSIS/makensis.exe"
            if candidate.is_file():
                makensis = str(candidate)
                break
    if not makensis:
        raise SystemExit("Install NSIS 3 or set MAKENSIS to the path to makensis.exe.")

    stage_notices(stage, compiler_bin)
    digest = hashlib.sha256()
    for file in sorted(stage.rglob("*")):
        if file.is_file():
            digest.update(file.relative_to(stage).as_posix().encode("utf-8") + bytes(1))
            with file.open("rb") as payload:
                file_hash = hashlib.sha256()
                for chunk in iter(lambda: payload.read(1024 * 1024), b""):
                    file_hash.update(chunk)
                digest.update(file_hash.digest())
    package_id = digest.hexdigest()
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temporary:
        exe = Path(temporary) / output.name
        subprocess.run([makensis, "/V2", f"/DSTAGE={stage}", f"/DOUTPUT={exe}",
                        f"/DPACKAGE_ID={package_id}", f"/DGAME_ICON={CODE / 'Main/Generals.ico'}",
                        str(TOOLS / "Standalone.nsi")], check=True)
        os.replace(exe, output)
    print(f"Runtime cache key {package_id}")
    print(f"Published {output} ({output.stat().st_size:,} bytes).")


if __name__ == "__main__":
    package(*(Path(arg).resolve() for arg in sys.argv[1:]))
