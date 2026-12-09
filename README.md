# Command & Conquer Generals Modernized

![Command & Conquer Generals Modernized logo from the Zero Hour menu](.github/media/readme/zero-hour-modernized-logo.png)

Generals Modernized is a fork of Zero Hour Reforged for Windows and Linux. It restores the original
balance, armies and in-game interface, with optional modern water, shadows and weather. Play the
campaigns from Generals and Zero Hour, Generals’ Challenge, skirmish and multiplayer.

## Downloads

Get the Windows and Linux packages from the [Classic release](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/releases/tag/v1.0.0-classic).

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

- Choose the standard AppImage for HD portraits or the one ending in `-original-portraits.AppImage` for the smaller download. Make it executable and run it.
- For the portable ZIP or tarball, extract it and run `sh ./zero-hour-reforged.sh` from the extracted folder.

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

## Graphics and menus

- Turn off **Options → Graphics → Original Graphics** and restart to use the modern effects.
  [Water](docs/linux.md#modern-water-options) · [Weather](docs/linux.md#weather) · [Ray tracing](docs/linux.md#hardware-ray-tracing-and-lighting)
- Clear **Options → Interface → Menus → Original Main Menu** to switch to the Zero Hour menu.
- **Options → Graphics → More... → HD Portraits** enables the 525 bundled portraits and command cards in the full downloads.
  It starts enabled. Press **Accept** and restart to apply a change. The smaller downloads always use the portraits from your installed games. [Portrait options](docs/linux.md#options-navigation)

## Screenshots

![A battle replay showing rockets and explosions across a wooded battlefield](.github/media/readme/battle-replay.png)

| Generals main menu | Zero Hour main menu with Modern water |
| --- | --- |
| ![The gold Generals Modernized menu over a town with tanks and Humvees](.github/media/readme/generals-menu.png) | ![The blue Generals Modernized menu over a ship on modern water in the rain](.github/media/readme/zero-hour-menu.png) |

## Build

For packaged development builds, look for `classic-x86_64-packages` in a successful `feat/classic-mode` run.
[Build workflow](https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux/actions/workflows/linux-release.yml?query=branch%3Afeat%2Fclassic-mode)

### Windows build

The Windows x64 build uses MinGW-w64 GCC 16 and Ninja. After configuring the build, use
`.\windows-game.ps1 PublishAndPlay` to build and launch it. [Windows build and packaging guide](PORTING.md#sdl-gpu-renderer-and-windows-x64-gcc-build)

### Linux build

Install the build dependencies for your distribution. [Linux build prerequisites](PORTING.md#linux)

```sh
git clone --branch feat/classic-mode https://github.com/Shin-Aska/CnCGeneralsZH-Reforged-Linux.git
cd CnCGeneralsZH-Reforged-Linux
./build-linux.sh Release
./build-linux/ZeroHourReforged/bin/generals
```

[CLion run configurations](.run/) · [VS Code setup](docs/linux.md#vs-code-launch-setup) ·
[Linux test guide](docs/linux.md#checks-with-game-data)

## Contributing and credits

Include your operating system, GPU, driver and relevant logs in bug reports.
[Contributing guide](CONTRIBUTING.md)

Built on EA’s released source, Olcay Seygan’s Zero Hour Reforged, İlyas Akın’s native port
and work from TheSuperHackers. [Zero Hour Reforged source](https://github.com/olcayseygan/CnCGeneralsZH-Reforged) ·
[GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode) · [Notices](NOTICE.md) · [License](LICENSE.md)
