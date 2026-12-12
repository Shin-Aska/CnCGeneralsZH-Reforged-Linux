# Finished portrait archive

The 525 TGA masters in `Art/Textures/HDPortrait_<mapped_image_name>.tga`
preserve the supplied retouches at 4× or 8× the original dimensions. Keep these
masters intact. Packages use the ready-to-ship derivatives in
`Compact/Art/Textures`: 521 full-resolution RGB JPEGs at quality 80, baseline,
4:4:4 sampling, plus four original RGBA TGAs copied byte for byte. No picture is
resized. The JPEG conversion is lossy; the TGA masters remain the editing source.

The shared Linux and Windows stager assembles these tracked bytes into
`Portraits/modernizedimageportraits.big` inside the game overlay. The Windows
portable ZIP and HD standalone carry the same BIG bytes; on Linux its path is
`share/generals-modernized/overlay/Portraits/modernizedimageportraits.big`.
The smaller Original Portraits AppImage and Windows executable omit the archive
and use the portraits from the player's installed games.

`compact-manifest.json` records the encoding recipe, encoder version, original
master SHA-256, derivative SHA-256 and unchanged dimensions for every picture.
Staging checks the one-to-one relationship, both hashes, dimensions and retained
alpha bytes before assembling the archive. Release auditing validates archive
members and compares its SHA-256 with the deterministic writer's output from
those tracked derivatives. CI and release packaging use Python's standard
library; they never run an image encoder or need Pillow.

`required.tsv` lists minimum release coverage as tab-separated mapped-image name,
original width and original height; `#` lines are comments. Every listed name
must be present, with both dimensions increased and the original aspect ratio
preserved within one source pixel of rounding. Extra valid portraits are allowed.
Only `Art/Textures/HDPortrait_<mapped_image_name>.jpg` and `.tga` archive members
are permitted. Names are case insensitive and each mapped-image stem may occur
only once, including across formats. No mapping INIs, gameplay files, retail
atlases, DDS siblings, padding or unrelated archives belong in this pack.
Dimensions must be between 1 and 4096. JPEGs must be baseline 8-bit RGB with
4:4:4 sampling; TGAs must be uncompressed 24-bit RGB or 32-bit RGBA. Standard TGA
pixel-origin flags and optional footers are supported. Runtime falls back to
original artwork for missing or incompatible pictures.

Validate the source relationship and coverage or assemble a scratch archive:

```sh
python3 GeneralsMD/Code/Tools/portrait_pack.py validate-source \
  GeneralsMD/Code/Portraits/Art/Textures
python3 GeneralsMD/Code/Tools/portrait_pack.py assemble /tmp/modernizedimageportraits.big
python3 GeneralsMD/Code/Tools/portrait_pack.py verify /tmp/modernizedimageportraits.big
```

After intentionally editing masters, regenerate the derivatives with an already
installed Pillow and review the resulting artwork and manifest together:

```sh
python3 GeneralsMD/Code/Tools/portrait_encode.py
```

The authoring script converts RGB images using Pillow's `convert("RGB")` then
`save(format="JPEG", quality=80, subsampling=0, optimize=True, progressive=False)`.
It copies 32-bit masters unchanged. Encoder versions may produce different JPEG
bytes; the checked-in derivatives and manifest define the package bytes.
Do not remove transparency to save space. Each source and derivative fits in an
ordinary Git blob. New tracked paths must be included in
`BuildFingerprint.manifest` using `Tools/fingerprint-manifest.sh` after adding them.

A partial checkout without masters still supports normal development builds;
release auditing fails. Custom/older source trees without a `Compact` directory
retain direct TGA staging. Releases from this project's canonical source tree
require the compact artwork and manifest, so a missing derivative set cannot
silently produce a much larger release. Partial edited artwork remains usable in
custom development trees without claiming complete release coverage.
Linux `--no-art` excludes legacy optional Reforged packs while retaining this
project-owned pack. Developer `--with-art` remains separate from strict public CI.
