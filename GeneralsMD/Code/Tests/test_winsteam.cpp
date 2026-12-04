#include "test_harness.h"
#include "winsteam.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <windows.h>

namespace fs = std::filesystem;

TEST(steam_libraries_find_each_game_independently)
{
    // Isolated from the machine's registry, libraries and installed games.
    const auto root = fs::temp_directory_path() / ("zh-steam-" + std::to_string(GetCurrentProcessId()));
    if (!fs::create_directory(root)) { CHECK(false); return; }
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); }
    } cleanup{root};
    const auto client = root / "Steam";
    const auto other = root / "Second library";
    const auto apps = client / "steamapps";
    const auto otherApps = other / "steamapps";
    const auto base = apps / "common" / "Command and Conquer Generals";
    const auto zh = otherApps / "common" / "Custom expansion";
    fs::create_directories(base);
    fs::create_directories(zh);
    std::ofstream(base / "Textures.big").put('B');
    std::ofstream(zh / "INIZH.big").put('Z');
    std::ofstream(otherApps / "appmanifest_2732960.acf") << "\"AppState\"\n{\n\"installdir\" \"Custom expansion\"\n}\n";
    // A stale manifest in the main library does not mask the real install on the other drive.
    std::ofstream(apps / "appmanifest_2732960.acf") << "\"installdir\" \"Missing expansion\"\n";
    const auto library = other.u8string();
    const std::string utf8(library.begin(), library.end());
    for (const char *key : {"path", "1"}) {
        std::ofstream(apps / "libraryfolders.vdf") << std::quoted(key) << " " << std::quoted(utf8) << "\n";
        const auto result = WinSteam::findInstalls(client.native());
        CHECK(fs::path(result.zeroHour) == zh);
        CHECK(fs::path(result.generals) == base);
    }
    fs::remove(zh / "INIZH.big");
    CHECK(WinSteam::findInstalls(client.native()).zeroHour.empty());
    CHECK(!WinSteam::assetDirectory("Data/../profiles"));
    CHECK(!WinSteam::assetDirectory("C:/Games/Data"));
    CHECK(WinSteam::assetDirectory("data/english/movies"));
}
