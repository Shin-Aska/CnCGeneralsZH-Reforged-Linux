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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////// Win32LocalFileSystem.cpp /////////////////////////
// Bryan Cleveland, August 2002
////////////////////////////////////////////////////////////

#include <windows.h>
#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/PerfTimer.h"
#include "Win32Device/Common/Win32LocalFileSystem.h"
#include "Win32Device/Common/Win32LocalFile.h"
#include <io.h>
#include "winsteam.h"

Win32LocalFileSystem::Win32LocalFileSystem() : LocalFileSystem() 
{
}

Win32LocalFileSystem::~Win32LocalFileSystem() {
}

//DECLARE_PERF_TIMER(Win32LocalFileSystem_openFile)
File * Win32LocalFileSystem::openFile(const Char *filename, Int access /* = 0 */) 
{
	//USE_PERF_TIMER(Win32LocalFileSystem_openFile)
	Win32LocalFile *file = newInstance( Win32LocalFile );	

	// sanity check
	if (strlen(filename) <= 0) {
		return NULL;
	}

	if (access & File::WRITE) {
		// if opening the file for writing, we need to make sure the directory is there
		// before we try to create the file.
		AsciiString string;
		string = filename;
		AsciiString token;
		AsciiString dirName;
		string.nextToken(&token, "\\/");
		dirName = token;
		while ((token.find('.') == NULL) || (string.find('.') != NULL)) {
			createDirectory(dirName);
			string.nextToken(&token, "\\/");
			dirName.concat('\\');
			dirName.concat(token);
		}
	}

	const bool reading = !(access & (File::WRITE | File::CREATE | File::TRUNCATE | File::APPEND));
	const std::string path = reading ? WinSteam::readPath(filename) : filename;
	if (file->open(path.c_str(), access) == FALSE) {
		file->close();
		file->deleteInstance();
		file = NULL;
	} else {
		file->deleteOnClose();
	}

// this will also need to play nice with the STREAMING type that I added, if we ever enable this

// srj sez: this speeds up INI loading, but makes BIG files unusable. 
// don't enable it without further tweaking.
//
// unless you like running really slowly.
//	if (!(access&File::WRITE)) {
//		// Return a ramfile.
//		RAMFile *ramFile = newInstance( RAMFile );
//		if (ramFile->open(file)) {
//			file->close(); // is deleteonclose, so should delete.
//			ramFile->deleteOnClose();
//			return ramFile;
//		}	else {
//			ramFile->close();
//			ramFile->deleteInstance();
//		}
//	}

	return file;
}

void Win32LocalFileSystem::update() 
{
}

void Win32LocalFileSystem::init() 
{
}

void Win32LocalFileSystem::reset() 
{
}

//DECLARE_PERF_TIMER(Win32LocalFileSystem_doesFileExist)
Bool Win32LocalFileSystem::doesFileExist(const Char *filename) const
{
	//USE_PERF_TIMER(Win32LocalFileSystem_doesFileExist)
	if (access(WinSteam::readPath(filename).c_str(), 0) == 0) {
		return TRUE;
	}
	return FALSE;
}

static void listFiles(const AsciiString& root, const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList & filenameList, Bool searchSubdirectories)
{
	HANDLE fileHandle = NULL;
	WIN32_FIND_DATA findData;

	AsciiString asciisearch = root;
	asciisearch.concat(originalDirectory);
	asciisearch.concat(currentDirectory);
	asciisearch.concat(searchName);

	Bool done = FALSE;

	fileHandle = FindFirstFile(asciisearch.str(), &findData);
	done = (fileHandle == INVALID_HANDLE_VALUE);

	while (!done)	{
		if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
				(strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))) {
			// if we haven't already, add this filename to the list.
				// a stl set should only allow one copy of each filename
				AsciiString newFilename;
				newFilename = originalDirectory;
				newFilename.concat(currentDirectory);
				newFilename.concat(findData.cFileName);
				if (filenameList.find(newFilename) == filenameList.end()) {
					filenameList.insert(newFilename);
				}
		}

		done = (FindNextFile(fileHandle, &findData) == 0);
	}
	FindClose(fileHandle);

	if (searchSubdirectories) {
		AsciiString subdirsearch;
		subdirsearch = root;
		subdirsearch.concat(originalDirectory);
		subdirsearch.concat(currentDirectory);
		subdirsearch.concat("*.");
		fileHandle = FindFirstFile(subdirsearch.str(), &findData);
		done = fileHandle == INVALID_HANDLE_VALUE;

		while (!done) {
			if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
					(strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))) {

					AsciiString tempsearchstr;
					tempsearchstr.concat(currentDirectory);
					tempsearchstr.concat(findData.cFileName);
					tempsearchstr.concat('\\');
					
					// recursively add files in subdirectories if required.
					listFiles(root, tempsearchstr, originalDirectory, searchName, filenameList, searchSubdirectories);
			}

			done = (FindNextFile(fileHandle, &findData) == 0);
		}

		FindClose(fileHandle);
	}

}

