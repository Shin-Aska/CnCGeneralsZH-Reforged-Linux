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

# Reject retired overlay paths in old data trees as well as clean checkouts. Keep the explicit
# replacement files and shared visual data. Development staging still carries scenarios.
include_overlay_file() {
	case "$1" in
		INI/AIDataReforged.ini|INI/AnnouncerReforged.ini|INI/AodReforged.ini|\
		INI/ApocalypseReforged.ini|INI/BalanceReforged.ini|INI/CommandSetReforged.ini|\
		INI/EvaReforged.ini|INI/FixesReforged.ini|INI/MultiplayerReforged.ini|\
		INI/ObjectCreationListReforged.ini|INI/PlayerTemplateReforged.ini|\
		INI/RankReforged.ini|INI/ScienceReforged.ini|INI/SpecialPowerReforged.ini|\
		INI/TalentsReforged.ini|INI/TurkiyeReforged.ini|INI/TurkiyeWeaponReforged.ini|\
		INI/UpgradeReforged.ini|INI/VoiceReforged.ini|INI/WeaponReforged.ini) return 1 ;;
		INI/Mouse.ini|INI/ControlBarSchemeReforged.ini|INI/ControlBarProReforged.ini|\
		Window/ControlBar.wnd|Window/GeneralsExpPoints.wnd|\
		Window/GenPowersShortcutBarGLA.wnd|Window/GenPowersShortcutBarChina.wnd|\
		Window/GenPowersShortcutBarUS.wnd|Window/ControlBarPopupDescription.wnd|\
		Window/Menus/MainMenu.wnd|Window/Menus/GameModeBox.wnd|INI/WindowTransitionsReforged.ini) return 1 ;;
		Window/ReplayControl.wnd|Window/InGameChat.wnd|Window/Menus/Victorious.wnd|\
		Window/Menus/RCBuddyRequestMenu.wnd|Window/Menus/QuitMenu.wnd|Window/Menus/RCGameDetailsMenu.wnd|\
		Window/Menus/QuitMessageBox.wnd|Window/Menus/PopupSaveLoad.wnd|Window/Menus/EstablishConnectionsScreen.wnd|\
		Window/Menus/MessageBox.wnd|Window/Menus/RCNonBuddiesMenu.wnd|Window/Menus/DownloadMenu.wnd|\
		Window/Menus/RCLocalPlayerMenu.wnd|Window/Menus/QuitNoSave.wnd|Window/Menus/LocalDefeat.wnd|\
		Window/Menus/ObserverQuit.wnd|Window/Menus/ReplayMenu.wnd|Window/Menus/ChallengeMenu.wnd|\
		Window/Menus/RCNoProfileMenu.wnd|Window/Menus/Defeat.wnd|Window/Menus/WOLBuddyOverlay.wnd|\
		Window/Menus/SaveLoad.wnd|Window/Menus/RCBuddiesMenu.wnd|Window/Menus/PopupReplay.wnd) return 1 ;;
		Window/Menus/LanMapSelectMenu.wnd|Window/Menus/WOLMapSelectMenu.wnd|\
		Window/Menus/SkirmishMapSelectMenu.wnd) return 1 ;;
		Window/Menus/SkirmishGameOptionsMenu.wnd|Window/Menus/LanGameOptionsMenu.wnd|\
		Window/Menus/GameSpyGameOptionsMenu.wnd) return 1 ;;
		Window/Diplomacy.wnd|Window/Menus/LanLobbyMenu.wnd|Window/Menus/PopupHostGame.wnd|\
		Window/Menus/PopupJoinGame.wnd|Window/Menus/DisconnectScreen.wnd|Window/Menus/CreditsMenu.wnd|\
		Window/Menus/WOLWelcomeMenu.wnd|Window/Menus/WOLCustomLobby.wnd|Window/Menus/WOLQuickMatchMenu.wnd|\
		Window/Menus/GameSpyLoginProfile.wnd|Window/Menus/WOLLadderScreen.wnd|Window/Menus/PopupPlayerInfo.wnd) return 1 ;;
		Cursors/Reforged*.ani) return 1 ;;
		INI/MappedImages/*/ReforgedHud*.ini|INI/MappedImages/*/ReforgedBar*.ini|\
		INI/MappedImages/*/ReforgedFactionPortraits.ini|\
		INI/MappedImages/*/TRCameos.ini|INI/MappedImages/*/TRPowers.ini|INI/MappedImages/*/TRUpgrades.ini|\
		INI/MappedImages/*/*Turkiye*|INI/MappedImages/*/*Talents*|\
		INI/MappedImages/*/ReforgedHud*DirectStrike.ini|INI/MappedImages/*/ReforgedModeArt.ini) return 1 ;;
		Art/W3D/[Tt][Rr]*|Art/W3D/[Zz][Bb]*|Art/W3D/LWFORT*|Art/W3D/LWTOWER*|\
		Art/Textures/[Tt][Rr]*|Art/Textures/[Zz][Bb]*|Art/Textures/ZHCA_TR*|Art/Textures/LWFort_*|\
		Art/Textures/ReforgedHud*|Art/Textures/ReforgedBar*|Art/Textures/ReforgedFactionPortraits.*|\
		Art/Textures/ReforgedHud*DirectStrike*|Art/Textures/ReforgedModeArt*) return 1 ;;
	esac
	return 0
}

