#!/usr/bin/env bash
# Copyright 2026. Additional terms under GNU GPL section 7 apply: see LICENSE.md.
# Exercise thin publishing with local build tools and a temporary package.
set -euo pipefail
[ "$(uname -s)" = Linux ] || { echo "skip: not Linux"; exit 77; }
code="$(cd "$(dirname "$0")/.." && pwd)"
temporary=$(mktemp -d "${TMPDIR:-/tmp}/test-publish-linux.XXXXXX")
trap 'rm -rf -- "$temporary"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
fixture="$temporary/source tree/GeneralsMD/Code"
package="$temporary/installed game"
overlay="$package/share/generals-modernized/overlay"
mkdir -p "$fixture/Tools" "$fixture/Data/INI" "$fixture/Data/Window" "$fixture/Data/Audio/Speech" \
  "$package/bin" "$overlay/Data/INI" "$overlay/Data/Custom" "$overlay/Window" "$overlay/Art/Custom" \
  "$overlay/Data/Audio/Speech"
cp "$code/Tools/publish-linux-executable.sh" "$code/Tools/stage-overlay.sh" \
  "$code/Tools/stage_overlay.py" "$code/Tools/portrait_pack.py" "$code/Tools/bigfile.py" "$fixture/Tools/"
printf 'CommandButton TestButton\nEnd\n' > "$fixture/Data/INI/ClassicCommands.ini"
printf 'FXList TestEffect\nEnd\n' > "$fixture/Data/INI/ClassicVisuals.ini"
for name in WeaponReforged.ini ControlBarProReforged.ini; do
  printf 'retired overlay\n' > "$fixture/Data/INI/$name"
  cp "$fixture/Data/INI/$name" "$overlay/Data/INI/$name"
done
printf 'retired voice\n' > "$fixture/Data/Audio/Speech/retired.wav"
cp "$fixture/Data/Audio/Speech/retired.wav" "$overlay/Data/Audio/Speech/retired.wav"
printf 'custom voice\n' > "$overlay/Data/Audio/Speech/custom.wav"
printf 'current window\n' > "$fixture/Data/Window/Current.wnd"
printf 'obsolete window\n' > "$overlay/Window/Removed.wnd"
printf 'obsolete ini\n' > "$overlay/Data/INI/Removed.ini"
printf 'custom data\n' > "$overlay/Data/Custom/keep.txt"
printf 'custom art\n' > "$overlay/Art/Custom/keep.txt"
printf 'installed art archive\n' > "$overlay/ReforgedTest.big"
printf 'custom root file\n' > "$overlay/keep.txt"
ln -s ReforgedTest.big "$overlay/ReforgedLinked.big"
cp /bin/false "$package/bin/generals"
cp /bin/true "$temporary/built-generals"
cp "$package/bin/generals" "$temporary/previous-generals"
cp "$temporary/built-generals" "$temporary/source-before"
publisher="$fixture/Tools/publish-linux-executable.sh"

bash "$publisher" "$temporary/built-generals" "$package/bin/generals" > "$temporary/publish.log" 2>&1 \
  || { cat "$temporary/publish.log"; fail "publish failed"; }
"$package/bin/generals" || fail "new executable does not run"
cmp "$temporary/built-generals" "$temporary/source-before" || fail "build executable changed"
for name in ClassicCommands.ini ClassicVisuals.ini; do
  [ -f "$overlay/Data/INI/$name" ] || fail "required $name was not published"
  perl -e 'local $/; $_=<>; exit(/(?<!\r)\n/ ? 1 : 0)' "$overlay/Data/INI/$name" \
    || fail "$name did not receive packaged CRLF line endings"
done
[ -f "$overlay/Window/Current.wnd" ] || fail "current window absent"
[ ! -e "$overlay/Window/Removed.wnd" ] && [ ! -e "$overlay/Data/INI/Removed.ini" ] \
  && [ ! -e "$overlay/Data/INI/WeaponReforged.ini" ] && [ ! -e "$overlay/Data/INI/ControlBarProReforged.ini" ] \
  && [ ! -e "$overlay/Data/Audio/Speech/retired.wav" ] \
  || fail "obsolete managed files survived"
[ "$(cat "$overlay/ReforgedTest.big")" = 'installed art archive' ] \
  && [ "$(readlink "$overlay/ReforgedLinked.big")" = ReforgedTest.big ] \
  && [ "$(cat "$overlay/Data/Custom/keep.txt")" = 'custom data' ] \
  && [ "$(cat "$overlay/Art/Custom/keep.txt")" = 'custom art' ] \
  && [ "$(cat "$overlay/Data/Audio/Speech/custom.wav")" = 'custom voice' ] \
  && [ "$(cat "$overlay/keep.txt")" = 'custom root file' ] \
  || fail "unrelated files or art changed"
backups=("$package"/.thin-publish-backup.*)
[ "${#backups[@]}" -eq 1 ] && [ -d "${backups[0]}" ] || fail "missing recovery directory"
cmp "$temporary/previous-generals" "${backups[0]}/previous/bin/generals" || fail "previous executable not recoverable"
[ -f "${backups[0]}/previous/share/generals-modernized/overlay/Window/Removed.wnd" ] \
  || fail "previous overlay not recoverable"