void Win32LocalFileSystem::getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList &files, Bool recursive) const
{
	listFiles("", currentDirectory, originalDirectory, searchName, files, recursive);
	AsciiString dir = originalDirectory;
	dir.concat(currentDirectory);
	const std::string &root = WinSteam::zeroHourRoot();
	// Return logical names on both passes so the package wins duplicates and archive names
	// used by the renderer, streaming reader and checksum code stay independent of the install.
	if (!root.empty() && (WinSteam::assetDirectory(dir.str()) ||
		(dir.isEmpty() && searchName.endsWithNoCase(".big"))))
		listFiles(root.c_str(), currentDirectory, originalDirectory, searchName, files, recursive);
}

Bool Win32LocalFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo) const 
{
	WIN32_FIND_DATA findData;
	HANDLE findHandle = NULL;
	findHandle = FindFirstFile(WinSteam::readPath(filename.str()).c_str(), &findData);

	if (findHandle == INVALID_HANDLE_VALUE) {
		return FALSE;
	}

	fileInfo->timestampHigh = findData.ftLastWriteTime.dwHighDateTime;
	fileInfo->timestampLow = findData.ftLastWriteTime.dwLowDateTime;
	fileInfo->sizeHigh = findData.nFileSizeHigh;
	fileInfo->sizeLow = findData.nFileSizeLow;

	FindClose(findHandle);

	return TRUE;
}

Bool Win32LocalFileSystem::createDirectory(AsciiString directory) 
{
	if ((directory.getLength() > 0) && (directory.getLength() < _MAX_DIR)) {
		return (CreateDirectory(directory.str(), NULL) != 0);
	}
	return FALSE;
}

// The calls engine code made directly until C1 (decision D3), made here exactly as the sites made
// them.  Nothing runs between a call and the return, so GetLastError still holds its reason for the
// callers that show it.

Bool Win32LocalFileSystem::copyFile(const Char *from, const Char *to, Bool failIfExists)
{
	return CopyFileA(from, to, failIfExists) != 0;
}

Bool Win32LocalFileSystem::deleteFile(const Char *path)
{
	return DeleteFileA(path) != 0;
}

Bool Win32LocalFileSystem::moveFileReplacing(const Char *from, const Char *to)
{
	return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
}

// FindFirstFile on directory\searchName, where the sites changed into the directory and searched
// searchName: the same entries in the same order, and the current directory is left alone.
void Win32LocalFileSystem::getFilesInDirectory(const AsciiString& directory, const AsciiString& searchName, std::vector<AsciiString> &names) const
{
	AsciiString search = directory;
	if (!search.isEmpty() && !search.endsWith("\\") && !search.endsWith("/")) {
		search.concat('\\');
	}
	search.concat(searchName);

	WIN32_FIND_DATAA item;
	HANDLE handle = FindFirstFileA(search.str(), &item);
	if (handle == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
			names.push_back(AsciiString(item.cFileName));
		}
	} while (FindNextFileA(handle, &item) != 0);
	FindClose(handle);
}

AsciiString Win32LocalFileSystem::getCurrentDirectory() const
{
	Char directory[_MAX_PATH];
	GetCurrentDirectoryA(_MAX_PATH, directory);
	return AsciiString(directory);
}
