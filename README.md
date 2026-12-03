# Command and Conquer Generals Modernized

An experimental fork of Zero Hour Reforged that runs Generals and Zero Hour
natively on 64-bit Linux with SDL3 and Vulkan. [Upstream project](https://zerohour.gg) ·
[Upstream source](https://github.com/olcayseygan/CnCGeneralsZH-Reforged)

The `feat/classic-mode` branch builds on Linux 4.5.2 and focuses on performance with the
original Zero Hour rules. Its playable modes are limited to campaigns, Generals’ Challenge, skirmish and multiplayer.
Players can choose Original or Modern graphics with the same match rules. [Restoration checklist](docs/classic-restoration-plan.md)

## Downloads

[Download the latest Zero Hour Reforged Linux release](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/releases/latest)

Choose an AppImage, portable archive, DEB, RPM, Arch package or Flatpak. Native builds
target x86_64 and require glibc 2.31 or newer and fontconfig. [Package details](PORTING.md#linux-packages)

For development builds, look for `linux-x86_64-packages` in the completed
[Linux workflow runs](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/actions/workflows/linux-release.yml).

## Play

You’ll need a working Vulkan driver and your own installed copies of **Generals and Zero Hour**.

1. Launch Reforged. Make the AppImage executable first. For the portable archive, extract it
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
Press **Accept** to apply and save it; during a match the change appears when you return to the main menu.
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

Some of these options are still only in this fork, including path-traced reflections,
volumetric toxin impacts and aircraft wash on Modern water.
[What has reached upstream](docs/upstream-status.md)

![A carrier and escort ships surrounded by helicopters and circular rotor wash on Modern water](.github/media/readme/fleet-water.png)

## Build

Install the build dependencies for your distribution before compiling. [Linux build prerequisites](PORTING.md#linux)

```sh
git clone https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux.git
cd CnCGeneralsZH-Reforged-Linux
./build-linux.sh Release
./build-linux/ZeroHourReforged/bin/generals
```

[CLion run configurations](.run/) · [VS Code setup](docs/linux.md#vs-code-launch-setup) ·
[Linux test guide](docs/linux.md#checks-with-game-data)

## Contributing and credits

Include your distribution, GPU, driver and relevant logs in bug reports.
[Contributing guide](CONTRIBUTING.md)

Built on EA’s released source, İlyas Akın’s native port and work from TheSuperHackers.
[GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) · [Notices](NOTICE.md) · [License](LICENSE.md)
