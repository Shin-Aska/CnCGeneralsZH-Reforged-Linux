#!/usr/bin/env bash
#	Copyright 2026 İlyas Akın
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
# P1 step 3's proof that the package layout resolves every file exactly as Windows' one folder does
# (decision 9), path by path, not only in the CRCs that overlay-crc-check.sh compares.
#
#   W  the Windows shape: one folder, a farm of the install with the staged overlay copied into it;
#   P  the package shape: the farm of the install as the root, the staged overlay as -overlay.
#
# The overlay is staged by Tools/stage-overlay.sh, the script the build's zh_overlay target and the app
# bundle use. Each layout is started with -dumpFileResolution, which after GameEngine::init writes, for
# every path the game can open (the loose files under its roots and every file in the mounted
# archives), "loose" with the size and hash of its bytes, or the archive that won it with the member's
# size, then the INI and EXE CRCs (PosixFileResolutionDump.cpp). The two dumps must be identical.
#
# And B, the bundle shape (P1 step 4): the executable hard-linked into Fake.app/Contents/MacOS with the
# staged overlay copied to Contents/Resources/Overlay, run with NO -root and NO -overlay, so the game finds
# both itself: the overlay beside it, and the install through Registry.ini's InstallPath (naming a farm of
# the install) with an empty home, no known places. Its dump must equal W's too. With no InstallPath at
# all, the same bundle must stop and say how to give it one (headless: no chooser).
#
# Every art fixture is tiny and WORK-only. Positive layouts explicitly enable Textures and Maps.
# The controls keep all installed files present but omit the new picks (legacy preferences must
# not enable them), then select Textures alone to prove independent pack selection.
#
# Rule 9, and P1 step 2's standard: the install is hashed before this script writes anything and again
# at the end, and must be unchanged; every write into a farm path removes the farm's link first.
#
# Usage: packaging-resolution-check.sh --generals <path> [--data <dir>] [--keep]
# Exit status: 0 on a pass; 1 otherwise; 77 without game data.

set -u

GENERALS=""
DATA="${ZH_DATA_DIR:-}"
KEEP=0
while [ $# -gt 0 ]; do
	case "$1" in
		--generals) GENERALS="$2"; shift 2;;
		--data) DATA="$2"; shift 2;;
		--keep) KEEP=1; shift;;
		*) echo "packaging-resolution-check: unknown argument $1" >&2; exit 2;;
	esac
done
if [ -z "$GENERALS" ] || [ ! -x "$GENERALS" ]; then
	echo "packaging-resolution-check: --generals must name the POSIX generals executable" >&2
	exit 2
fi
if [ -z "$DATA" ] || [ ! -d "$DATA/zerohour" ]; then
	echo "skip: no game data (--data or ZH_DATA_DIR, a folder holding zerohour/)"
	exit 77
fi

TOOLS="$(cd "$(dirname "$0")" && pwd)"
CODE="$(cd "$TOOLS/.." && pwd)"
INSTALL="$(cd "$DATA/zerohour" && pwd)"
EXEDIR="$(cd "$(dirname "$GENERALS")" && pwd)"
GENERALS="$EXEDIR/$(basename "$GENERALS")"
# A work folder that could not be made is the end of the run: going on with WORK empty would put
# "$WORK/..." at the file system's root.
WORK="$(mktemp -d "${TMPDIR:-/tmp}/packaging-resolution-check.XXXXXX")" || WORK=""
if [ -z "$WORK" ] || [ ! -d "$WORK" ]; then
	echo "packaging-resolution-check: cannot make a work folder under ${TMPDIR:-/tmp}" >&2
	exit 2
fi
TAG="pr$$_"

cleanup() {
	if [ "$KEEP" -eq 1 ]; then
		echo "kept: $WORK, and the logs $EXEDIR/${TAG}*"
		return
	fi
	rm -rf -- "${WORK:?}"
	rm -f -- "$EXEDIR/${TAG}"*DebugLogFile*.txt
}
trap cleanup EXIT

. "$TOOLS/install-guard.sh"	# install_snapshot, install_verify

