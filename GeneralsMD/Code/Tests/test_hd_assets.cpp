// Deterministic storage/ownership fixtures: HD_ASSETS_TESTING uses three-byte SHA-256-pinned
// archives and substitutes only the network entry point. No game/user data or network is used.
#include "Common/HDAssetsManager.h"
#include "Common/HDAssetsTransport.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>
#include "../GameEngine/Source/Common/HDAssetsWindowsFiles.h"
#else
#include <sys/inotify.h>
#endif
#include <unistd.h>
using namespace HDAssets;
namespace fs = std::filesystem;
#define REQUIRE(x) do { if (!(x)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #x); } while (0)
namespace {
std::mutex callsMutex;
std::vector<std::string> calls;
std::vector<std::string> requestedArchives;
std::atomic<int> mode{0}, offsets{0}; // 1 official failure, 2 corruption once, 3 slow transfer
struct Temp {
    std::string path;
#ifdef _WIN32
    Temp() {
        static unsigned serial=0;
        do { path=(fs::temp_directory_path()/("zh-hd-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(++serial))).string(); }
        while(!fs::create_directory(path));
    }
#else
    Temp() { char p[] = "/tmp/zh-hd-assets-test-XXXXXX"; char *made = mkdtemp(p); REQUIRE(made); path = made; }
#endif
    ~Temp() {
#ifdef _WIN32
        for(const auto &candidate : {fs::path(art()),fs::path(art())/".hd-assets-v420"}) {
            DWORD attrs=GetFileAttributesW(candidate.c_str());
            if(attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_REPARSE_POINT)) RemoveDirectoryW(candidate.c_str());
        }
#endif
        std::error_code error;fs::remove_all(path,error);
    }
    std::string art() const { return path + "/ReforgedArt"; }
};
// A junction exercises the directory-reparse checks on Windows without requiring
// Developer Mode or the privilege needed to create a directory symlink.
void linkDirectory(const fs::path &target,const fs::path &link) {
#ifdef _WIN32
    REQUIRE(fs::create_directory(link));
    const std::wstring destination=L"\\??\\"+fs::absolute(target).make_preferred().wstring();
    struct Junction {
        DWORD tag; WORD length,reserved,offset,size,displayOffset,displaySize;
        wchar_t text[8192];
    } data{};
    REQUIRE(destination.size()+2 < sizeof(data.text)/sizeof(wchar_t));
    data.tag=IO_REPARSE_TAG_MOUNT_POINT;
    data.size=static_cast<WORD>(destination.size()*sizeof(wchar_t));
    data.displayOffset=data.size+sizeof(wchar_t);
    data.length=8+data.displayOffset+sizeof(wchar_t);
    memcpy(data.text,destination.c_str(),data.size);
    HANDLE dir=CreateFileW(link.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    REQUIRE(dir!=INVALID_HANDLE_VALUE);
    DWORD returned=0;
    BOOL ok=DeviceIoControl(dir,FSCTL_SET_REPARSE_POINT,&data,8+data.length,nullptr,0,&returned,nullptr);
    CloseHandle(dir); REQUIRE(ok);
#else
    fs::create_directory_symlink(target,link);
#endif
}
void put(const std::string &path, const std::string &data) { std::ofstream f(path,std::ios::binary); f << data; REQUIRE(f.good()); }
std::string get(const std::string &path) { std::ifstream f(path,std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
Snapshot idle(Manager &m) {
    m.inspectPacks(); // Every existing fixture deliberately enters asset management.
    for (unsigned i = 0; i < 500; ++i) { auto s = m.snapshot(); if (!s.busy) return s; std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    throw std::runtime_error("manager did not become idle");
}
PackSnapshot pack(Manager &m, PackId id) { return m.snapshot().packs[static_cast<size_t>(id)]; }
void resetCalls(int value) { std::lock_guard<std::mutex> g(callsMutex); calls.clear(); requestedArchives.clear(); mode = value; offsets = 0; }
}
namespace HDAssets {
bool fixtureFetch(const std::string &source, const std::string &name, uint64_t total, int fd,
    const std::function<bool()> &proceed, const std::function<void(uint64_t)> &progress, std::string &error)
{
    { std::lock_guard<std::mutex> g(callsMutex); calls.push_back(source); requestedArchives.push_back(name); }
    if (mode == 4 && name == "ReforgedTextures.big") { error = "fixture second archive failure"; return false; }
    if (mode == 1 && source.find("zerohour.gg") != std::string::npos) { error = "fixture official failure"; return false; }
    struct stat s{}; REQUIRE(!fstat(fd, &s)); offsets = int(s.st_size);
    REQUIRE(total == 3); REQUIRE(lseek(fd, s.st_size, SEEK_SET) >= 0);
    const char *bytes = mode.exchange(mode == 2 ? 0 : mode.load()) == 2 ? "bad" : "abc";
    for (uint64_t i = s.st_size; i < total; ++i) {
        if (mode == 3) std::this_thread::sleep_for(std::chrono::milliseconds(90));
        if (!proceed()) { error = "fixture interrupted"; return false; }
        REQUIRE(write(fd, bytes + i, 1) == 1); progress(i + 1);
    }
    error.clear(); return true;
}
}
static void responseTests() {
    Transport::URL url; std::string error; bool restart = false;
    REQUIRE(Transport::parseFolder("https://example.org:8443/releases/v4.2.0", url, error));
    REQUIRE(url.path == "/releases/v4.2.0/" && url.port == "8443");
    Transport::URL destination;
    REQUIRE(Transport::redirectTarget(url, "https://cdn.test/file.big?signature=abc%2Fxyz&expires=42", destination, error));
    REQUIRE(destination.host == "cdn.test" && destination.path == "/file.big?signature=abc%2Fxyz&expires=42");
    REQUIRE(Transport::redirectTarget(url, "/file.big?signature=abc", destination, error));
    REQUIRE(destination.host == "example.org" && destination.port == "8443");
    for (const auto *bad : {"http://cdn.test/a", "//cdn.test/a", "https://user@cdn.test/a", "https://cdn.test/a#fragment", "https://cdn.test/a\r\nX: a"}) REQUIRE(!Transport::redirectTarget(url, bad, destination, error));
    for (const auto *bad : {"http://example.org/", "https://x@y/", "https://example.org/?token=x", "https://example.org/#x", "https://example.org:0/", "https://example.org/%zz", "https://example.org/\r\nx", "https://example.org\\x/"}) REQUIRE(!Transport::parseFolder(bad, url, error));
    REQUIRE(Transport::validateResponse("HTTP/1.1 206 Partial Content\r\nContent-Length: 2\r\nContent-Range: bytes 1-2/3\r\n\r\n", 3, 1, restart, error));
    REQUIRE(!restart);
    REQUIRE(Transport::validateResponse("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n", 3, 1, restart, error)); REQUIRE(restart);
    for (const auto *bad : {"HTTP/1.1 206 Partial Content\r\nContent-Length: 2\r\nContent-Range: bytes 0-1/3\r\n\r\n", "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n", "HTTP/1.1 200 OK\r\nContent-Length: 3\r\ncontent-length: 3\r\n\r\n", "HTTP/1.1 200 OK\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n", "HTTP/1.1 302 Found\r\nContent-Length: 3\r\n\r\n"}) REQUIRE(!Transport::validateResponse(bad, 3, 1, restart, error));
}
static void startupDoesNotInspect() {
    Temp t; std::string error; resetCalls(0);
    fs::create_directory(t.art());
    const std::string skin = t.art() + "/ReforgedSkins.big";
    put(skin, "abc");
#ifdef __linux__
    int events = inotify_init1(IN_NONBLOCK | IN_CLOEXEC); REQUIRE(events >= 0);
    REQUIRE(inotify_add_watch(events, skin.c_str(), IN_OPEN | IN_ACCESS) >= 0);
#endif
    Manager m; m.initialize(t.path);
    auto before = m.snapshot();
    REQUIRE(!before.busy && !before.inspected);
    for (const auto &p : before.packs) REQUIRE(p.state == PackState::Unchecked);
    REQUIRE(!m.download({PackId::Skins}, error));
    // snapshot(), invitations and saving mirror settings also must not trigger verification.
    REQUIRE(m.invitationNeeded()); m.dismissInvitation();
    REQUIRE(m.setSources({"https://mirror.test/v4.2.0/"}, error));
#ifdef __linux__
    char bytes[4096]; REQUIRE(read(events, bytes, sizeof(bytes)) < 0 && errno == EAGAIN);
#endif
    { std::lock_guard<std::mutex> guard(callsMutex); REQUIRE(calls.empty()); }
    m.inspectPacks();
    auto after = idle(m);
    REQUIRE(after.inspected && !after.busy);
    REQUIRE(pack(m, PackId::Skins).state == PackState::InstalledManual);
#ifdef __linux__
    REQUIRE(read(events, bytes, sizeof(bytes)) > 0);
    close(events);
#endif // Explicit management opens/verifies the archive.
    m.inspectPacks(); REQUIRE(!m.snapshot().busy); // Idempotent after a completed inspection.
}
static void ownershipAndRestart() {
    Temp t; std::string error; resetCalls(0);
    Manager first; first.initialize(t.path); REQUIRE(idle(first).error.empty());
    REQUIRE(first.invitationNeeded()); first.dismissInvitation(); REQUIRE(!first.invitationNeeded());
    REQUIRE(first.setSources({"https://mirror.test/v4.2.0", "https://second.test/assets/"}, error));
    REQUIRE(first.snapshot().sources.size() == 3); REQUIRE(first.snapshot().sources[1] == "https://mirror.test/v4.2.0/");
    REQUIRE(first.download({PackId::Textures}, error)); idle(first);
    REQUIRE(pack(first, PackId::Textures).state == PackState::InstalledManaged);
    REQUIRE(pack(first, PackId::Textures).restartRequired);
    REQUIRE(first.scheduleRemoval(PackId::Textures, error));
    REQUIRE(fs::exists(t.art() + "/ReforgedTerrain.big"));
    Manager reader; reader.initialize(t.path); idle(reader);
    REQUIRE(fs::exists(t.art() + "/ReforgedTerrain.big"));
    REQUIRE(!reader.download({PackId::Skins}, error));
    first.shutdown();
    Manager blocked; blocked.initialize(t.path); idle(blocked);
    REQUIRE(fs::exists(t.art() + "/ReforgedTerrain.big")); // reader's shared lifetime lock
    REQUIRE(pack(blocked, PackId::Textures).state == PackState::RemovalPending);
    blocked.shutdown(); reader.shutdown();
    Manager next; next.initialize(t.path); idle(next);
    REQUIRE(!fs::exists(t.art() + "/ReforgedTerrain.big"));
    REQUIRE(!fs::exists(t.art() + "/ReforgedTextures.big"));
    REQUIRE(!next.invitationNeeded()); REQUIRE(next.snapshot().sources.size() == 3);
}
static void manualAndReplacement() {
    std::string error;
    Temp manual; fs::create_directory(manual.art()); put(manual.art() + "/ReforgedSkins.big", "abc");
    Manager m; m.initialize(manual.path); idle(m);
    REQUIRE(pack(m, PackId::Skins).state == PackState::InstalledManual);
    REQUIRE(!m.invitationNeeded()); REQUIRE(!m.scheduleRemoval(PackId::Skins, error));
    m.shutdown(); REQUIRE(get(manual.art() + "/ReforgedSkins.big") == "abc");
    Temp owned; Manager a; a.initialize(owned.path); idle(a); REQUIRE(a.download({PackId::Skins}, error)); idle(a);
    REQUIRE(a.scheduleRemoval(PackId::Skins, error));
    put(owned.art() + "/replacement", "abc"); fs::rename(owned.art() + "/replacement", owned.art() + "/ReforgedSkins.big");
    a.shutdown(); Manager b; b.initialize(owned.path); idle(b);
    REQUIRE(pack(b, PackId::Skins).state == PackState::InstalledManual);
    REQUIRE(get(owned.art() + "/ReforgedSkins.big") == "abc");
    REQUIRE(!b.scheduleRemoval(PackId::Skins, error));
}
static void fallbackAndSafety() {
    Temp t; std::string error; Manager m; m.initialize(t.path); idle(m);
    REQUIRE(m.setSources({"https://mirror.test/v4.2.0/"}, error)); resetCalls(1);
    REQUIRE(m.download({PackId::Skins}, error)); idle(m);
    REQUIRE(pack(m, PackId::Skins).state == PackState::InstalledManaged);
    { std::lock_guard<std::mutex> g(callsMutex); REQUIRE(calls.size() == 3); REQUIRE(calls[0].find("zerohour.gg") != std::string::npos); REQUIRE(calls[1] == calls[0]); REQUIRE(calls[2] == "https://mirror.test/v4.2.0/"); }
    resetCalls(2); REQUIRE(m.download({PackId::Textures}, error)); idle(m);
    REQUIRE(pack(m, PackId::Textures).state == PackState::InstalledManaged); // corrupt official bytes discarded, retried
    REQUIRE(get(t.art() + "/ReforgedTerrain.big") == "abc");
    m.shutdown();
    Temp symlink; Manager n; n.initialize(symlink.path); idle(n); put(symlink.path + "/outside", "keep");
#ifdef _WIN32
    fs::create_hard_link(symlink.path + "/outside", symlink.art() + "/.hd-assets-v420/ReforgedSkins.big.part");
#else
    fs::create_symlink(symlink.path + "/outside", symlink.art() + "/.hd-assets-v420/ReforgedSkins.big.part");
#endif
    resetCalls(0); REQUIRE(n.download({PackId::Skins}, error)); idle(n);
    REQUIRE(pack(n, PackId::Skins).state == PackState::Error); REQUIRE(get(symlink.path + "/outside") == "keep");
    REQUIRE(!fs::exists(symlink.art() + "/ReforgedSkins.big"));
    Temp linked; fs::create_directory(linked.art()); fs::create_directory(linked.path + "/elsewhere"); linkDirectory(linked.path + "/elsewhere", linked.art() + "/.hd-assets-v420");
    Manager bad; bad.initialize(linked.path); REQUIRE(!bad.snapshot().error.empty()); REQUIRE(!bad.invitationNeeded());
    Temp artLink; fs::create_directory(artLink.path + "/manual-target"); put(artLink.path + "/manual-target/ReforgedSkins.big", "abc");
    linkDirectory(artLink.path + "/manual-target", artLink.art());
    Manager ro; ro.initialize(artLink.path); idle(ro);
    REQUIRE(fs::equivalent(ro.snapshot().artDirectory,artLink.path + "/manual-target"));
    REQUIRE(pack(ro, PackId::Skins).state == PackState::InstalledManual);
    REQUIRE(!ro.download({PackId::Textures}, error)); REQUIRE(!ro.scheduleRemoval(PackId::Skins, error));
    REQUIRE(!fs::exists(artLink.path + "/manual-target/.hd-assets-v420"));
}
static void partialMixedAndFailedSave() {
    std::string error;
    Temp partial; Manager m; m.initialize(partial.path); idle(m); resetCalls(4);
    REQUIRE(m.download({PackId::Textures}, error)); idle(m);
    REQUIRE(pack(m, PackId::Textures).state == PackState::Error);
    REQUIRE(pack(m, PackId::Textures).removableBytes == 3);
    REQUIRE(m.scheduleRemoval(PackId::Textures, error));
    REQUIRE(fs::exists(partial.art() + "/ReforgedTerrain.big")); m.shutdown();
    Manager next; next.initialize(partial.path); idle(next); REQUIRE(!fs::exists(partial.art() + "/ReforgedTerrain.big")); next.shutdown();

    Temp mixed; fs::create_directory(mixed.art()); put(mixed.art() + "/ReforgedTerrain.big", "abc");
    Manager n; n.initialize(mixed.path); idle(n); resetCalls(0);
    REQUIRE(n.download({PackId::Textures}, error)); idle(n);
    REQUIRE(pack(n, PackId::Textures).state == PackState::InstalledManual);
    REQUIRE(pack(n, PackId::Textures).removableBytes == 3);
    // Force an atomic replacement failure, then verify an unrelated later save cannot persist it.
    const auto state = mixed.art() + "/.hd-assets-v420/state";
    fs::rename(state, state + ".backup"); fs::create_directory(state);
    REQUIRE(!n.scheduleRemoval(PackId::Textures, error));
    REQUIRE(pack(n, PackId::Textures).state != PackState::RemovalPending);
    fs::remove(state); fs::rename(state + ".backup", state);
    REQUIRE(n.setSources({"https://mirror.test/v4.2.0/"}, error)); n.shutdown();
    Manager restored; restored.initialize(mixed.path); idle(restored);
    REQUIRE(fs::exists(mixed.art() + "/ReforgedTextures.big"));
    REQUIRE(restored.scheduleRemoval(PackId::Textures, error)); restored.shutdown();
    Manager removed; removed.initialize(mixed.path); idle(removed);
    REQUIRE(get(mixed.art() + "/ReforgedTerrain.big") == "abc");
    REQUIRE(!fs::exists(mixed.art() + "/ReforgedTextures.big"));
}
static void retiredUnitsAndLegacyOwnership() {
    for (int pending : {0, 1}) {
        Temp t; std::string error; resetCalls(0);
        Manager original; original.initialize(t.path); idle(original);
        REQUIRE(original.download({PackId::Units}, error)); idle(original);
        REQUIRE(pack(original, PackId::Units).total == 9);
        REQUIRE(pack(original, PackId::Units).state == PackState::InstalledManaged);
        {
            std::lock_guard<std::mutex> guard(callsMutex);
            REQUIRE(requestedArchives == std::vector<std::string>({"ReforgedChina.big", "ReforgedGLA.big", "ReforgedUSA.big"}));
        }
        original.shutdown();
        const std::string retired = t.art() + "/ReforgedTurkiye.big";
        const std::string state = t.art() + "/.hd-assets-v420/state";
        put(retired, "existing retired art");
#ifdef _WIN32
        WindowsFiles::FileInfo info{}; int descriptor=_open(retired.c_str(),_O_RDONLY|_O_BINARY);
        REQUIRE(descriptor>=0 && !WindowsFiles::fileInfo(descriptor,&info)); _close(descriptor);
#else
        struct stat info{}; REQUIRE(!stat(retired.c_str(), &info));
#endif
        put(state, get(state) + "owned ReforgedTurkiye.big " + std::to_string(info.st_dev) + " "
            + std::to_string(info.st_ino) + " " + std::to_string(pending) + "\n");
        Manager restored; restored.initialize(t.path);
        REQUIRE(idle(restored).error.empty());
        REQUIRE(pack(restored, PackId::Units).state == PackState::InstalledManaged);
        REQUIRE(pack(restored, PackId::Units).removableBytes == 9);
        REQUIRE(restored.scheduleRemoval(PackId::Units, error));
        REQUIRE(get(retired) == "existing retired art");
        REQUIRE(get(state).find("owned ReforgedTurkiye.big ") != std::string::npos);
        restored.shutdown();
        Manager removed; removed.initialize(t.path); REQUIRE(idle(removed).error.empty());
        REQUIRE(pack(removed, PackId::Units).state == PackState::Missing);
        REQUIRE(!fs::exists(t.art() + "/ReforgedChina.big"));
        REQUIRE(!fs::exists(t.art() + "/ReforgedGLA.big"));
        REQUIRE(!fs::exists(t.art() + "/ReforgedUSA.big"));
        REQUIRE(get(retired) == "existing retired art");
        REQUIRE(!removed.scheduleRemoval(PackId::Units, error)); // Legacy-only inventory is inert.
    }
}
static void pauseCancelResume() {
    Temp t; std::string error; Manager m; m.initialize(t.path); idle(m); resetCalls(3);
    REQUIRE(m.download({PackId::Skins}, error));
    for (unsigned i=0; i<100 && pack(m, PackId::Skins).downloaded == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    m.pause();
    for (unsigned i=0; i<100 && pack(m, PackId::Skins).state != PackState::Paused; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    REQUIRE(pack(m, PackId::Skins).state == PackState::Paused);
    uint64_t bytes = pack(m, PackId::Skins).downloaded; REQUIRE(bytes > 0 && bytes < 3);
    m.cancel(); idle(m); REQUIRE(!fs::exists(t.art() + "/ReforgedSkins.big"));
    resetCalls(0); REQUIRE(m.download({PackId::Skins}, error)); idle(m);
    REQUIRE(offsets == int(bytes)); REQUIRE(pack(m, PackId::Skins).state == PackState::InstalledManaged);
}
int main() {
    try { responseTests(); startupDoesNotInspect(); ownershipAndRestart(); manualAndReplacement(); fallbackAndSafety(); partialMixedAndFailedSave(); retiredUnitsAndLegacyOwnership(); pauseCancelResume(); std::cout << "HD Assets deterministic fixtures passed\n"; return 0; }
    catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
