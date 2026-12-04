// Windows storage for the optional HD pack manager. Children are opened relative
// to pinned directory handles. A reparse point is never followed by a writer.
#pragma once

#ifdef _WIN32
#include <windows.h>
#include <winternl.h>
#include <filesystem>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <cerrno>
#include <cstdint>
#include <string>
#include <vector>

namespace HDAssets { namespace WindowsFiles {
inline HANDLE handle(int fd) { return reinterpret_cast<HANDLE>(_get_osfhandle(fd)); }
inline int descriptor(HANDLE file, int access) {
    if (file == INVALID_HANDLE_VALUE) return -1;
    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(file), access | _O_BINARY | _O_NOINHERIT);
    if (fd < 0) CloseHandle(file);
    return fd;
}
inline bool regular(HANDLE file, bool directory) {
    BY_HANDLE_FILE_INFORMATION info{};
    return GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
}
inline HANDLE child(int parent, const std::wstring &name, DWORD access, ULONG disposition, bool directory,
                    ULONG share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE) {
    if (name.empty() || name == L"." || name == L".." || name.find_first_of(L"/\\:") != name.npos ||
        name.size() > 255 || parent < 0) { errno = EINVAL; return INVALID_HANDLE_VALUE; }
    UNICODE_STRING text{};
    text.Buffer = const_cast<wchar_t *>(name.c_str());
    text.MaximumLength = text.Length = static_cast<USHORT>(name.size()*sizeof(wchar_t));
    OBJECT_ATTRIBUTES attrs{};
    InitializeObjectAttributes(&attrs, &text, OBJ_CASE_INSENSITIVE, handle(parent), nullptr);
    IO_STATUS_BLOCK status{};
    HANDLE file = INVALID_HANDLE_VALUE;
    NTSTATUS result = NtCreateFile(&file, access | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &attrs, &status, nullptr,
        FILE_ATTRIBUTE_NORMAL, share, disposition,
        FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT | (directory ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE), nullptr, 0);
    if (result < 0) {
        DWORD err = RtlNtStatusToDosError(result);
        errno = err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND ? ENOENT : err == ERROR_FILE_EXISTS ? EEXIST : EACCES;
        return INVALID_HANDLE_VALUE;
    }
    if (!regular(file,directory)) { CloseHandle(file); errno = EACCES; return INVALID_HANDLE_VALUE; }
    return file;
}
inline int openDirectory(const std::string &name) {
    std::filesystem::path path(name);
    if (!path.is_absolute()) return -1;
    HANDLE root = CreateFileW(path.root_path().c_str(), FILE_TRAVERSE | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    int fd = descriptor(root, _O_RDONLY);
    for (const auto &part : path.relative_path()) {
        if (fd < 0 || part.empty()) continue;
        int next = descriptor(child(fd,part.native(),FILE_TRAVERSE,FILE_OPEN,true),_O_RDONLY);
        _close(fd); fd = next;
    }
    return fd;
}
inline int childDirectory(int parent, const char *name, bool = true) {
    return descriptor(child(parent,std::filesystem::path(name).native(),FILE_TRAVERSE,FILE_OPEN_IF,true),_O_RDONLY);
}
struct FileInfo {
    uint64_t st_dev, st_ino, modified, changed;
    int64_t st_size;
    DWORD st_nlink;
    int st_mode;
};
inline int fileInfo(int fd, FileInfo *out) {
    BY_HANDLE_FILE_INFORMATION info{};
    FILE_BASIC_INFO times{};
    if (fd < 0 || !GetFileInformationByHandle(handle(fd), &info) ||
        !GetFileInformationByHandleEx(handle(fd),FileBasicInfo,&times,sizeof(times)) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return -1;
    out->st_dev=info.dwVolumeSerialNumber;
    out->st_ino=(uint64_t(info.nFileIndexHigh)<<32)|info.nFileIndexLow;
    out->st_size=(int64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
    out->st_nlink=info.nNumberOfLinks;
    out->modified=times.LastWriteTime.QuadPart; out->changed=times.ChangeTime.QuadPart;
    out->st_mode=(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? _S_IFDIR : _S_IFREG;
    return 0;
}
inline bool sameTimes(const FileInfo &a,const FileInfo &b) {return a.modified==b.modified && a.changed==b.changed;}
inline int readFile(int dir,const char *name) {
    return descriptor(child(dir,std::filesystem::path(name).native(),GENERIC_READ,FILE_OPEN,false),_O_RDONLY);
}
inline int privateFile(int dir,const char *name,int flags,bool publish = false) {
    const bool writable=(flags & (_O_RDWR|_O_WRONLY))!=0;
    DWORD access = GENERIC_READ | (writable ? GENERIC_WRITE : 0) | (publish ? DELETE : 0);
    DWORD share = publish ? FILE_SHARE_READ : FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    int fd=descriptor(child(dir,std::filesystem::path(name).native(),access,
        flags & _O_EXCL ? FILE_CREATE : flags & _O_CREAT ? FILE_OPEN_IF : FILE_OPEN,false,share),writable?_O_RDWR:_O_RDONLY);
    FileInfo info{};
    if(fd>=0 && (fileInfo(fd,&info) || info.st_nlink!=1)) { _close(fd); errno=EACCES; return -1; }
    return fd;
}
inline int childInfo(int dir,const char *name,FileInfo *info) {
    int fd=readFile(dir,name);
    if(fd<0)return -1;
    int result=fileInfo(fd,info); _close(fd); return result;
}
inline int removalFile(int dir,const char *name) {
    return descriptor(child(dir,std::filesystem::path(name).native(),GENERIC_READ | DELETE,FILE_OPEN,false,FILE_SHARE_READ),_O_RDONLY);
}
inline int removeFile(int fd,int,const char *) {
    FILE_DISPOSITION_INFO disposition{TRUE};
    return SetFileInformationByHandle(handle(fd),FileDispositionInfo,&disposition,sizeof(disposition)) ? 0 : -1;
}
// Rename the open source into a pinned destination directory. No replacement for archives.
inline int renameFile(int fd,int,const char *,int dst,const char *newName,bool replace) {
    std::wstring name=std::filesystem::path(newName).native();
    std::vector<unsigned char> buffer(sizeof(FILE_RENAME_INFORMATION)+name.size()*sizeof(wchar_t));
    auto *info=reinterpret_cast<FILE_RENAME_INFORMATION *>(buffer.data());
    info->ReplaceIfExists=replace; info->RootDirectory=handle(dst);
    info->FileNameLength=static_cast<ULONG>(name.size()*sizeof(wchar_t));
    memcpy(info->FileName,name.data(),info->FileNameLength);
    IO_STATUS_BLOCK status{};
    NTSTATUS result=NtSetInformationFile(handle(fd),&status,info,static_cast<ULONG>(buffer.size()),FileRenameInformation);
    return result>=0?0:-1;
}
inline int lockFile(int fd,bool exclusive,bool wait=false) {
    OVERLAPPED range{};
    return LockFileEx(handle(fd),(exclusive?LOCKFILE_EXCLUSIVE_LOCK:0)|(wait?0:LOCKFILE_FAIL_IMMEDIATELY),0,1,0,&range)?0:-1;
}
inline int downgrade(int fd) {
    OVERLAPPED range{};
    if(!UnlockFileEx(handle(fd),0,1,0,&range))return -1;
    return lockFile(fd,false,true);
}
}}
#endif // _WIN32