farm() {	# the install's folders made anew, every file a link
	mkdir -p "$1"
	( cd "$INSTALL" && find . -type d ! -name '._*' ) | while IFS= read -r d; do mkdir -p "$1/$d"; done
	( cd "$INSTALL" && find . -type f ! -name '._*' ) | while IFS= read -r f; do ln -s "$INSTALL/${f#./}" "$1/$f"; done
}

lay_over() {	# lay_over <overlay> <farm>: the overlay's entries into the farm, each farm link removed first
	( cd "$1" && find . \( -type f -o -type l \) ) | while IFS= read -r f; do
		mkdir -p "$(dirname "$2/$f")"
		rm -f -- "$2/$f"
		cp -P -- "$1/$f" "$2/$f"
	done
}

dump() {	# dump <name> <root> <out> <switches...>
	local name="$1" root="$2" out="$3"; shift 3
	mkdir -p "$WORK/user_$name"
	# Art is never enabled by legacy options or merely being installed.
	printf 'ClassicGraphics = no\nHDTextures = yes\nDetailedModels = yes\n' > "$WORK/user_$name/Options.ini"
	case "${PACK_SELECTION:-all}" in
		all) printf 'HDPackTextures = Yes\nHDPackMaps = Yes\n' >> "$WORK/user_$name/Options.ini" ;;
		textures) printf 'HDPackTextures = Yes\n' >> "$WORK/user_$name/Options.ini" ;;
		none) ;;
	esac
	( cd "$root" && ZH_USER_DATA_DIR="$WORK/user_$name" "$GENERALS" -headless -root "$root" "$@" -quickstart -noshellmap \
		-multiInstance -logPrefix "$TAG$name" -dumpFileResolution "$out" \
		> "$WORK/$name.out" 2> "$WORK/$name.err" )
}

if ! install_snapshot "$INSTALL" "$WORK/install.before"; then
	echo "FAIL: COULD NOT VERIFY the install: its listing before the run could not be made; nothing was run"
	exit 1
fi
"$TOOLS/stage-overlay.sh" "$CODE/Data" "$CODE/../Run" "$WORK/overlay" || exit 1
# These original-family room, cursor and army assets must come from the player's install.
# The retired faction's cameos and the Lane War buildings have no consumer in classic play.
retired=$(find "$WORK/overlay" \( -iname 'ZHCA_TR*' -o -iname 'TRCameos.ini' \
	-o -iname 'TRPowers.ini' -o -iname 'TRUpgrades.ini' -o -iname 'ReforgedTurkiye.big' \
	-o -iname 'LWFORT*' -o -iname 'LWTOWER*' -o -iname 'Reforged*.ani' \
	-o -ipath '*/Window/ControlBar.wnd' -o -ipath '*/Window/Menus/SkirmishGameOptionsMenu.wnd' \) -print)
if [ -n "$retired" ]; then
	printf 'FAIL: retired or archive-provided content in the release overlay\n%s\n' "$retired" >&2
	exit 1
fi
if [ ! -f "$WORK/overlay/ReforgedTextures.big" ]; then
	# Offline control: no real art is needed, and neither archive replaces an install file.
	# R < T < Z gives the same precedence reversal as ReforgedTextures vs TexturesZH.
	if ! PYTHONDONTWRITEBYTECODE=1 python3 - "$TOOLS" "$WORK" <<'PYFIXTURE'
import os
import struct
import sys
sys.path.insert(0, sys.argv[1])
import bigfile
work = sys.argv[2]
payload = os.path.join(work, "resolution-probe.tga")
with open(payload, "wb") as out:
    # A complete uncompressed 1x1, 24-bit top-origin TGA, including its BGR pixel.
    out.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, 1, 1, 24, 0x20) + b"\x10\x20\x30")
for archive in ("ReforgedTextures.big", "TexturesResolutionProbe.big"):
    bigfile.write_archive(os.path.join(work, "overlay", archive),
                          [("Art/Textures/PackagingResolutionProbe.tga", payload)])
PYFIXTURE
	then
		echo "FAIL: could not stage the offline archive precedence control"
		exit 1
	fi
	echo "control: using synthetic WORK-only archives (optional ReforgedTextures.big absent)"
