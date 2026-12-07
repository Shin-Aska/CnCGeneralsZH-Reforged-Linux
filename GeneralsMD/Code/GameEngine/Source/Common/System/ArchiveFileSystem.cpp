/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//----------------------------------------------------------------------------
//
// Project:   Generals
//
// Module:    Game Engine Common
//
// File name: ArchiveFileSystem.cpp
//
// Created:   11/26/01 TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes                                                      
//----------------------------------------------------------------------------

#include <algorithm>
#include "PreRTS.h"
#include "Common/ArchiveFile.h"
#include "Common/HDPackSelection.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/AsciiString.h"
#include "Common/file.h"
#include "Common/PerfTimer.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//----------------------------------------------------------------------------
//         Externals                                                     
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Defines                                                         
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Types                                                     
//----------------------------------------------------------------------------


//----------------------------------------------------------------------------
//         Private Data                                                     
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data                                                      
//----------------------------------------------------------------------------

ArchiveFileSystem *TheArchiveFileSystem = NULL;


//----------------------------------------------------------------------------
//         Private Prototypes                                               
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions                                               
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Functions                                                
//----------------------------------------------------------------------------

//------------------------------------------------------
// ArchivedFileInfo
//------------------------------------------------------
ArchiveFileSystem::ArchiveFileSystem() : m_hdPortraitArchive(NULL), m_hdPackSelection(HDPacks::None)
{
}

ArchiveFileSystem::~ArchiveFileSystem() 
{
	ArchiveFileMap::iterator iter = m_archiveFileMap.begin();
	while (iter != m_archiveFileMap.end()) {
		ArchiveFile *file = iter->second;
		if (file != NULL) {
			delete file;
			file = NULL;
		}
		iter++;
	}
}

static const char *archiveBaseName(const AsciiString &path)
{
	const char *name = path.str();
	for (const char *c = name; *c; ++c) {
		if (*c == '\\' || *c == '/') {
			name = c + 1;
		}
	}
	return name;
}

static Int reforgedMountRank(const AsciiString &path)
{
	static const char *const baseArt[] = { "ReforgedTextures.big", "ReforgedNormals.big", "ReforgedTerrain.big" };
	const char *name = archiveBaseName(path);
	for (Int i = 0; i < (Int)(sizeof(baseArt) / sizeof(baseArt[0])); ++i) {
		if (strcasecmp(name, baseArt[i]) == 0) {
			return i;
		}
	}
	return (Int)(sizeof(baseArt) / sizeof(baseArt[0]));
}

Bool ArchiveFileSystem::reforgedMountsBefore(const AsciiString& a, const AsciiString& b)
{
	const Int ra = reforgedMountRank(a), rb = reforgedMountRank(b);
	if (ra != rb) {
		return ra < rb;
	}
	const Int byName = strcasecmp(archiveBaseName(a), archiveBaseName(b));
	if (byName != 0) {
		return byName < 0;
	}
	return strcmp(a.str(), b.str()) < 0;	// the same name in two folders: still one fixed order
}

Bool ArchiveFileSystem::isReforgedBaseArt(const AsciiString& path)
{
	return reforgedMountRank(path) < reforgedMountRank(AsciiString::TheEmptyString);
}

Bool ArchiveFileSystem::reforgedArchiveWanted(const AsciiString& path, unsigned selectedPacks)
{
	return (HDPacks::archivePack(path.str()) & selectedPacks) != 0;
}

Bool ArchiveFileSystem::isForkArchive(const AsciiString& path)
{
	return HDPacks::archivePack(path.str()) != HDPacks::None;
}

Bool ArchiveFileSystem::isArchiveAllowed(const AsciiString& path) const
{
	return HDPacks::archiveAllowed(path.str(), m_hdPackSelection);
}

