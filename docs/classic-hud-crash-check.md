# Stock replay and observer regression checks

The replay crash came from the custom strip requesting
`ControlBar.wnd:ControlBarProBlockInputMoney`, absent from the stock control bar. The strip is retired.
`ReplayControlInit` now captures the archive's actual device draw, preserves its draggable parent,
four original gadgets and geometry, and exposes the original buttons/readout by clearing the unfinished
SEE_THRU flags. The draw wrapper updates Pause/Resume, speed and availability before calling that
same archive draw. Slower/Faster and Pause use the existing replay command path; Next Frame uses a
one-frame seek and pauses at the logic target. No UI placement depends on a fork money panel.

The observer crash came from enumerating the neutral map player as a computer opponent. The neutral
player deliberately has `PLAYER_COMPUTER` type and a null PlayerTemplate (`Player::init(NULL)`), so
fetching its faction EnabledImage dereferenced the null template. Observer rows now follow mapped
player seats in the reference order, use occupied GameInfo only for team metadata, and exclude
neutral/map/observer players before looking up stock faction icons. The eight buttons, player/team
labels, original information view and cancel interaction remain available. Campaign fallback lists the
original human player. The reference loops and stock fields are in
`Core/GameEngine/Source/GameClient/GUI/ControlBar/ControlBarObserver.cpp` in the improved-original tree.

## Native replay check

Use the parent verifier's successfully recorded stock-skirmish fixture from
`build-linux/classic-goal/evidence/integrated-replay`. Replay it with the rebuilt binary and original
archive ReplayControl.wnd. Confirm no exit139 and no fork-strip/money-anchor lookup. Capture the actual
four buttons plus speed readout, click Slower/Faster and confirm speed changes; Pause must stop frames,
Next Frame must advance one frame and remain paused, and Resume must continue playback. The whole
original parent should drag without changing gameplay selection. Repeat with the other graphics preset.

## Native observer check

Repeat the parent verifier's `-observer` Twilight Flame startup from the fixture/command under
`build-linux/classic-goal/evidence/integrated-crash` (area.full-log records the former failure).
Confirm no null-template image lookup and visible original observer buttons for occupied players.
Select each available player, verify the stock name/team and faction icon plus original information
widgets, then cancel back to the list. Test an ordinary replay observer, a defeated player who stays,
and a second match in the same process to catch stale widget/row state. Both graphics presets must
retain the same original controls. No proprietary WND/art is copied into tracked sources.

These are source repairs with static checks only. Native tests belong to the parent runtime slot;
this worker did not build, run, stage or install.

## Wide HUD anchoring and persistent observer visibility

The release-shape witness is `native-acceptance/runs/6b66fe0c6766` under the goal scratch.
Its USA 1280x720 root at y579 and Toxin 2560x1080 root at y1940 were captured during the
bottom slide. The slide displaced vertically by display **width**, while velocity/slowdown were
cached when the animation manager was created, potentially at the shell's old resolution. The
bottom slide now uses display height and refreshes its height-based velocity/threshold at each
registration. This preserves the original easing without stretching its duration on ultrawide.
Before capturing the stock default anchor, layout now resets any running slide to its saved rest;
Show/Toggle also reset before applying the requested stage. No extra child/radar/command scaling
is introduced: archive placement and scheme painting keep their shared 800x600 transform.

The observer-list tree in that witness contains only ControlBarParent and LeftHUD after opening.
`isCurrentSchemePainted()` wrongly accepted every stock scheme, enabling the fork observer console's
`keepConsoleWindows()` and hiding every original root child except the radar. The predicate now
requires an actual Pro scheme and a nonretail layout, so the existing console guard restores/retains
stock windows. Observer rows refresh twice per second after player/seat initialization. Mapped seats
remain authoritative even if the live lobby metadata is absent; neutral/map/null-template players
are still excluded before icon lookup.

For the next native pass, repeat 800x600 GLA, 1024x768 China, 1280x720 America, 2560x1080 Toxin,
and 1280x720 Twilight Flame observer. Wait for the control-bar animation manager itself to settle
(the shell's `uistate.anim` does not report that manager). At rest the root's x/y must be
`(0, floor(416 * height / 600))`, matching the archived WND, with width
`floor(799 * width / 800)` and height `floor(183 * height / 600)` under the existing loader.
Expected y values are 416, 532, 499 and 748 respectively; unchanged 4:3 radar and command hit
rectangles must line up with their art. Repeat Show/Hide during a slide, reapply a scheme, change
resolution/rebuild the layout, and start a second match; the rest anchor must not accumulate an
animated offset or a second scale. Observer should expose exactly the three actual faction rows,
allow each row to open its original information pane, and Cancel should return to the list.
This pass is source-only: no build, game, GPU, install or stage operation was performed by this worker.