fi
# A separate supported Maps archive tests isolation. Default staging carries no HD archives;
# only WORK fixtures are written here.
if ! PYTHONDONTWRITEBYTECODE=1 python3 - "$TOOLS" "$WORK" <<'PYISOLATION'
import os
import struct
import sys
sys.path.insert(0, sys.argv[1])
import bigfile
work = sys.argv[2]
overlay = os.path.join(work, "overlay")
archive = "ReforgedNeutralA.big"
texture = os.path.join(work, "isolation-probe.tga")
with open(texture, "wb") as out:
    out.write(struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, 1, 1, 24, 0x20) + b"\x30\x20\x10")
ini = os.path.join(work, "isolation-probe.ini")
with open(ini, "wb") as out:
    out.write(b"; Private harmless INI must never be visible from an optional art archive.\n")
bigfile.write_archive(os.path.join(overlay, archive), [
    ("Art/Textures/PackagingArtIsolationProbe.tga", texture),
    ("Data/INI/PackagingArtIsolationProbe.ini", ini)])
PYISOLATION
then
    echo "FAIL: could not stage the optional-art isolation fixture"
    exit 1
fi
ARTS=$(ls "$WORK/overlay"/Reforged*.big 2>/dev/null | wc -l | tr -d ' ')

farm "$WORK/W"
lay_over "$WORK/overlay" "$WORK/W"
farm "$WORK/P"
dump W "$WORK/W" "$WORK/W.dump"
dump P "$WORK/P" "$WORK/P.dump" -overlay "$WORK/overlay"

status=0
if [ ! -s "$WORK/W.dump" ] || [ ! -s "$WORK/P.dump" ]; then
	echo "FAIL: a layout wrote no dump (see $WORK, kept)"; KEEP=1; status=1
else
	loose=$(grep -c $'\tloose\t' "$WORK/W.dump"); archived=$(grep -c $'\tarchive ' "$WORK/W.dump")
	echo "W: $loose loose paths and $archived archived; the overlay staged with $ARTS art archives"
	grep -a '^INI CRC\|^EXE CRC' "$WORK/W.dump" | sed 's/^/W: /'
	if cmp -s "$WORK/W.dump" "$WORK/P.dump"; then
		echo "ok: every path resolves the same in W and P ($(wc -l < "$WORK/W.dump" | tr -d ' ') lines, the CRCs included)"
	else
		echo "FAIL: the package layout resolves differently:"; diff "$WORK/W.dump" "$WORK/P.dump" | head -20; status=1
	fi
fi

# ---- B: the bundle finds its overlay and its install itself ----------------------------------------
mkdir -p "$WORK/Fake.app/Contents/MacOS" "$WORK/Fake.app/Contents/Resources" "$WORK/bhome" "$WORK/user_B"
if ! ln "$GENERALS" "$WORK/Fake.app/Contents/MacOS/generals" 2>/dev/null; then
	cp "$GENERALS" "$WORK/Fake.app/Contents/MacOS/generals"
fi
cp -R -P "$WORK/overlay" "$WORK/Fake.app/Contents/Resources/Overlay"
farm "$WORK/B"
( cd "$WORK" && HOME="$WORK/bhome" ZH_USER_DATA_DIR="$WORK/user_B" "$WORK/Fake.app/Contents/MacOS/generals" -headless \
	> "$WORK/B0.out" 2> "$WORK/B0.err" )
if grep -q 'start the game with -root' "$WORK/B0.err"; then
	echo "ok: with nothing registered or known, the bundle stops and says to use -root"
else
	echo "FAIL: the bundle with no install known did not say so:"; head -3 "$WORK/B0.err"; status=1
