#include "xdk_fs.h"
#include <string.h>
#include <stdio.h>
#ifdef _XBOX
#include <xtl.h>
#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif
#else
#include <sys/stat.h>
#include <dirent.h>
#endif

namespace xdkfs {

std::string normalize(const char* path) {
    if (!path) return std::string();
    std::string s(path);
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '/') s[i] = '\\';
    }
    return s;
}

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a[a.size() - 1];
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

bool read_all(const char* path, std::vector<unsigned char>& out) {
    out.clear();
    if (!path || !*path) return false;
    std::string p = normalize(path);
#ifdef _XBOX
    HANDLE f = CreateFileA(p.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        /* try original path */
        f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) return false;
    }
    DWORD sz = GetFileSize(f, NULL);
    if (sz == INVALID_FILE_SIZE || sz == 0) { CloseHandle(f); return false; }
    out.resize((size_t)sz);
    DWORD rd = 0;
    BOOL ok = ReadFile(f, &out[0], sz, &rd, NULL);
    CloseHandle(f);
    return ok && rd == sz;
#else
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    out.resize((size_t)sz);
    size_t rd = fread(&out[0], 1, (size_t)sz, f);
    fclose(f);
    return rd == (size_t)sz;
#endif
}

bool write_all(const char* path, const void* data, size_t size) {
    if (!path || !*path) return false;
    std::string p = normalize(path);
#ifdef _XBOX
    HANDLE f = CreateFileA(p.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(f, data, (DWORD)size, &wr, NULL);
    CloseHandle(f);
    return ok && wr == (DWORD)size;
#else
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) f = fopen(path, "wb");
    if (!f) return false;
    size_t wr = fwrite(data, 1, size, f);
    fclose(f);
    return wr == size;
#endif
}

bool exists(const char* path) {
    if (!path || !*path) return false;
    std::string p = normalize(path);
#ifdef _XBOX
    DWORD attr = GetFileAttributesA(p.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    if (stat(p.c_str(), &st) == 0) return true;
    return stat(path, &st) == 0;
#endif
}

std::vector<std::string> list_files(const char* dir, const char* ext) {
    std::vector<std::string> out;
    if (!dir || !*dir) return out;
    std::string d = normalize(dir);
#ifdef _XBOX
    std::string pattern = d + "\\*";
    if (ext && ext[0]) pattern = d + "\\*" + ext;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            out.push_back(d + "\\" + fd.cFileName);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* dp = opendir(d.c_str());
    if (!dp) dp = opendir(dir);
    if (!dp) return out;
    struct dirent* e;
    while ((e = readdir(dp)) != NULL) {
        const char* name = e->d_name;
        if (!name || name[0] == '.') continue;
        if (ext && ext[0]) {
            size_t nlen = strlen(name), elen = strlen(ext);
            if (nlen < elen || strcmp(name + nlen - elen, ext) != 0) continue;
        }
        out.push_back(d + "/" + name);
    }
    closedir(dp);
#endif
    return out;
}

} // namespace xdkfs