namespace {
const char *const HD_PORTRAIT_PREFIX = "__modernized_portrait__";

const char *portraitLeaf(const char *path)
{
	const char *leaf = path;
	for (const char *p = path; p && *p; ++p)
		if (*p == '/' || *p == '\\') leaf = p + 1;
	return leaf;
}

AsciiString portraitArchiveMember(const char *path)
{
	if (!ArchiveFileSystem::isHDPortraitFile(path)) return AsciiString::TheEmptyString;
	const char *name = portraitLeaf(path) + strlen(HD_PORTRAIT_PREFIX);
	const size_t length = strlen(name);
	if (length <= 4 || length >= 132 || strcasecmp(name + length - 4, ".tga") != 0)
		return AsciiString::TheEmptyString; // a private .dds probe never falls through to loose files
	for (size_t i = 0; i < length - 4; ++i) {
		const unsigned char c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			(c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return AsciiString::TheEmptyString;
	}
	if (strstr(name, "..")) return AsciiString::TheEmptyString;
	AsciiString member;
	member.format("Art\\Textures\\HDPortrait_%s", name);
	return member;
}
}

Bool ArchiveFileSystem::isHDPortraitArchive(const AsciiString& filename)
{
	return strcasecmp(portraitLeaf(filename.str()), "modernizedimageportraits.big") == 0;
}

Bool ArchiveFileSystem::isHDPortraitFile(const char *filename)
{
	return filename && strncasecmp(portraitLeaf(filename), HD_PORTRAIT_PREFIX, strlen(HD_PORTRAIT_PREFIX)) == 0;
}

void ArchiveFileSystem::mountHDPortraitArchive(ArchiveFile *archive, const AsciiString& filename)
{
	if (!archive || m_hdPortraitArchive || !isHDPortraitArchive(filename)) return;
	m_hdPortraitArchive = archive;
	m_archiveFileMap[filename] = archive; // lifetime only: never load its members into the ordinary tree
}

File *ArchiveFileSystem::openHDPortraitFile(const char *filename)
{
	const AsciiString member = portraitArchiveMember(filename);
	return m_hdPortraitArchive && member.isNotEmpty()
		? m_hdPortraitArchive->openFile(member.str(), File::READ | File::BINARY) : NULL;
}

Bool ArchiveFileSystem::getHDPortraitFileInfo(const char *filename, FileInfo *info) const
{
	const AsciiString member = portraitArchiveMember(filename);
	return info && m_hdPortraitArchive && member.isNotEmpty() && m_hdPortraitArchive->getFileInfo(member, info);
}

void ArchiveFileSystem::mountOverRetail(ArchiveFile *archiveFile, const AsciiString& archiveFilename)
{
	if (!isArchiveAllowed(archiveFilename)) return;
	loadIntoDirectoryTree(archiveFile, archiveFilename, TRUE);
	m_archiveFileMap[archiveFilename] = archiveFile;
}

AsciiString ArchiveFileSystem::getRetailArchiveFilenameForFile(const AsciiString& filename) const
{
	AsciiString model = filename;
	model.toLower();
	ArchivedFileLocationMap::const_iterator it = m_retailModels.find(model);
	return it != m_retailModels.end() ? it->second : getArchiveFilenameForFile(filename);
}

File * ArchiveFileSystem::openRetailFile(const AsciiString& filename)
{
	const AsciiString archiveFilename = getRetailArchiveFilenameForFile(filename);
	ArchiveFileMap::iterator it = m_archiveFileMap.find(archiveFilename);
	return it != m_archiveFileMap.end() ? it->second->openFile(filename.str(), File::READ) : NULL;
}

/// The name of a .tga or .dds asked for in a folder named Textures, lower case and without its
/// extension; empty for anything else.  The W3D loader tries a .dds before the .tga a model names,
/// so the extension cannot tell one texture from another.
static std::string textureStem(const char *filename)
{
	const char *leaf = filename, *parent = NULL;
	for (const char *c = filename; *c; ++c) {
		if (*c == '\\' || *c == '/') {
			parent = leaf;
			leaf = c + 1;
		}
	}
	const char *dot = strrchr(leaf, '.');
	if (parent == NULL || dot == NULL || leaf - parent != 9 || strncasecmp(parent, "textures", 8) != 0
		|| (strcasecmp(dot, ".tga") != 0 && strcasecmp(dot, ".dds") != 0)) {
		return std::string();
	}
	std::string stem(leaf, dot);
	for (size_t i = 0; i < stem.size(); ++i) {
		stem[i] = (char)tolower((unsigned char)stem[i]);
	}
	return stem;
}

Bool ArchiveFileSystem::isRetailTexture(const Char *filename) const
{
	if (m_retailTextures.empty()) {
		return FALSE;
	}
	const std::string stem = textureStem(filename);
	return !stem.empty() && m_retailTextures.count(stem) != 0;
}

void ArchiveFileSystem::keepRetailTextures()
{
	static const char ART_TEXTURES[] = "art\\textures\\";
	static const char *const holders[] = { "Textures.big", "TexturesZH.big", "Patch.big", "PatchZH.big" };

	// What EA ships, path by path: Art\Textures from its texture and patch archives, Data\<language>\
	// Art\Textures from <language>.big and <language>ZH.big for a language EA shipped (so W3DEnglishZH.big
	// is no language archive).  A Zero Hour archive counts beside the exe, a base game one in the base
	// game's folder, or beside the exe when the base game was found there (m_baseGameDirectory empty): a
	// stray English.big beside a Steam install's exe is nobody's.  Where two hold a path, a Zero Hour
	// archive over a base game one and then the first by name, the order the plain mount gives them.
	// ponytail: archive names and folders, not contents, say what is EA's; an edited TexturesZH.big, or a
	// stray in a folder that holds the base game beside the exe, passes as retail.
	std::map<std::string, AsciiString> shipped;
	for (Int zeroHour = 1; zeroHour >= 0; --zeroHour) {
		for (ArchiveFileMap::const_iterator it = m_archiveFileMap.begin(); it != m_archiveFileMap.end(); ++it) {
			const char *name = archiveBaseName(it->first);
			const size_t length = strlen(name);
			const Bool zh = length >= 6 && strcasecmp(name + length - 6, "ZH.big") == 0;
			if (zh != (zeroHour != 0) || length < 4 || strcasecmp(name + length - 4, ".big") != 0) {
				continue;
			}
			const Bool besideExe = name == it->first.str();
			const Bool inBaseGame = !m_baseGameDirectory.isEmpty()
				&& strncasecmp(it->first.str(), m_baseGameDirectory.str(), m_baseGameDirectory.getLength()) == 0;
			if ((zh || m_baseGameDirectory.isEmpty()) ? !besideExe : !inBaseGame) {
				continue;
			}
			AsciiString directory = ART_TEXTURES;
			Bool holder = FALSE;
			for (Int i = 0; i < (Int)(sizeof(holders) / sizeof(holders[0])); ++i) {
				holder = holder || strcasecmp(name, holders[i]) == 0;
			}
			if (!holder) {
				const std::string language(name, length - (zh ? 6 : 4));
				if (!FileSystem::isRetailLanguage(language.c_str())) {
					continue;
				}
				directory.format("data\\%s\\%s", language.c_str(), ART_TEXTURES);
			}
			FilenameList files;
			it->second->getFileListInDirectory(AsciiString(""), directory, AsciiString("*"), files, FALSE);
			for (FilenameListIter f = files.begin(); f != files.end(); ++f) {
				AsciiString path = *f;
				path.toLower();
				shipped.insert(std::make_pair(std::string(path.str()), it->first));
			}
		}
	}
	m_retailTextures.clear();
	for (std::map<std::string, AsciiString>::const_iterator it = shipped.begin(); it != shipped.end(); ++it) {
		m_retailTextures.insert(textureStem(it->first.c_str()));
	}
	m_retailTextures.erase(std::string());

	// Every texture folder in the tree: Art\Textures and each Data\<x>\Art\Textures.
	std::vector< std::pair<std::string, ArchivedDirectoryInfo *> > folders;
	ArchivedDirectoryInfoMap::iterator art = m_rootDirectory.m_directories.find("art");
	if (art != m_rootDirectory.m_directories.end()) {
		ArchivedDirectoryInfoMap::iterator textures = art->second.m_directories.find("textures");
		if (textures != art->second.m_directories.end()) {
			folders.push_back(std::make_pair(std::string(ART_TEXTURES), &textures->second));
		}
	}
	ArchivedDirectoryInfoMap::iterator data = m_rootDirectory.m_directories.find("data");
	if (data != m_rootDirectory.m_directories.end()) {
		for (ArchivedDirectoryInfoMap::iterator x = data->second.m_directories.begin(); x != data->second.m_directories.end(); ++x) {
			ArchivedDirectoryInfoMap::iterator xart = x->second.m_directories.find("art");
			if (xart == x->second.m_directories.end()) {
				continue;
			}
			ArchivedDirectoryInfoMap::iterator textures = xart->second.m_directories.find("textures");
			if (textures != xart->second.m_directories.end()) {
				folders.push_back(std::make_pair("data\\" + std::string(x->first.str()) + "\\" + ART_TEXTURES, &textures->second));
			}
		}
	}

	for (size_t i = 0; i < folders.size(); ++i) {
		ArchivedFileLocationMap &files = folders[i].second->m_files;
		for (ArchivedFileLocationMap::iterator it = files.begin(); it != files.end(); ) {
			const std::string path = folders[i].first + it->first.str();
			std::map<std::string, AsciiString>::const_iterator own = shipped.find(path);
			if (own != shipped.end()) {
				if (own->second != it->second) {
					DEBUG_LOG(("ArchiveFileSystem::keepRetailTextures - %s from %s, not %s\n", path.c_str(), own->second.str(), it->second.str()));
					it->second = own->second;
				}
				++it;
			} else if (m_retailTextures.count(textureStem(path.c_str())) != 0) {
				DEBUG_LOG(("ArchiveFileSystem::keepRetailTextures - %s in %s dropped, a retail texture's name\n", path.c_str(), it->second.str()));
				files.erase(it++);
			} else {
				++it;
			}
		}
	}
	DEBUG_LOG(("ArchiveFileSystem::keepRetailTextures - %d retail texture names\n", (Int)m_retailTextures.size()));
}

void ArchiveFileSystem::loadIntoDirectoryTree(const ArchiveFile *archiveFile, const AsciiString& archiveFilename, Bool overwrite)
{
	if (isHDPortraitArchive(archiveFilename)) return; // only the explicit private mount may expose portraits
	if (!isArchiveAllowed(archiveFilename)) return;
	const Bool artOnly = isForkArchive(archiveFilename);

	FilenameList filenameList;

	archiveFile->getFileListInDirectory(AsciiString(""), AsciiString(""), AsciiString("*"), filenameList, TRUE);

	FilenameListIter it = filenameList.begin();

	while (it != filenameList.end()) {
		// add this filename to the directory tree.
		AsciiString path = *it;
		path.toLower();
		if (artOnly) {
			// Optional artwork must never supply gameplay INIs, scripts, maps or layouts. Language
			// archives may carry Data/<language>/Art as well as the ordinary Art root.
			std::string member(path.str());
			std::replace(member.begin(), member.end(), '\\', '/');
			Bool artRoot = member.compare(0, 4, "art/") == 0;
			if (member.compare(0, 5, "data/") == 0) {
				const size_t languageEnd = member.find('/', 5);
				artRoot = languageEnd != std::string::npos && languageEnd > 5
					&& member.compare(languageEnd + 1, 4, "art/") == 0;
			}
			const size_t dot = member.rfind('.');
			const std::string extension = dot == std::string::npos ? "" : member.substr(dot);
			if (!artRoot || member.find("/../") != std::string::npos || member.find("/./") != std::string::npos
				|| (extension != ".w3d" && extension != ".dds" && extension != ".tga" && extension != ".bmp" && extension != ".png")) {
				++it;
				continue;
			}
		}
		AsciiString token;
		AsciiString debugpath;

		ArchivedDirectoryInfo *dirInfo = &m_rootDirectory;

		Bool infoInPath;
		infoInPath = path.nextToken(&token, "\\/");

		while (infoInPath && (!token.find('.') || path.find('.'))) {
			ArchivedDirectoryInfoMap::iterator tempiter = dirInfo->m_directories.find(token);
			if (tempiter == dirInfo->m_directories.end()) 
			{
				dirInfo->m_directories[token].clear();
				dirInfo->m_directories[token].m_directoryName = token;
			}

			dirInfo = &(dirInfo->m_directories[token]);
			debugpath.concat(token);
			debugpath.concat('\\');
			infoInPath = path.nextToken(&token, "\\/");
		}

		// token is the filename, and dirInfo is the directory that this file is in.
		if (dirInfo->m_files.find(token) == dirInfo->m_files.end() || overwrite) {
			// Shared with direct archive mounts: CRCs always resolve the retail model,
			// even when a selected pack arrived outside the normal ordered startup pass.
			if (artOnly) {
				AsciiString model = debugpath;
				model.concat(token);
				if (model.endsWith(".w3d") && m_retailModels.find(model) == m_retailModels.end())
					m_retailModels[model] = getArchiveFilenameForFile(model);
			}
			AsciiString path2;
			path2 = debugpath;
			path2.concat(token);
//			DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s\n", path2.str(), archiveFilename.str()));
			dirInfo->m_files[token] = archiveFilename;
		}

		it++;
	}
}

Bool ArchiveFileSystem::doesFileExist(const Char *filename) const
{
	if (isHDPortraitFile(filename)) {
		FileInfo info;
		return getHDPortraitFileInfo(filename, &info);
	}
	AsciiString path = filename;
	path.toLower();
	AsciiString token;

	const ArchivedDirectoryInfo *dirInfo = &m_rootDirectory;

	path.nextToken(&token, "\\/");

	while (!token.find('.') || path.find('.'))
	{
		ArchivedDirectoryInfoMap::const_iterator tempiter = dirInfo->m_directories.find(token);
		if (tempiter != dirInfo->m_directories.end()) 
		{
			dirInfo = &tempiter->second;
			path.nextToken(&token, "\\/");
		}
		else
		{
			// the directory doesn't exist, so return false
			return FALSE;
		}
	}

	// token is the filename, and dirInfo is the directory that this file is in.
	if (dirInfo->m_files.find(token) == dirInfo->m_files.end()) {
		return FALSE;
	}
	return TRUE;
}

File * ArchiveFileSystem::openFile(const Char *filename, Int access /* = 0 */)
{
	if (isHDPortraitFile(filename))
		return (access & (File::WRITE | File::CREATE)) ? NULL : openHDPortraitFile(filename);
	AsciiString archiveFilename;
	archiveFilename = getArchiveFilenameForFile(AsciiString(filename));

	if (archiveFilename.getLength() == 0) {
		return NULL;
	}

	return m_archiveFileMap[archiveFilename]->openFile(filename, access);
}

Bool ArchiveFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo) const
{
	if (isHDPortraitFile(filename.str())) return getHDPortraitFileInfo(filename.str(), fileInfo);
	if (fileInfo == NULL) {
		return FALSE;
	}

	if (filename.getLength() <= 0) {
		return FALSE;
	}

	AsciiString archiveFilename = getArchiveFilenameForFile(filename);
	ArchiveFileMap::const_iterator it = m_archiveFileMap.find(archiveFilename);
	if (it != m_archiveFileMap.end())
	{
		return it->second->getFileInfo(filename, fileInfo);
	}
	else
	{
		return FALSE;
	}
}