fi
printf 'InstallPath = %s\n' "$WORK/B" > "$WORK/user_B/Registry.ini"
# Match W/P: the bundle explicitly selects the same two artwork packs.
printf 'HDPackTextures = Yes\nHDPackMaps = Yes\n' > "$WORK/user_B/Options.ini"
# Arbitrary user-art files must never become a loose overlay or an implicit mod.
mkdir -p "$WORK/user_B/ReforgedArt/Data/INI"
printf '; must remain invisible\n' > "$WORK/user_B/ReforgedArt/Data/INI/PackagingUserLooseProbe.ini"
printf 'not even a BIG header' > "$WORK/user_B/ReforgedArt/ReforgedTurkiye.big"
printf 'not even a BIG header' > "$WORK/user_B/ReforgedArt/Unrelated.big"
( cd "$WORK" && HOME="$WORK/bhome" ZH_USER_DATA_DIR="$WORK/user_B" "$WORK/Fake.app/Contents/MacOS/generals" -headless \
	-quickstart -noshellmap -multiInstance -logPrefix "${TAG}B" -dumpFileResolution "$WORK/B.dump" \
	> "$WORK/B.out" 2> "$WORK/B.err" )
if [ -s "$WORK/B.dump" ] && cmp -s "$WORK/W.dump" "$WORK/B.dump" && grep -q 'Resources/Overlay, searched before the install' "$WORK/B.err"; then
	echo "ok: the bundle, rooted by Registry.ini with its own overlay, resolves every path as W does"
else
	echo "FAIL: the bundle layout did not resolve as W:"; head -4 "$WORK/B.err"; [ -s "$WORK/B.dump" ] && diff "$WORK/W.dump" "$WORK/B.dump" | head -5; status=1
fi

# The accepted artwork must resolve, while a private INI in that same archive must stay absent.
if ! python3 - "$WORK/W.dump" "$WORK/P.dump" "$WORK/B.dump" <<'PYARTONLY'
import sys
for path in sys.argv[1:]:
    with open(path, encoding="latin-1") as stream:
        rows = [line.rstrip("\n").split("\t") for line in stream]
    members = {row[0].replace("\\", "/").lower(): row for row in rows if len(row) >= 3}
    if "data/ini/packagingartisolationprobe.ini" in members or "data/ini/packaginguserlooseprobe.ini" in members:
        raise SystemExit("FAIL: optional art exposed private gameplay INI in " + path)
    texture = members.get("art/textures/packagingartisolationprobe.tga")
    if not texture or not texture[1].startswith("archive "):
        raise SystemExit("FAIL: accepted private art texture did not resolve in " + path)
print("ok: optional art texture resolves but its private INI stays unavailable in W, P and B")
PYARTONLY
then
    status=1
fi

# ---- stock-default and independent-selection controls ----------------------------------------------
farm "$WORK/C"
PACK_SELECTION=none dump C "$WORK/C" "$WORK/C.dump" -overlay "$WORK/overlay"
farm "$WORK/D"
PACK_SELECTION=textures dump D "$WORK/D" "$WORK/D.dump" -overlay "$WORK/overlay"
if ! python3 - "$WORK/C.dump" "$WORK/D.dump" <<'PYSELECTION'
import os, sys

def members(path):
    if not os.path.getsize(path):
        raise SystemExit("FAIL: selection control wrote no dump: " + path)
    with open(path, encoding="latin-1") as dump:
        rows = (line.rstrip("\n").split("\t") for line in dump)
        return {row[0].replace("\\", "/").lower(): row for row in rows if len(row) >= 3}

stock, textures = map(members, sys.argv[1:])
probe = "art/textures/packagingresolutionprobe.tga"
isolated = "art/textures/packagingartisolationprobe.tga"
if probe not in stock or "texturesresolutionprobe.big" not in stock[probe][1].lower():
    raise SystemExit("FAIL: absent new picks did not preserve the original archive provider")
if isolated in stock:
    raise SystemExit("FAIL: legacy preferences or installed files enabled the Maps pack")
if probe not in textures or "reforgedtextures.big" not in textures[probe][1].lower():
    raise SystemExit("FAIL: explicit Textures did not replace the original provider")
if isolated in textures:
    raise SystemExit("FAIL: selecting Textures also exposed the disabled Maps pack")
print("ok: default/legacy preferences leave art disabled; Textures alone never loads Maps")
PYSELECTION
then
    status=1
fi

install_verify "$INSTALL" "$WORK/install.before" "$WORK/install.after" || status=1
exit $status
