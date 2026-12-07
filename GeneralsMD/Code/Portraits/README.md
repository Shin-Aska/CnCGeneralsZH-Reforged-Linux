# Finished portrait archive

The pack contains 525 finished portraits and command cards from Generals and Zero Hour.
Shared pictures use one file per mapped-image name. The sources under
`Art/Textures/HDPortrait_<original_mapped_image_name>.tga` preserve the supplied
retouches at 4× or 8× their original dimensions, including transparency.
The shared stager assembles them into `Portraits/modernizedimageportraits.big`
inside the game overlay. Each source fits in an ordinary Git blob.

The smaller Original Portraits AppImage and Windows executable omit the archive and
use the portraits from the player's installed games. All other release packages contain the same bytes at
`Portraits/modernizedimageportraits.big` inside its game overlay. On Linux this is
`share/zero-hour-reforged/overlay/Portraits/modernizedimageportraits.big`. The Windows
portable ZIP and HD standalone carry `Portraits/modernizedimageportraits.big`
beside their other overlay resources. Normal builds can run without source artwork;
release packaging fails until the source directory is present, nonempty and valid.
`required.tsv` lists the minimum release coverage as tab-separated mapped-image
name, original width and original height; `#` lines are comments. Releases must
include every listed name, with both dimensions increased and the original aspect
ratio preserved within one source pixel of rounding. Extra valid portraits are allowed.
Partial edited artwork remains usable in development builds without claiming a complete release.

The only archive members permitted are
`Art/Textures/HDPortrait_<original_mapped_image_name>.tga` (case-insensitive names).
Use one complete picture per name, uncompressed true-color 24-bit RGB or 32-bit
RGBA TGA, dimensions from 1 through 4096. Non-power-of-two pages are supported:
for a 5:4 portrait, for example, use 640 by 512. Preserve the original picture's
aspect ratio and framing. No padding convention, mapping INIs, gameplay files,
retail atlases, DDS siblings, or other archives belong in this pack.
Both dimensions must exceed those of the original mapped image. Portraits with
missing or incompatible source sizes use the original artwork at runtime.
The standard optional TGA footer is accepted. For PNG source images, export an
uncompressed RGB/RGBA TGA, for example with Pillow (standard pixel-origin flags are supported):

```python
from PIL import Image
Image.open("portrait.png").convert("RGBA").save("HDPortrait_SyntheticUnit.tga", compression=None)
```

Validate the source files, or assemble a scratch archive for inspection:

```sh
python3 GeneralsMD/Code/Tools/portrait_pack.py validate-source \
  GeneralsMD/Code/Portraits/Art/Textures
python3 GeneralsMD/Code/Tools/portrait_pack.py assemble /tmp/modernizedimageportraits.big
```

Assembly copies TGA payload bytes without re-encoding. Linux `--no-art` continues
to exclude legacy optional Reforged packs; it does not omit this project-owned pack.
Release auditing allows only this exact BIG path, validates its members, and compares
its SHA-256 with a streamed digest of the deterministic writer's output from the
tracked source files. Case-colliding names and unexpected source files are errors.
Developer `--with-art` remains separate from
the strict public CI release path.
