/* Native optional HD artwork manager. The worker owns files; this file only presents snapshots. */
#include "PreRTS.h"
#include "Common/HDAssetsManager.h"
#include "Common/GlobalData.h"
#include "Common/EarlyCommandLine.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/GameText.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetProgressBar.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
#include <SDL3/SDL.h>
#endif

#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)

namespace {
using HDAssets::PackId;
using HDAssets::PackSnapshot;
using HDAssets::PackState;
using HDAssets::manager;
enum Page { PACKS, SOURCES, INVITATION, REMOVAL, DETAILS };
WindowLayout *menu = NULL;
NameKeyType returnFocusID = NAMEKEY_INVALID;
std::vector<PackId> pendingDownloads;
GameWinDrawFunc nativeDraw = NULL;
Page page = PACKS;
HDAssets::Snapshot view;
int sourceOffset = 1, editSource = -1, removePack = -1;
std::string localError;
std::chrono::steady_clock::time_point lastRefresh;
const char *pages[] = { "Packs", "Sources", "Invitation", "Removal", "Details" };
const char *titles[] = { "Manage", "Sources", "Welcome", "RemoveTitle", "Details" };
const char *titleFallbacks[] = { "Manage HD Assets", "Download Sources", "Optional HD Assets", "Remove HD Assets", "Details" };

UnicodeString unicode(const std::string &value)
{
    UnicodeString result;
    result.translate(AsciiString(value.c_str()));
    return result;
}
UnicodeString tr(const char *name, const char *fallback)
{
    std::string key = std::string("GUI:HDAssets") + name;
    Bool found = FALSE;
    UnicodeString result;
    if (TheGameText) result = TheGameText->fetch(key.c_str(), &found);
    return found ? result : unicode(fallback);
}
GameWindow *control(const std::string &name)
{
    return menu ? TheWindowManager->winGetWindowFromId(menu->getFirstWindow(),
        TheNameKeyGenerator->nameToKey(AsciiString(("HDAssetsMenu.wnd:" + name).c_str()))) : NULL;
}
void label(const std::string &name, const UnicodeString &value)
{
    if (GameWindow *w = control(name)) {
        if (w->winGetText() != value) GadgetStaticTextSetText(w, value);
    }
}
void caption(const std::string &name, const UnicodeString &value)
{
    if (GameWindow *w = control(name)) {
        if (w->winGetText() != value) w->winSetText(value);
    }
}
void caption(const std::string &name, const char *key, const char *fallback)
{
    caption(name, tr(key, fallback));
}
UnicodeString packName(const PackSnapshot &pack)
{
    switch (pack.id) {
    case PackId::Textures: return tr("Textures", "HD Textures & Terrain");
    case PackId::Units: return tr("Units", "Detailed Unit Models");
    case PackId::Maps: return tr("Maps", "Detailed Map Models");
    case PackId::Skins: return tr("Skins", "Online Skins");
    }
    return unicode(pack.title);
}
void hide(const std::string &name, bool hidden)
{
    if (GameWindow *w = control(name)) w->winHide(hidden);
}
void enable(const std::string &name, bool enabled)
{
    if (GameWindow *w = control(name)) w->winEnable(enabled);
}
void refresh();
void show(Page next)
{
    if (next == PACKS) manager().inspectPacks(); // explicit Manage/Choose action only
    page = next;
    for (int i = 0; i < 5; ++i) hide(pages[i], i != page);
    hide("Panel", page == INVITATION);
    hide("InvitationPanel", page != INVITATION);
    label(page == INVITATION ? "InvitationTitle" : "Title", tr(titles[page], titleFallbacks[page]));
    lastRefresh = std::chrono::steady_clock::time_point();
    refresh();
}
void close()
{
    if (!menu) return;
    const bool ownedModal = TheWindowManager->winGetModalWindow() == menu->getFirstWindow();
    if (ownedModal) TheWindowManager->winUnsetModal(menu->getFirstWindow());
    pendingDownloads.clear();
    WindowLayout *old = menu;
    menu = NULL;
    old->destroyWindows();
    old->deleteInstance();
    GameWindow *restore = returnFocusID != NAMEKEY_INVALID ?
        TheWindowManager->winGetWindowFromId(NULL, returnFocusID) : NULL;
    returnFocusID = NAMEKEY_INVALID;
    if (ownedModal) TheWindowManager->winSetFocus(restore && !restore->winIsHidden() ? restore : TheWindowManager->winGetModalWindow());
}
void details(const std::string &error)
{
    localError = error;
    label("DetailsText", unicode(error));
    show(DETAILS);
}
const char *stateKey(PackState state)
{
    switch (state) {
    case PackState::Unchecked: return "Unchecked";
    case PackState::Missing: return "Missing";
    case PackState::Checking: return "Checking";
    case PackState::Queued: return "Queued";
    case PackState::Downloading: return "Downloading";
    case PackState::Paused: return "Paused";
    case PackState::Verifying: return "Verifying";
    case PackState::InstalledManaged: return "Installed";
    case PackState::InstalledManual: return "Manual";
    case PackState::RemovalPending: return "RemovalPending";
    case PackState::Error: return "Error";
    }
    return "Missing";
}
std::string amount(uint64_t bytes)
{
    char out[64];
    if (bytes >= 1000000000ULL) std::snprintf(out, sizeof(out), "%.2f GB", bytes / 1000000000.0);
    else std::snprintf(out, sizeof(out), "%.1f MB", bytes / 1000000.0);
    return out;
}
void refresh()
{
    if (!menu) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastRefresh < std::chrono::milliseconds(250)) return;
    lastRefresh = now;
    const bool wasBusy = view.busy;
    view = manager().snapshot(); // mutex-protected values only: never scan files on the UI thread
    if (!pendingDownloads.empty() && view.inspected && !view.busy) {
        const std::vector<PackId> requested = pendingDownloads;
        pendingDownloads.clear();
        std::string error;
        if (!manager().download(requested, error)) { details(error); return; }
        view = manager().snapshot();
    }
    // Snapshot totals come from the pinned manifest, including packs not yet installed.
    // Sum bytes before rounding; stale historical totals must not survive archive changes.
    uint64_t fullSetBytes = 0, textureBytes = 0;
    for (const PackSnapshot &pack : view.packs) {
        fullSetBytes += pack.total;
        if (pack.id == PackId::Textures) textureBytes = pack.total;
    }
    const UnicodeString fullSetSize = unicode(amount(fullSetBytes));
    const UnicodeString textureSize = unicode(amount(textureBytes));
    UnicodeString fullSetCaption, textureCaption, invitation;
    fullSetCaption.format(tr("FullSet", "Download Full Set (%ls)").str(), fullSetSize.str());
    textureCaption.format(tr("InviteTextures", "Textures (%ls)").str(), textureSize.str());
    invitation.format(tr("InvitationText", "Optional HD artwork is available.\n\nDownload Textures & Terrain (%ls), choose packs, or skip. Downloading does not enable them. Choose packs under Options > Graphics > More > HD Artwork, press Accept, then restart.\n\nFull set: %ls.").str(), textureSize.str(), fullSetSize.str());
    caption("FullSet", fullSetCaption);
    caption("InviteTextures", textureCaption);
    label("InvitationText", invitation);
    if (page == PACKS) {
        bool paused = false, restart = false;
        uint64_t done = 0, total = 0;
        for (size_t i = 0; i < view.packs.size() && i < 4; ++i) {
            const PackSnapshot &p = view.packs[i];
            const std::string n = std::to_string(i);
            label("PackName" + n, packName(p));
            label("PackSize" + n, unicode(p.displaySize));
            UnicodeString status = tr(stateKey(p.state), stateKey(p.state));
            if ((p.state == PackState::Downloading || p.state == PackState::Paused) && p.total) {
                status.concat(unicode("  " + amount(p.downloaded) + " / " + amount(p.total)));
            }
            label("PackState" + n, status);
            const bool managed = p.state == PackState::InstalledManaged;
            const bool manual = p.state == PackState::InstalledManual;
            const bool subsetRemoval = p.removableBytes > 0 && !managed && p.state != PackState::RemovalPending;
            hide("PackRemoveOwned" + n, !subsetRemoval);
            enable("PackRemoveOwned" + n, subsetRemoval && !view.busy);
            if (GameWindow *action = control("PackAction" + n)) {
                Int w, h;
                action->winGetSize(&w, &h);
                action->winSetSize(w, (Int)((subsetRemoval ? 20 : 28) * w / 126.0f + 0.5f));
            }
            caption("PackAction" + n, manual ? "OpenFolder" : managed ? "Remove" : "Download",
                manual ? "Open Folder" : managed ? "Remove" : "Download");
            enable("PackAction" + n, manual || (!view.busy &&
                (managed || p.state == PackState::Missing || p.state == PackState::Error)));
            paused |= p.state == PackState::Paused;
            restart |= p.restartRequired || p.state == PackState::RemovalPending;
            if (p.state == PackState::Downloading || p.state == PackState::Paused ||
                p.state == PackState::Queued || p.state == PackState::Verifying) {
                done += p.downloaded; total += p.total;
            }
        }
        caption("Pause", paused ? "Resume" : "Pause", paused ? "Resume" : "Pause");
        hide("Pause", !view.busy || !view.inspected);
        hide("CancelDownload", !view.busy || !view.inspected);
        hide("FullSet", view.busy);
        enable("FullSet", view.inspected && !view.busy);
        enable("SourcesButton", !view.busy);
        hide("ErrorDetails", view.error.empty() && localError.empty());
        label("Progress", view.busy ? unicode(amount(done) + " / " + amount(total)) : unicode(""));
        hide("ProgressBar", !view.busy);
        if (GameWindow *bar = control("ProgressBar"))
            GadgetProgressBarSetProgress(bar, total ? (int)(100.0 * done / total) : 0);
        label("Note", restart ? tr("RestartRequired", "Enable packs in Graphics > More, Accept, then restart. Downloads do not enable them.") :
            tr("RestartNote", "Enable packs in Graphics > More, Accept, then restart. Downloads do not enable them."));
        if (wasBusy && !view.busy && restart && view.error.empty()) {
            label("DetailsText", tr("RestartPrompt", "Downloading only installs files. To use a pack, enable it under Options > Graphics > More > HD Artwork, press Accept, then restart. Packs start disabled and remain independent of Original Graphics. Removals take effect after a restart."));
            show(DETAILS);
            label("Title", tr("RestartRequiredTitle", "HD Packs Ready"));
        }
    } else if (page == SOURCES) {
        enable("Default", false); // immutable official source; never offered as an editable row
        if (sourceOffset >= (int)view.sources.size()) sourceOffset = std::max(1, sourceOffset - 3);
        for (int row = 0; row < 3; ++row) {
            const int index = sourceOffset + row;
            bool exists = index < (int)view.sources.size();
            std::string value = exists ? view.sources[index] : "";
            if (value.size() > 49) value = value.substr(0, 46) + "...";
            label("Source" + std::to_string(row), unicode(value));
            hide("EditSource" + std::to_string(row), !exists);
            hide("RemoveSource" + std::to_string(row), !exists);
            enable("EditSource" + std::to_string(row), editSource < 0);
            enable("RemoveSource" + std::to_string(row), editSource < 0);
        }
        enable("PreviousSources", sourceOffset > 1 && editSource < 0);
        enable("NextSources", sourceOffset + 3 < (int)view.sources.size() && editSource < 0);
        hide("CancelEdit", editSource < 0);
        caption("SaveSource", editSource >= 0 ? "SaveChanges" : "AddMirror",
            editSource >= 0 ? "Save Changes" : "Add Mirror");
        label("SourceNote", localError.empty() ? tr("Fallback", "Mirrors are tried if the official server is unavailable.") : unicode(localError));
    }
}
void draw(GameWindow *window, WinInstanceData *data)
{
    refresh();
    if (nativeDraw) nativeDraw(window, data);
}
void resetEdit()
{
    editSource = -1;
    localError.clear();
    if (GameWindow *entry = control("MirrorUrl")) GadgetTextEntrySetText(entry, unicode("https://"));
}
void start(const std::vector<PackId> &packs)
{
    manager().inspectPacks();
    const HDAssets::Snapshot current = manager().snapshot();
    if (!current.inspected) {
        if (current.busy) { pendingDownloads = packs; localError.clear(); show(PACKS); }
        else details(current.error.empty() ? "HD pack inspection is unavailable." : current.error);
        return;
    }
    std::string error;
    if (!manager().download(packs, error)) details(error);
    else { localError.clear(); show(PACKS); }
}
std::string fileUri(const std::string &path)
{
    const char digits[] = "0123456789ABCDEF";
    std::string result = "file://";
    size_t start = 0;
#ifdef _WIN32
    if (path.compare(0,2,"\\\\")==0 || path.compare(0,2,"//")==0) start = 2;
    else result += '/';
#endif
    for (; start < path.size(); ++start) {
        unsigned char c = static_cast<unsigned char>(path[start]);
#ifdef _WIN32
        if (c == '\\') c = '/';
        if (c == ':') { result += ':'; continue; }
#endif
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') result += c;
        else { result += '%'; result += digits[c >> 4]; result += digits[c & 15]; }
    }
    return result;
}
} // namespace