// Where two archives hold the same file, loadIntoDirectoryTree keeps whichever was loaded first.
// That is the right rule for content, but Zero Hour ships downscaled copies of a number of the base
// game's textures in TexturesZH.big, and those win over the full-size originals in the base game's
// Textures.big purely because of load order.  For the named pair of archives, and only inside the
// named directory, keep whichever copy is actually the larger file.
void ArchiveFileSystem::prioritizeLargerFiles(const AsciiString& directory, const char *inferiorArchive, const char *superiorArchive)
{
	// walk down to the directory
	AsciiString path = directory;
	path.toLower();
	AsciiString token;

	ArchivedDirectoryInfo *dirInfo = &m_rootDirectory;
	while (path.nextToken(&token, "\\/"))
	{
		ArchivedDirectoryInfoMap::iterator dirIt = dirInfo->m_directories.find(token);
		if (dirIt == dirInfo->m_directories.end())
			return;

		dirInfo = &dirIt->second;
	}

	// find the archive that holds the bigger copies
	ArchiveFile *superior = NULL;
	AsciiString superiorName;
	for (ArchiveFileMap::iterator archiveIt = m_archiveFileMap.begin(); archiveIt != m_archiveFileMap.end(); ++archiveIt)
	{
		if (archiveIt->first.endsWithNoCase(superiorArchive))
		{
			superior = archiveIt->second;
			superiorName = archiveIt->first;
			break;
		}
	}

	if (superior == NULL)
		return;

	for (ArchivedFileLocationMap::iterator fileIt = dirInfo->m_files.begin(); fileIt != dirInfo->m_files.end(); ++fileIt)
	{
		if (!fileIt->second.endsWithNoCase(inferiorArchive))
			continue;

		ArchiveFileMap::iterator inferiorIt = m_archiveFileMap.find(fileIt->second);
		if (inferiorIt == m_archiveFileMap.end())
			continue;

		AsciiString filePath = directory;
		filePath.concat(fileIt->first);

		FileInfo inferiorInfo, superiorInfo;
		if (!inferiorIt->second->getFileInfo(filePath, &inferiorInfo))
			continue;
		if (!superior->getFileInfo(filePath, &superiorInfo))
			continue;

		if (superiorInfo.sizeLow > inferiorInfo.sizeLow)
		{
			DEBUG_LOG(("ArchiveFileSystem::prioritizeLargerFiles - %s (%d bytes) from %s wins over the %d byte copy in %s\n",
								 filePath.str(), superiorInfo.sizeLow, superiorName.str(), inferiorInfo.sizeLow, fileIt->second.str()));
			fileIt->second = superiorName;
		}
	}
}

