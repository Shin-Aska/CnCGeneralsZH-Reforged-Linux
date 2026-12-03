#ifndef INCLUDED_HD_PACK_SELECTION_H
#define INCLUDED_HD_PACK_SELECTION_H

#include "Platform/MSVCCompat.h"
#include <cstring>

// Optional art is an explicit, independent four-pack choice. Keep this classifier usable
// before GlobalData and the filesystem exist, including the POSIX startup overlay path.
namespace HDPacks {
enum Mask { None = 0, Textures = 1, Units = 2, Maps = 4, Skins = 8, All = 15 };
inline const char *baseName(const char *path)
{
    const char *name = path;
    for (const char *c = path; *c; ++c) if (*c == '/' || *c == '\\') name = c + 1;
    return name;
}
inline unsigned archivePack(const char *path)
{
    struct Entry { const char *name; unsigned pack; };
    static const Entry entries[] = {
        {"ReforgedTextures.big", Textures}, {"ReforgedTerrain.big", Textures},
        {"ReforgedUSA.big", Units}, {"ReforgedChina.big", Units}, {"ReforgedGLA.big", Units},
        {"ReforgedNeutralA.big", Maps}, {"ReforgedNeutralB.big", Maps}, {"ReforgedNeutralC.big", Maps},
        {"ReforgedNeutralD.big", Maps}, {"ReforgedNeutralE.big", Maps}, {"ReforgedNeutralF.big", Maps},
        {"ReforgedNeutralG.big", Maps}, {"ReforgedSkins.big", Skins}
    };
    const char *name = baseName(path);
    for (const Entry &entry : entries) if (::strcasecmp(name, entry.name) == 0) return entry.pack;
    return None;
}
inline bool isArtArchive(const char *path)
{
    const char *name = baseName(path);
    const size_t length = ::strlen(name);
    return length >= 12 && ::strncasecmp(name, "Reforged", 8) == 0 && ::strcasecmp(name + length - 4, ".big") == 0;
}
inline bool archiveAllowed(const char *path, unsigned selected)
{
    return !isArtArchive(path) || (archivePack(path) & selected) != 0;
}
}
#endif
