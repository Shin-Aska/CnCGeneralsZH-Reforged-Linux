#!/usr/bin/env bash
# Render Particle Cannon and Pathfinder kills using the installed Zero Hour assets.
set -euo pipefail

generals="${1:?expected the generals executable}"
if [[ -z "${ZH_DATA_DIR:-}" || ! -d "$ZH_DATA_DIR/zerohour" ]]; then
    echo "skip: ragdoll_impacts needs game data in ZH_DATA_DIR/zerohour"
    exit 77
fi

code="$(cd "$(dirname "$0")/.." && pwd)"
install="$(cd "$ZH_DATA_DIR/zerohour" && pwd -P)"
work="$(mktemp -d "${TMPDIR:-/tmp}/ragdoll-impacts.XXXXXX")"
trap 'rm -rf -- "${work:?}"' EXIT

. "$code/Tools/install-guard.sh"
install_snapshot "$install" "$work/before"
install_python - "$install" "$work/root" <<'PY'
import os
import shutil
import sys

shutil.copytree(sys.argv[1], sys.argv[2], copy_function=os.symlink, ignore=shutil.ignore_patterns("._*"))
PY
"$code/Tools/stage-overlay.sh" "$code/Data" "$code/../Run" "$work/overlay"
mkdir -p "$work/overlay/Scenarios" "$work/user"
cp "$code/Data/Scenarios/ragdoll_impacts.txt" "$work/overlay/Scenarios/"
ln "$generals" "$work/generals" 2>/dev/null || cp -p "$generals" "$work/generals"
printf 'ClassicGraphics = no\nRagdoll = yes\n' > "$work/user/Options.ini"

status=0
(
    cd "$work"
    export ZH_UNATTENDED=1 ZH_USER_DATA_DIR="$work/user" ZH_AUDIO_BACKEND=null ZH_OFFSCREEN_HZ=0
    ./generals -offscreen -win -root "$work/root" -overlay "$work/overlay" -quickstart -noshellmap \
        -multiInstance -noaudio -noFPSLimit -turbo -xres 960 -yres 600 -seed 7 -camera 1150 3610 \
        -map 'Maps\Twilight Flame\Twilight Flame.map' -autoskirmish 2 -takeover -observer \
        -side 0 FactionGLA -side 1 FactionAmerica -team 0 0 -team 1 1 -maxframes 820 -scenario ragdoll_impacts
) > "$work/console" 2>&1 || status=$?
install_verify "$install" "$work/before" "$work/after"
if [[ "$status" != 0 ]]; then
    cat "$work/console" >&2
    if grep -Eq 'SDL_CreateGPUDevice: (No supported SDL_GPU backend found|SDL_HINT_GPU_DRIVER [^ ]+ unsupported!)' "$work/console" &&
       ! grep -Fq 'PosixDevice9: offscreen,' "$work/console"; then
        echo "skip: no offscreen GPU backend"
        exit 77
    fi
    echo "FAIL: generals exited with status $status" >&2
    exit 1
fi

install_python - "$work/DebugLogFile.txt" <<'PY'
from pathlib import Path
import re
import sys

log = Path(sys.argv[1]).read_text(errors="replace")
if not re.search(r"^HEADLESS SCENARIO: (\d+) actions, \1 ran, 0 refused,", log, re.M):
    sys.exit("FAIL: the ragdoll impact scenario did not run to completion")

actual = re.findall(r"^RAGDOLL: start (\w+), [^\n]*, push (\w+),", log, re.M)
expected = [
    ("GLAInfantryRebel", "none"),   # direct Particle Cannon hit
    ("FlamingInfantry", "none"),   # infantry burned by the trail
    ("GLAInfantryTerrorist", "sniper"),
    ("GLAInfantryRebel", "sniper"),
]
if actual != expected:
    sys.exit(f"FAIL: expected {expected}, observed {actual}")
print("Particle Cannon beam and trail use the default ragdoll fall")
print("Pathfinder uses the reduced push for Terrorists and Rebels")
PY
