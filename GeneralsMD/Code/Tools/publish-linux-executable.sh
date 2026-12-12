#!/usr/bin/env bash
# Copyright 2026. Additional terms under GNU GPL section 7 apply: see LICENSE.md.
# Publish a stripped Linux executable with its matching small runtime overlay.
# Existing Reforged*.big art and unrelated overlay entries stay in place.
# Usage: bash publish-linux-executable.sh <built-generals|--build> <destination-generals> [--play [game arguments...]]

set -euo pipefail

fail() { echo "[publish] ERROR: $*" >&2; exit 1; }
if [ "$#" -lt 2 ] || { [ "$#" -gt 2 ] && [ "$3" != --play ]; }; then
  fail "usage: $0 <built-generals|--build> <destination-generals> [--play [game arguments...]]"
fi
[ "$(uname -s)" = Linux ] || fail "this script publishes Linux executables"
command -v strip >/dev/null || fail "strip is required"
code="$(cd "$(dirname "$0")/.." && pwd)"
source_exe="$1"
destination_exe="$2"
shift 2
if [ "$source_exe" = --build ]; then
  repo="$(cd "$code/../.." && pwd)"
  CC="${CC:-gcc-16}" CXX="${CXX:-g++-16}" ZH_BUILD_JOBS="${ZH_BUILD_JOBS:-1}" \
    "$repo/build-linux.sh" Release generals
  source_exe="$repo/build-linux/generals"
fi
[ -f "$source_exe" ] && [ -x "$source_exe" ] || fail "no built executable at $source_exe"
mkdir -p -- "$(dirname "$destination_exe")"
[ "$(readlink -f -- "$source_exe")" != "$(readlink -f -- "$destination_exe")" ] \
  || fail "the destination must differ from the build executable"

bin="$(cd "$(dirname "$destination_exe")" && pwd -P)"
[ "$(basename "$bin")" = bin ] || fail "destination must be in a package's bin directory"
package="$(dirname "$bin")"
executable="bin/$(basename "$destination_exe")"
# Editors can publish to the same package. Keep their replacements and backups together.
exec {package_lock}<"$package"
flock --exclusive "$package_lock"

# Match the engine's search order. Keep local art and custom data in an existing
# portable install, and always create the Modernized layout for a fresh publish.
resources=share/generals-modernized
if [ ! -e "$package/$resources/overlay" ] && [ -d "$package/share/zero-hour-reforged/overlay" ]; then
  resources=share/zero-hour-reforged
fi
overlay="$resources/overlay"

# Do not follow an installed overlay or its parents back into another checkout.
for parent in share "$resources" "$overlay" "$overlay/Data" "$overlay/Art"; do
  [ ! -L "$package/$parent" ] || fail "cannot publish through symbolic link $package/$parent"
  [ ! -e "$package/$parent" ] || [ -d "$package/$parent" ] \
    || fail "not a directory: $package/$parent"
done

transaction=$(mktemp -d "$package/.thin-publish-backup.XXXXXX")
publishing=0
changed=()
existed=()
cleanup() {
  local status=$? index path rollback_failed=0
  trap - EXIT HUP INT TERM
  if [ "$publishing" -eq 1 ]; then
    # Reverse completed swaps, including the path whose replacement failed.
    for ((index=${#changed[@]}-1; index>=0; index--)); do
      path="${changed[index]}"
      if [ -e "$transaction/previous/$path" ] || [ -L "$transaction/previous/$path" ]; then
        rm -rf -- "$package/$path" && \
          mv -T -- "$transaction/previous/$path" "$package/$path" || rollback_failed=1
      elif [ "${existed[index]}" -eq 0 ]; then
        rm -rf -- "$package/$path" || rollback_failed=1
      fi
    done
    if [ "$rollback_failed" -eq 1 ]; then
      echo "[publish] ERROR: rollback incomplete; recovery files remain at $transaction" >&2
    else
      echo "[publish] failed; previous executable and runtime overlay restored" >&2
    fi
  fi
  if [ -n "$transaction" ] && [ "$rollback_failed" -eq 0 ]; then rm -rf -- "$transaction"; fi
  exit "$status"
}
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM

# Finish all preparation before replacing any installed file. The empty Run argument deliberately
# leaves the large art archives alone; stage-overlay.sh owns the data list and INI line endings.
mkdir -p "$transaction/next/bin"
bash "$code/Tools/stage-overlay.sh" "$code/Data" "" "$transaction/next/$overlay"
strip --strip-all -o "$transaction/next/$executable" -- "$source_exe"
chmod 755 "$transaction/next/$executable"

# These are exactly the small paths stage-overlay.sh just staged, not the entire overlay: each
# entry under Data/ and Art/, and every other top-level entry. Reading them from the staged tree
# keeps new folders (Data/Cursors in 4.0.0) from being left out. Replacing directories also removes
# files deleted upstream while preserving other Data/Art folders and art.
staged="$transaction/next/$overlay"
owned=()
while IFS= read -r -d '' entry; do
  owned+=("${entry#"$staged"/}")
done < <({ find "$staged" -mindepth 1 -maxdepth 1 ! -name Data ! -name Art -print0
           find "$staged/Data" "$staged/Art" -mindepth 1 -maxdepth 1 -print0 2>/dev/null; } | sort -z)
[ "${#owned[@]}" -gt 0 ] || fail "stage-overlay.sh staged nothing"
paths=()
for path in "${owned[@]}"; do paths+=("$overlay/$path"); done

# Earlier packages staged the fork's loose sound and speech files. Classic resolves them
# from the retail archives. Retire only names owned by the old overlay so a player's added
# sounds stay available. find does not follow symlinks into another installation.
installed_audio="$package/$overlay/Data/Audio"
if [ ! -e "$staged/Data/Audio" ] && { [ -e "$installed_audio" ] || [ -L "$installed_audio" ]; }; then
  find "$installed_audio" \( -type f -o -type l \) -print0 > "$transaction/next/installed-audio.paths"
  while IFS= read -r -d '' entry; do
    relative="${entry#"$package/$overlay/Data/"}"
    if [ -e "$code/Data/$relative" ]; then paths+=("$overlay/Data/$relative"); fi
  done < "$transaction/next/installed-audio.paths"
fi
paths+=("$executable")
publishing=1
for path in "${paths[@]}"; do
  mkdir -p -- "$(dirname "$package/$path")" "$(dirname "$transaction/previous/$path")"
  changed+=("$path")
  if [ -e "$package/$path" ] || [ -L "$package/$path" ]; then
    existed+=(1)
    mv -T -- "$package/$path" "$transaction/previous/$path"
  else
    existed+=(0)
  fi
  if [ -e "$transaction/next/$path" ] || [ -L "$transaction/next/$path" ]; then
    mv -T -- "$transaction/next/$path" "$package/$path"
  fi
done

# Keep the previous managed files for recovery; never remove an older backup implicitly.
rm -rf -- "$transaction/next"
recovery="$transaction"
publishing=0
transaction=""
echo "[publish] done: $package/$executable ($(stat -c %s -- "$package/$executable") bytes), runtime overlay updated"
echo "[publish] previous files: $recovery/previous"

if [ "$#" -gt 0 ]; then
  shift  # --play
  exec {package_lock}<&-
  cd -- "$package"
  exec "$package/$executable" -nosizzle -noshellmap -multiInstance "$@"
fi