bool HDAssetsMenuAvailable()
{
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
    // An explicit overlay replaces implicit ReforgedArt discovery. Downloading here
    // would produce packs that this launch mode deliberately never mounts.
    if (explicitOverlayByCommandLine()) return false;
    return TheGameLogic && (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()) &&
        TheGlobalData && !TheGlobalData->m_headless && !HDAssets::manager().snapshot().artDirectory.empty();
#else
    return false;
#endif
}
void HDAssetsMenuOpen(bool invitation)
{
    if (menu || !HDAssetsMenuAvailable()) return;
    GameWindow *previousFocus = TheWindowManager->winGetFocus();
    returnFocusID = previousFocus ? static_cast<NameKeyType>(previousFocus->winGetWindowId()) : NAMEKEY_INVALID;
    menu = TheWindowManager->winCreateLayout(AsciiString("Menus/HDAssetsMenu.wnd"));
    if (!menu) return;
    menu->runInit();
    show(invitation ? INVITATION : PACKS);
    menu->hide(FALSE);
    menu->bringForward();
    TheWindowManager->winSetModal(menu->getFirstWindow());
    TheWindowManager->winSetFocus(menu->getFirstWindow());
}
void HDAssetsMenuOfferInvitation(WindowLayout *layout)
{
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
    if (menu || !layout || layout->isHidden() || !TheGlobalData ||
        TheGlobalData->m_headless || !TheGlobalData->m_initialFile.isEmpty() ||
        TheGlobalData->m_autoSkirmishPlayers > 0 || TheGlobalData->m_maxGameFrames > 0 ||
        TheGlobalData->m_directorRecord || TheGlobalData->m_quickMatchOnStart ||
        !TheGlobalData->m_onlineHostGame.isEmpty() || TheGlobalData->m_optionsMenuOnStart || !TheShell || TheShell->top() != layout ||
        !TheShell->isAnimFinished() || !HDAssetsMenuAvailable()) return;
    GameWindow *options = TheWindowManager->winGetWindowFromId(NULL,
        TheNameKeyGenerator->nameToKey(AsciiString("OptionsMenu.wnd:")));
    if (options && !options->winIsHidden()) return;
    if (HDAssets::manager().invitationNeeded()) HDAssetsMenuOpen(true);
#endif
}
void HDAssetsMenuInit(WindowLayout *layout, void *)
{
    menu = layout;
    nativeDraw = menu->getFirstWindow()->winGetDrawFunc();
    menu->getFirstWindow()->winSetDrawFunc(draw);
    resetEdit();
    localError.clear();
    pendingDownloads.clear();
}
void HDAssetsMenuUpdate(WindowLayout *, void *) { refresh(); }
void HDAssetsMenuShutdown(WindowLayout *, void *) { close(); }
WindowMsgHandledType HDAssetsMenuInput(GameWindow *, UnsignedInt msg, WindowMsgData one, WindowMsgData two)
{
    if (msg == GWM_CHAR && one == KEY_ESC && BitTest(two, KEY_STATE_UP)) {
        if (page == INVITATION) { manager().dismissInvitation(); close(); }
        else if (page == SOURCES && editSource >= 0) { resetEdit(); show(SOURCES); }
        else if (page != PACKS) show(PACKS);
        else close();
        return MSG_HANDLED;
    }
    return MSG_IGNORED;
}
WindowMsgHandledType HDAssetsMenuSystem(GameWindow *, UnsignedInt msg, WindowMsgData one, WindowMsgData two)
{
    if (msg == GWM_INPUT_FOCUS) {
        if (one == TRUE) *(Bool *)two = TRUE;
        return MSG_HANDLED;
    }
    if (msg != GBM_SELECTED || !one || !menu) return MSG_IGNORED;
    GameWindow *clicked = (GameWindow *)one;
    auto selected = [clicked](const std::string &name) { return clicked == control(name); };
    if (selected("Back")) close();
    else if (selected("SourcesButton")) { sourceOffset = 1; resetEdit(); show(SOURCES); }
    else if (selected("SourcesBack")) { resetEdit(); show(PACKS); }
    else if (selected("DetailsBack")) show(PACKS);
    else if (selected("ErrorDetails")) details(view.error.empty() ? localError : view.error);
    else if (selected("FullSet")) start({PackId::Textures, PackId::Units, PackId::Maps, PackId::Skins});
    else if (selected("Pause")) {
        const bool paused = std::any_of(view.packs.begin(), view.packs.end(),
            [](const PackSnapshot &p) { return p.state == PackState::Paused; });
        if (paused) manager().resume(); else manager().pause();
    } else if (selected("CancelDownload")) { pendingDownloads.clear(); manager().cancel(); }
    else if (selected("InviteSkip")) { manager().dismissInvitation(); close(); }
    else if (selected("InviteChoose")) { manager().dismissInvitation(); show(PACKS); }
    else if (selected("InviteTextures")) { manager().dismissInvitation(); start({PackId::Textures}); }
    else if (selected("RemovalCancel")) show(PACKS);
    else if (selected("RemovalConfirm") && removePack >= 0 && removePack < (int)view.packs.size()) {
        std::string error;
        if (!manager().scheduleRemoval(view.packs[removePack].id, error)) details(error);
        else { show(PACKS); }
    } else if (selected("CancelEdit")) { resetEdit(); show(SOURCES); }
    else if (selected("PreviousSources")) { sourceOffset = std::max(1, sourceOffset - 3); show(SOURCES); }
    else if (selected("NextSources")) { sourceOffset += 3; show(SOURCES); }
    else if (selected("SaveSource")) {
        AsciiString entry;
        entry.translate(GadgetTextEntryGetText(control("MirrorUrl")));
        std::vector<std::string> sources = view.sources;
        if (editSource >= 1 && editSource < (int)sources.size()) sources[editSource] = entry.str();
        else sources.push_back(entry.str());
        std::string error;
        if (manager().setSources(sources, error)) resetEdit(); else localError = error;
        show(SOURCES);
    } else {
        for (int i = 0; i < 3; ++i) {
            const int index = sourceOffset + i;
            if (index >= (int)view.sources.size()) continue;
            if (selected("EditSource" + std::to_string(i))) {
                editSource = index;
                GadgetTextEntrySetText(control("MirrorUrl"), unicode(view.sources[index]));
                TheWindowManager->winSetFocus(control("MirrorUrl"));
                show(SOURCES);
                return MSG_HANDLED;
            }
            if (selected("RemoveSource" + std::to_string(i))) {
                auto sources = view.sources;
                sources.erase(sources.begin() + index);
                std::string error;
                if (!manager().setSources(sources, error)) localError = error;
                show(SOURCES);
                return MSG_HANDLED;
            }
        }
        for (size_t i = 0; i < view.packs.size() && i < 4; ++i) {
            const bool removeOwned = selected("PackRemoveOwned" + std::to_string(i));
            if (!removeOwned && !selected("PackAction" + std::to_string(i))) continue;
            const auto &pack = view.packs[i];
            if ((removeOwned || pack.state == PackState::InstalledManaged) && pack.removableBytes > 0) {
                removePack = (int)i;
                UnicodeString message = packName(pack);
                message.concat(unicode(" (" + amount(pack.removableBytes) + ")\n\n"));
                message.concat(tr("RemovalText", "The downloaded files will be removed at the next game restart. Manually installed files are preserved. Restart the game yourself when ready."));
                label("RemovalText", message);
                show(REMOVAL);
            } else if (pack.state == PackState::InstalledManual) {
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
                if (!SDL_OpenURL(fileUri(view.artDirectory).c_str())) details(SDL_GetError());
#endif
            } else start({pack.id});
            return MSG_HANDLED;
        }
    }
    if (menu) { lastRefresh = std::chrono::steady_clock::time_point(); refresh(); }
    return MSG_HANDLED;
}

#else
// The asset backend is Linux-only. Keep lexicon targets harmless on other platforms.
bool HDAssetsMenuAvailable() { return false; }
void HDAssetsMenuOpen(bool) {}
void HDAssetsMenuOfferInvitation(WindowLayout *) {}
void HDAssetsMenuInit(WindowLayout *, void *) {}
void HDAssetsMenuUpdate(WindowLayout *, void *) {}
void HDAssetsMenuShutdown(WindowLayout *, void *) {}
WindowMsgHandledType HDAssetsMenuInput(GameWindow *, UnsignedInt, WindowMsgData, WindowMsgData) { return MSG_IGNORED; }
WindowMsgHandledType HDAssetsMenuSystem(GameWindow *, UnsignedInt, WindowMsgData, WindowMsgData) { return MSG_IGNORED; }
#endif