AsciiString ArchiveFileSystem::getArchiveFilenameForFile(const AsciiString& filename) const
{
	AsciiString path;
	path = filename;
	path.toLower();
	AsciiString token;
	AsciiString debugpath;

	const ArchivedDirectoryInfo *dirInfo = &m_rootDirectory;

	path.nextToken(&token, "\\/");

	while (!token.find('.') || path.find('.')) {

		ArchivedDirectoryInfoMap::const_iterator it = dirInfo->m_directories.find(token);
		if (it != dirInfo->m_directories.end())
		{
			dirInfo = &it->second;
		}
		else
		{
			// the directory doesn't exist, so return NULL

			// dump the directories;
			//DEBUG_LOG(("directory %s not found in %s in archive file system\n", token.str(), debugpath.str()));
			//DEBUG_LOG(("directories in %s in archive file system are:\n", debugpath.str()));
			//ArchivedDirectoryInfoMap::const_iterator it = dirInfo->m_directories.begin();
			//while (it != dirInfo->m_directories.end()) {
			//	DEBUG_LOG(("\t%s\n", it->second.m_directoryName.str()));
			//	it++;
			//}
			//DEBUG_LOG(("end of directory list.\n"));
			return AsciiString::TheEmptyString;
		}

		debugpath.concat(token);
		debugpath.concat('\\');

		path.nextToken(&token, "\\/");
	}

	ArchivedFileLocationMap::const_iterator it = dirInfo->m_files.find(token);
	if (it != dirInfo->m_files.end())
	{
		return it->second;
	}
	else
	{
		return AsciiString::TheEmptyString;
	}

}

