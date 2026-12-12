# Command & Conquer Generals Modernized

Generals Modernized is a native 64-bit source port of **Command & Conquer: Generals and Zero Hour**
for **Windows and Linux**. It restores the original factions, balance, and interface, with optional
modern water, shadows, weather, HD portraits, and widescreen HUD layouts. Play the campaigns from
both games, Generals’ Challenge, skirmish, and multiplayer.

Both builds use Vulkan through SDL3 and require the original game files from Generals and
Zero Hour. The Steam editions are the tested setup.

![Command & Conquer Generals Modernized logo from the Zero Hour menu](.github/media/readme/zero-hour-modernized-logo.png)

## Downloads

[Download the latest Windows or Linux release](https://github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized/releases/latest) ·
[Modernized on ModDB](https://www.moddb.com/mods/command-conquer-generals-modernized)

Version 1.1.1 updates Linux download and launcher names. [Read the release notes](docs/releases/v1.1.1-classic.md).

![Command & Conquer Generals Modernized 1.1.0 release highlights](.github/media/releases/v1.1.0-classic-launch.png)

Version 1.1.0 added retouched HD portraits and widescreen HUD placement, corrected the stretching in
1.0.0, and fixed idle-worker selection, incomplete Advanced lobby options on first display,
post-game screen lockouts and ragdoll impacts. [Read the release notes](docs/releases/v1.1.0-classic.md).

## Play

Install **both Command & Conquer Generals and Command & Conquer Generals Zero Hour**. Modernized
uses the original game files from both installs. The Steam editions are the tested setup. Both
platforms use SDL3 and require a Vulkan-capable graphics driver.
[Generals on Steam](https://store.steampowered.com/app/2229870/) · [Zero Hour on Steam](https://store.steampowered.com/app/2732960/)

### Windows x64

- Choose `GeneralsModernized.exe` for HD portraits or `GeneralsModernized-OriginalPortraits.exe` for the smaller download. Double-click either file to play.
- For the portable build, extract `GeneralsModernized-windows-x64.zip` and open `Play.cmd`.

The game finds both Steam installs automatically, even if they are in different Steam libraries.

### Linux x86_64

- Choose `generals-modernized-1.1.1-x86_64.AppImage` for HD portraits or `generals-modernized-1.1.1-x86_64-original-portraits.AppImage` for the smaller download. Make it executable and run it.
- For the portable ZIP or tarball, extract it and run `sh ./generals-modernized.sh` from the extracted folder.

DEB, RPM, Arch and Flatpak packages are also available. Native packages require glibc 2.31 or newer
and fontconfig. [Linux package details](PORTING.md#linux-packages)

If the folder picker opens, select the Zero Hour folder containing `INIZH.big`, then the Generals
folder containing `Textures.big` if asked. Use the same steps for EA App, Origin, disc and The First
Decade copies. The game also looks for the base game archives in `ZH_Generals/` inside Zero Hour
or in a sibling folder named `Command and Conquer Generals` or `Command & Conquer Generals`.
[Linux folder lookup](GeneralsMD/Code/GameEngineDevice/Source/PosixDevice/Install/PosixInstallRoot.cpp)

### Windows with non-Steam installs

The standard launch checks for both games in Steam. This manual setup comes from the source code
and still needs a playtest.

1. Extract the Windows portable ZIP to a separate folder.
2. Copy the Zero Hour `.big` files, including `INIZH.big`, next to `generals.exe`. Copy `langdata.dat`
   if present and keep the same relative paths for loose game data such as movies under `Data\`.
   Keep the Modernized files where paths overlap.
3. Create `ZH_Generals\` next to `generals.exe` and copy in the original Generals `.big` files,
   including `Textures.big`.
4. Open PowerShell in the extracted folder and run `.\Play.cmd -multiInstance`.

[Windows startup](GeneralsMD/Code/Main/WinMain.cpp) · [Windows archive lookup](GeneralsMD/Code/GameEngineDevice/Source/Win32Device/Common/Win32BIGFileSystem.cpp)

## FAQ

**How do I play C&C Generals and Zero Hour on Linux?** Install both original games, then make the
Modernized AppImage executable and run it. See [Linux x86_64](#linux-x86_64) for other packages and
manual game folder selection.

**Which Windows or Linux build should I download?** Use the Windows x64 executable or the Linux
x86_64 AppImage from the [latest release](https://github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized/releases/latest).
Choose the original-portraits variant for a smaller download. The [Play section](#play)
covers portable archives and distribution packages.

**Do I need both original games?** Yes. Modernized reads game data from both Generals and
Zero Hour. Steam is the tested setup. The [Play section](#play) also covers other editions.

**How does Modernized relate to Zero Hour Reforged?** Modernized is a fork of
[Zero Hour Reforged](https://github.com/olcayseygan/CnCGeneralsZH-Reforged) focused on the
original factions and balance. This repository was previously published as
`CnCGeneralsZH-Reforged-Linux`. See [credits](#contributing-and-credits) for its lineage.

**Which multiplayer builds are compatible?** For multiplayer testing, start with the same
Modernized build on every machine. The published determinism checks used the same build on one
machine. Remote multiplayer and compatibility across platforms or releases remain unverified.
[Linux test notes](docs/linux.md#upstream-integration-validation-2026-11-16)

## Graphics and menus

- Turn off **Options → Graphics → Original Graphics** and restart to use the modern effects.
  [Water](docs/linux.md#modern-water-options) · [Weather](docs/linux.md#weather) · [Ray tracing](docs/linux.md#hardware-ray-tracing-and-lighting)
- Clear **Options → Interface → Menus → Original Main Menu** to switch to the Zero Hour menu.
- **Options → Interface → HUD Placement** offers **Centered** and **Split**. Split places the minimap on the left, commands in the center and the selection portrait on the right. Choose **Full** HUD Width to dock the outer panels to the screen edges. Both layouts keep the HUD in proportion on widescreen displays.
- **Options → Graphics → More... → HD Portraits** enables the 525 bundled portraits and command cards in the full downloads.
  It starts enabled. Press **Accept** and restart to apply a change. The smaller downloads always use the portraits from your installed games. [Portrait options](docs/linux.md#options-navigation)

## Screenshots

![A battle replay showing rockets and explosions across a wooded battlefield](.github/media/readme/battle-replay.png)

| Generals main menu | Zero Hour main menu with Modern water |
| --- | --- |
| ![The gold Generals Modernized menu over a town with tanks and Humvees](.github/media/readme/generals-menu.png) | ![The blue Generals Modernized menu over a ship on modern water in the rain](.github/media/readme/zero-hour-menu.png) |

## Build

For packaged development builds, look for `classic-x86_64-packages` in a successful `main` run.
[Build workflow](https://github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized/actions/workflows/linux-release.yml?query=branch%3Amain)

### Windows build

The Windows x64 build uses MinGW-w64 GCC 16 and Ninja. After configuring the build, use
`.\windows-game.ps1 PublishAndPlay` to build and launch it. [Windows build and packaging guide](PORTING.md#sdl-gpu-renderer-and-windows-x64-gcc-build)

### Linux build

Install the build dependencies for your distribution. [Linux build prerequisites](PORTING.md#linux)

```sh
git clone --branch main https://github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized.git
cd Command-and-Conquer-Generals-Modernized
./build-linux.sh Release
./build-linux/GeneralsModernized/bin/generals
```

[CLion run configurations](.run/) · [VS Code setup](docs/linux.md#vs-code-launch-setup) ·
[Linux test guide](docs/linux.md#checks-with-game-data)

The earlier Reforged Linux development is preserved on [feat/reforged-linux](https://github.com/Shin-Aska/Command-and-Conquer-Generals-Modernized/tree/feat/reforged-linux).

## Contributing and credits

Include your operating system, GPU, driver and relevant logs in bug reports.
[Contributing guide](CONTRIBUTING.md)

Built on EA’s released source, Olcay Seygan’s Zero Hour Reforged, İlyas Akın’s native port
and work from TheSuperHackers. [Zero Hour Reforged source](https://github.com/olcayseygan/CnCGeneralsZH-Reforged) ·
[GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) · [Notices](NOTICE.md) · [License](LICENSE.md)
