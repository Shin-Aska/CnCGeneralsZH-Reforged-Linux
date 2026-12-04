# Command and Conquer Generals Modernized

**Generals Modernized** is a dedicated fork of **Command & Conquer Generals: Zero Hour Reforged**.
It restores the original game balance, army rosters and in-game interface. The playable modes are
campaigns, Generals’ Challenge, skirmish and multiplayer. [Classic restoration checklist](docs/classic-restoration-plan.md)

The goal is to run *Generals* and *Zero Hour* from one standalone executable with a shared
SDL3 GPU rendering pipeline for Windows, macOS and Linux. The project carries forward Reforged’s
engine-level bug fixes and the Linux port’s graphical improvements, including modern water,
improved shadows and weather effects. On Linux and Windows x64 GCC 16 builds, players can use Original or Modern graphics
with the same match rules.

## Screenshots

![A battle replay showing rockets and explosions across a wooded battlefield](.github/media/readme/battle-replay.png)

| Generals main menu | Zero Hour main menu with Modern water |
| --- | --- |
| ![The gold Generals Modernized menu over a town with tanks and Humvees](.github/media/readme/generals-menu.png) | ![The blue Generals Modernized menu over a ship on modern water in the rain](.github/media/readme/zero-hour-menu.png) |

## Downloads

[Browse published Linux releases](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/releases)

Choose an AppImage, portable archive, DEB, RPM, Arch package or Flatpak. Native builds
target x86_64 and require glibc 2.31 or newer and fontconfig. [Package details](PORTING.md#linux-packages)

To try the current version of Generals Modernized, follow the [build instructions](#build).
For packaged development builds, look for `linux-x86_64-packages` in completed
[Linux workflow runs](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/actions/workflows/linux-release.yml).

## Play

You’ll need a working Vulkan driver and your own installed copies of **Generals and Zero Hour**.

1. Launch Generals Modernized. Make the AppImage executable first. For the portable archive, extract it
   and run `./zero-hour-reforged.sh`.
2. If prompted, select the Zero Hour folder containing `INIZH.big`. The launcher may also ask
   for the original Generals folder.
3. Choose **Solo Play** for campaigns or skirmish.

HD packs start disabled. Download optional packs from **Options → Graphics → Manage HD Assets**.
Downloading a pack does not enable it. Under **Graphics → More... → HD Artwork**, choose textures
and terrain, unit models, map models or online skins independently, then press **Accept** and restart.
Original Graphics and quality presets keep these choices. **Defaults** clears all four. Old HD settings
from earlier releases do not enable them. Türkiye’s art archive is excluded.

The manager shows current sizes and checks its inventory when opened.
[HD asset setup](docs/releases/v4.2.0.md#optional-hd-assets)

Options uses nine tabs across the top. On Graphics, Controls and Interface, **More...**
opens additional settings. **Back** returns to the first page. **Cancel** discards changes and
**Accept** applies and saves them. The version line reads **Generals Modernized v1.0.0**.

The original C&C Generals menu and warm colours are the default, including for existing profiles.
Under **Options → Interface → Menus**, clear **Original Main Menu** to choose the Zero Hour menu.
Press **Accept** to save it. During a match the change appears when you return to the main menu.
This choice is independent of graphics, HD artwork and match rules.

## Experimental graphics

Turn off **Options → Graphics → Original Graphics** and restart to use these settings.

- Choose **Modern** under **Options → Water → Surface → Water Style** for Clean FFT waves that bend along shores, ship foam and optional
  path-traced reflections. Supported Vulkan GPUs use compute shaders for the waves by default.
  [Water settings](docs/linux.md#modern-water-options) · [Reflection modes](docs/linux.md#water-reflections)
- Turn on **Options → Effects → Battlefield → Weather** for rain, snow and blowing sand. Choose **Volumetric** under
  **Effects → Smoke & Particles → Toxin & Radiation Clouds** for volumetric toxin impacts and puddles.
  [Weather settings](docs/linux.md#weather) · [Cloud effects](docs/hazard-clouds.md)
- **Hardware RT**, under **Options → Graphics → More... → Detail**, is opt-in on compatible
  Vulkan GPUs for water reflections and some sun shadows. [Ray tracing settings](docs/linux.md#hardware-ray-tracing-and-lighting)

**Options → Effects → Smoke & Particles → Air Wash/Crash** controls aircraft wash over
ground and water and crash visuals, including with Original Graphics enabled. It starts on. Press
**Accept** to apply and save a change. **Water → Surface → Water Splashes** controls impact
spray and foam. [Aircraft effects](docs/linux.md#aircraft-wash-and-crash-effects)

## Build

Windows x64 and Linux use SDL3 GPU with Vulkan. The Windows x64 build uses MinGW-w64 GCC 16
and Ninja. macOS uses Metal, and Windows ARM64 still defaults to native Direct3D.
[Windows GCC build commands and renderer details](PORTING.md#sdl-gpu-renderer-and-windows-x64-gcc-build)

Install the build dependencies for your distribution before building the current Linux version.
[Linux build prerequisites](PORTING.md#linux)

```sh
git clone --branch feat/classic-mode https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux.git
cd CnCGeneralsZH-Reforged-Linux
./build-linux.sh Release
./build-linux/ZeroHourReforged/bin/generals
```

[CLion run configurations](.run/) · [VS Code setup](docs/linux.md#vs-code-launch-setup) ·
[Linux test guide](docs/linux.md#checks-with-game-data)

## Contributing and credits

Include your distribution, GPU, driver and relevant logs in bug reports.
[Contributing guide](CONTRIBUTING.md)

Built on EA’s released source, Olcay Seygan’s Zero Hour Reforged, İlyas Akın’s native port
and work from TheSuperHackers. [Zero Hour Reforged source](https://github.com/olcayseygan/CnCGeneralsZH-Reforged) ·
[GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) · [Notices](NOTICE.md) · [License](LICENSE.md)
