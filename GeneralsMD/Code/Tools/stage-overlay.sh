#!/usr/bin/env bash
#	Copyright 2026 Ä°lyas AkÄ±n
#	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
#
#	This program is free software: you can redistribute it and/or modify
#	it under the terms of the GNU General Public License as published by
#	the Free Software Foundation, either version 3 of the License, or
#	(at your option) any later version.
#
#	This program is distributed in the hope that it will be useful,
#	but WITHOUT ANY WARRANTY; without even the implied warranty of
#	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#	GNU General Public License for more details.
#
#	You should have received a copy of the GNU General Public License
#	along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
# Stages the fork's overlay (P1, decision 9): the folder the game searches before its install root,
# exactly as the app bundle will carry it in Contents/Resources/Overlay. One script, so the build's
# zh_overlay target, the app bundle and every harness (replay-check.sh, overlay-crc-check.sh,
# root-readonly-check.sh, packaging-resolution-check.sh) stage the same files the same way.
#
#   stage-overlay.sh <Code/Data> <Run folder, or ""> <out> [--dev|--with-art]
#
# The shipped overlay, from generals' Windows post-build list (CMakeLists.txt) less what package.bat
# leaves out, as P1 inferred it (to be confirmed against upstream's release tooling):
#   Data/INI/, Data/Patch.str, Data/Cursors/, Data/Audio/, Data/Scripts/, Data/Turkish/, Data/German/,
#   Data/Ukrainian/, Data/Russian/, Data/French/, Install_Final.bmp, Art/Textures/, Art/W3D/, Window/
# A folder the post-build list gains has to be added here too: Art/W3D is in the multiplayer INI CRC
# (GameEngine.cpp's checksumModels), and an overlay without it was refused by every Windows player.
# Optional HD archives are excluded by default. --with-art intentionally links only the four
# official packs for development; Linux build and publish routes never request it.
# --dev stages the development-only folders instead, Scenarios/ and Cinema/ (-scenario, -cinema),
# which never ship: a second overlay the tools pass, so E1 runs exactly the shipped one.
#
# <out> is removed and made anew first, so every file is written into a folder of its own and never
# through a link (the lesson of P1 step 2's incident).
set -euo pipefail

if [ $# -lt 3 ]; then
	echo "usage: $0 <Code/Data> <Run folder, or \"\"> <out> [--dev|--with-art]" >&2
	exit 2
fi
data="$(cd "$1" && pwd)"
run="${2:-}"
out="$3"
dev="${4:-}"

rm -rf -- "$out"
mkdir -p "$out"

tools="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ "$dev" = "--dev" ]; then
    python3 "$tools/stage_overlay.py" "$data" "$out" --dev-only
else
    python3 "$tools/stage_overlay.py" "$data" "$out"
	# The Windows master stays unchanged. Derive Linux's device option while staging,
	# so development and every Linux package ship the same catalog-matched screen.
	if [ "$(uname -s)" = Linux ] && [ -f "$data/Window/Menus/OptionsMenuClassic.wnd" ]; then
		python3 "$(dirname "${BASH_SOURCE[0]}")/optionsmenu_layout.py" --linux \
			"$data/Window/Menus/OptionsMenuClassic.wnd" "$out/Window/Menus/OptionsMenuClassic.wnd"
	fi

    if [ "$dev" = --with-art ] && [ -n "$run" ] && [ -d "$run" ]; then
        for big in "$run"/*; do
            case "$(basename "$big" | tr '[:upper:]' '[:lower:]')" in
                reforgedtextures.big|reforgedterrain.big|reforgedusa.big|reforgedchina.big|reforgedgla.big|reforgedskins.big|reforgedneutral[a-g].big)
                    [ ! -f "$big" ] || ln -s "$(cd "$(dirname "$big")" && pwd)/$(basename "$big")" "$out/$(basename "$big")" ;;
            esac
        done
    fi
fi
touch "$out.staged"	# beside, not inside: the game would see a file inside as a loose file
