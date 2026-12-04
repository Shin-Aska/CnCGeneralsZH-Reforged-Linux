#ifndef INCLUDED_HD_ASSETS_MANAGER_H
#define INCLUDED_HD_ASSETS_MANAGER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Optional, pinned v4.2.0 artwork. The background worker operates on files and snapshots.
namespace HDAssets {
enum class PackId { Textures, Units, Maps, Skins };
enum class PackState { Unchecked, Missing, Checking, Queued, Downloading, Paused, Verifying,
    InstalledManaged, InstalledManual, RemovalPending, Error };
struct PackSnapshot {
    PackId id;
    std::string title, displaySize;
    PackState state = PackState::Unchecked;
    uint64_t downloaded = 0, total = 0, removableBytes = 0;
    std::string detail;
    bool restartRequired = false;
};
struct Snapshot {
    std::vector<PackSnapshot> packs;
    std::vector<std::string> sources;
    std::string artDirectory, error;
    bool invitationSeen = false, busy = false, inspected = false;
};
class Manager {
public:
    Manager();
    ~Manager();
    Manager(const Manager &) = delete;
    Manager &operator=(const Manager &) = delete;
    // Call before mounting the package overlay: pending removals run only here.
    void initialize(const std::string &userDirectory);
    // Explicit management action: verifies installed packs asynchronously, once per process.
    // initialize() and snapshot() never trigger archive inspection.
    void inspectPacks();
    Snapshot snapshot() const;
    bool invitationNeeded() const;
    void dismissInvitation();
    bool download(const std::vector<PackId> &, std::string &error);
    void pause();
    void resume();
    void cancel();
    bool scheduleRemoval(PackId, std::string &error);
    // HTTPS release-folder URLs; the immutable official source is always first.
    bool setSources(const std::vector<std::string> &, std::string &error);
    void shutdown();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
Manager &manager();
}
#endif