cmp "$fixture/Data/Audio/Speech/retired.wav" "${backups[0]}/previous/share/generals-modernized/overlay/Data/Audio/Speech/retired.wav" \
  || fail "retired voice not recoverable"
echo "ok: executable and required runtime data publish together; obsolete files removed, custom files/art preserved, recovery retained"

# A real staging error: stage-overlay.sh cannot normalize a missing INI directory. Neither the
# installed package nor its successful-publish backup may change when preparation fails.
cp -a "$package" "$temporary/expected-package"
mv "$fixture/Data/INI" "$fixture/Data/INI-unavailable"
if bash "$publisher" "$temporary/built-generals" "$package/bin/generals" > "$temporary/staging-failure.log" 2>&1; then
  fail "missing source INI did not fail staging"
fi
diff -r --no-dereference "$temporary/expected-package" "$package" || fail "failed staging changed installed files"
mv "$fixture/Data/INI-unavailable" "$fixture/Data/INI"
echo "ok: failed staging leaves the executable, overlay, and recovery backup unchanged"

# Fail after overlay swaps, when the new executable is moved into place. The old executable and
# the entire old managed overlay must be restored, including files removed by this new publish.
mkdir -p "$temporary/failing-tools"
real_mv=$(command -v mv)
cat > "$temporary/failing-tools/mv" <<'WRAPPER'
#!/usr/bin/env bash
for argument in "$@"; do
  case "$argument" in */next/bin/generals) echo 'injected executable replacement failure' >&2; exit 1;; esac
done
exec "$PUBLISH_TEST_REAL_MV" "$@"
WRAPPER
chmod +x "$temporary/failing-tools/mv"
printf 'changed window\n' > "$fixture/Data/Window/Current.wnd"
rm "$fixture/Data/INI/ClassicCommands.ini"
for target in "$overlay" "$temporary/expected-package/share/generals-modernized/overlay"; do
  cp "$fixture/Data/Audio/Speech/retired.wav" "$target/Data/Audio/Speech/retired.wav"
done
if PATH="$temporary/failing-tools:$PATH" PUBLISH_TEST_REAL_MV="$real_mv" \
  bash "$publisher" "$temporary/built-generals" "$package/bin/generals" > "$temporary/replacement-failure.log" 2>&1; then
  fail "injected replacement error did not fail publishing"
fi
diff -r --no-dereference "$temporary/expected-package" "$package" || fail "failed replacement did not restore installed files"
echo "ok: failed executable replacement rolls the executable and runtime overlay back together"

# CLion runs the build from the publisher itself. Reject a failed build even if a previous
# binary is available, and exercise the play handoff with an executable that reports its args.
fixture_repo="$temporary/source tree"
mkdir -p "$fixture_repo/build-linux"
cp /bin/false "$fixture_repo/build-linux/generals"
cat > "$fixture_repo/arguments.c" <<'GAME'
#include <stdio.h>
int main(int argc, char **argv) {
  for (int i = 1; i < argc; ++i) puts(argv[i]);
  return 0;
}
GAME
cat > "$fixture_repo/build-linux.sh" <<'BUILD'
#!/usr/bin/env bash
set -eu
[ "$*" = 'Release generals' ]
[ "${PUBLISH_TEST_BUILD_FAIL:-0}" = 0 ]
root=$(dirname "$0")
"$CC" "$root/arguments.c" -o "$root/build-linux/generals"
BUILD
chmod +x "$fixture_repo/build-linux.sh"
if PUBLISH_TEST_BUILD_FAIL=1 bash "$publisher" --build "$package/bin/generals" > "$temporary/build-failure.log" 2>&1; then
  fail "failed build published an outdated executable"
fi
diff -r --no-dereference "$temporary/expected-package" "$package" || fail "failed build changed the installed package"
CC="${CC:-cc}" bash "$publisher" --build "$package/bin/generals" --play -maxframes 5 > "$temporary/play.log" 2>&1 \
  || { cat "$temporary/play.log"; fail "build and play failed"; }
[ "$(tail -n 5 "$temporary/play.log")" = "$(printf '%s\n' -nosizzle -noshellmap -multiInstance -maxframes 5)" ] \
  || fail "play did not start the newly built executable with its launch arguments"
echo "ok: failed builds cannot publish stale binaries; a successful build can publish and start the game"

fresh="$temporary/new install"
legacy="$temporary/older install"
old_overlay="$legacy/share/zero-hour-reforged/overlay"
mkdir -p "$old_overlay"
printf 'custom data\n' > "$old_overlay/keep.txt"
for dest in "$fresh" "$legacy"; do
  bash "$publisher" "$temporary/built-generals" "$dest/bin/generals" >/dev/null
done
test -s "$fresh/share/generals-modernized/overlay/Data/INI/ClassicVisuals.ini"
test ! -e "$fresh/share/zero-hour-reforged"
test -s "$old_overlay/Data/INI/ClassicVisuals.ini"
test -s "$old_overlay/keep.txt"
test ! -e "$legacy/share/generals-modernized"
echo "ok: new installs use Generals Modernized and existing portable overlays stay usable"