void ArchiveFileSystem::getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	ArchiveFileMap::const_iterator it = m_archiveFileMap.begin();
	while (it != m_archiveFileMap.end()) {
		if (isHDPortraitArchive(it->first)) { ++it; continue; }
		if (!isArchiveAllowed(it->first)) { ++it; continue; }
		if (!isForkArchive(it->first)) {
			it->second->getFileListInDirectory(currentDirectory, originalDirectory, searchName, filenameList, searchSubdirectories);
		} else {
			// The raw archive also lists members rejected at mount time. Enumerate only names
			// with a mounted provider, just as openFile/getFileInfo/doesFileExist do. A normal
			// archive may legitimately provide a name rejected from this art archive.
			FilenameList candidates;
			it->second->getFileListInDirectory(currentDirectory, originalDirectory, searchName, candidates, searchSubdirectories);
			for (FilenameListIter file = candidates.begin(); file != candidates.end(); ++file) {
				if (getArchiveFilenameForFile(*file).getLength() > 0)
					filenameList.insert(*file);
			}
		}
		it++;
	}
}

// The original menu shares texture names with Zero Hour. Give it private cache keys, then read
// precisely the owner's base archive; neither loose overlays nor HD packs can replace those bytes.
Bool ArchiveFileSystem::isOriginalMenuFile(const char *filename)
{
	if (!filename || !strstr(filename, "__")) return FALSE; // ordinary file reads allocate nothing here
	AsciiString lower(filename);
	lower.toLower();
	std::string path(lower.str());
	std::replace(path.begin(), path.end(), '\\', '/');
	const std::string marker("__generals_menu__");
	const size_t at = path.find(marker);
	if (at == std::string::npos || path.find("..") != std::string::npos) return FALSE;
	const std::string leaf = path.substr(at + marker.size());
	if (at == 0 && leaf.compare(0, strlen("data/ini/mappedimages/"), "data/ini/mappedimages/") == 0)
		return leaf.size() > 4 && leaf.substr(leaf.size() - 4) == ".ini";
	if (leaf.find('/') != std::string::npos || leaf.size() < 5 ||
		(leaf.substr(leaf.size() - 4) != ".tga" && leaf.substr(leaf.size() - 4) != ".dds")) return FALSE;
	if (at == 0 || path.substr(0, at) == "art/textures/") return TRUE;
	if (path.compare(0, 5, "data/") == 0)
	{
		const size_t slash = path.find('/', 5);
		if (slash != std::string::npos && FileSystem::isRetailLanguage(path.substr(5, slash-5).c_str()))
			return path.substr(slash+1, at-slash-1) == "art/textures/";
	}
	return FALSE;
}