copy() {	# copy <file or folder under Code/Data> <where under out>
	local src="$data/$1" dst="$out/$2"
	if [ -d "$src" ]; then
		mkdir -p "$dst"
		( cd "$src" && find . -type f ! -name '._*' ) | while IFS= read -r f; do
			include_overlay_file "$1/${f#./}" || continue
			mkdir -p "$(dirname "$dst/$f")"
			cp -- "$src/$f" "$dst/$f"
		done
	elif [ -f "$src" ]; then
		mkdir -p "$(dirname "$dst")"
		cp -- "$src" "$dst"
	fi
}

if [ "$dev" = "--dev" ]; then
	copy Scenarios Scenarios
	copy Cinema Cinema
else
	copy INI Data/INI
	# CRLF, as a Windows build ships them: the multiplayer INI CRC reads each line with its carriage return,
	# so LF masters would give another CRC and no join with a Windows player (.gitattributes). A checkout
	# made before that attribute keeps its LF files, so they are converted here, as git converts: each LF
	# not already after a CR, and a last line without one left as it is. A CRLF checkout is unchanged.
	command -v perl > /dev/null || { echo "stage-overlay: perl is needed to write the INI files with CRLF" >&2; exit 1; }
	find "$out/Data/INI" -type f -exec perl -pi -e 's/(?<!\r)\n/\r\n/' {} +
	copy Patch.str Data/Patch.str
	copy Cursors Data/Cursors
	# Every current loose Audio file belongs to VoiceReforged or AnnouncerReforged. Original
	# voices and language audio resolve from the installed archives instead.
	copy Scripts Data/Scripts
	copy Turkish Data/Turkish
	copy German Data/German
	copy Ukrainian Data/Ukrainian
	copy Russian Data/Russian
	copy French Data/French
	# Only the fork's own staged string overlays are filtered. Original archive strings and user map
	# strings are untouched. Remove complete retired-family label blocks, preserving all other bytes.
	python3 - "$out/Data" <<'PYSTR'
from pathlib import Path
import re, sys
labels = re.compile(rb'(?mi)^[^\s"/]+:[^\s"]*(?:Turkiye|Apocalypse|DirectStrike|LaneWar|Aod|Talent)[^\s"]*[ \t]*\r?\n')
end = re.compile(rb'(?mi)^END[ \t]*(?:\r?\n|$)')
for path in Path(sys.argv[1]).rglob('*.str'):
    data = path.read_bytes()
    cuts = []
    for label in labels.finditer(data):
        close = end.search(data, label.end())
        if close is None:
            raise SystemExit(f"stage-overlay: unterminated string block in {path}")
        cuts.append((label.start(), close.end()))
    for first, last in reversed(cuts):
        data = data[:first] + data[last:]
    path.write_bytes(data)
PYSTR
	copy Install_Final.bmp Install_Final.bmp
	copy Art/Textures Art/Textures
	# the fork's own models: their names and bytes are in the multiplayer INI CRC
	copy Art/W3D Art/W3D
	copy Window Window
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