namespace {
// Reads and metadata probes share the exact selected-install/fallback archive ordering.
template <typename Result, typename Probe>
Result baseGameMember(const ArchiveFileSystem &fs, const char *archiveName, Probe probe)
{
	AsciiString wanted = fs.m_baseGameDirectory;
	wanted.concat(archiveName);
	wanted.toLower();
	std::string expected(wanted.str());
	std::replace(expected.begin(), expected.end(), '\\', '/');
	// Prefer the installation the loader selected, then an already-mounted exact base basename.
	// The latter covers supported merged/split roots; WindowZH/INIZH/TexturesZH never match.
	for (Int pass = 0; pass < 2; ++pass)
		for (ArchiveFileMap::const_iterator it = fs.getArchiveFileMap().begin(); it != fs.getArchiveFileMap().end(); ++it)
		{
			AsciiString lower = it->first;
			lower.toLower();
			std::string path(lower.str());
			std::replace(path.begin(), path.end(), '\\', '/');
			const size_t slash = path.rfind('/');
			const std::string basename = path.substr(slash == std::string::npos ? 0 : slash + 1);
			if ((pass == 0 && path == expected) || (pass == 1 && strcasecmp(basename.c_str(), archiveName) == 0))
			{
				Result result = probe(*it->second);
				if (result) return result;
			}
		}
	return Result();
}
} // namespace

File *ArchiveFileSystem::openBaseGameFile(const AsciiString& filename, const char *archiveName)
{
	return baseGameMember<File *>(*this, archiveName, [&](ArchiveFile &archive) {
		return archive.openFile(filename.str(), File::READ | File::BINARY);
	});
}

Bool ArchiveFileSystem::baseGameFileExists(const AsciiString& filename, const char *archiveName) const
{
	return baseGameMember<Bool>(*this, archiveName, [&](ArchiveFile &archive) {
		FileInfo info;
		return archive.getFileInfo(filename, &info);
	});
}

File *ArchiveFileSystem::openOriginalMenuFile(const char *filename)
{
	if (!isOriginalMenuFile(filename)) return NULL;
	AsciiString lower(filename);
	lower.toLower();
	std::string path(lower.str());
	std::replace(path.begin(), path.end(), '\\', '/');
	const size_t marker = path.find("__generals_menu__");
	path.erase(marker, strlen("__generals_menu__"));
	const char *archive = path.compare(0, 9, "data/ini/") == 0 ? "INI.big" : "Textures.big";
	return openBaseGameFile(AsciiString(path.c_str()), archive);
}
