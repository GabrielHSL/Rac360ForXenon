#include "xdk_file_360.h"
#include <string.h>
#ifdef _XBOX
#include <xtl.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace xdk360 {

std::vector<std::string> list_files(const char* dir, const char* ext) {
    std::vector<std::string> out;
#ifdef _XBOX
    std::string pattern = std::string(dir) + "\\*";
    if (ext && ext[0]) { pattern = std::string(dir) + "\\*" + ext; }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            out.push_back(std::string(dir) + "\\" + fd.cFileName);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir(dir);
    if (!d) return out;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        const char* name = e->d_name;
        if (name[0]=='.') continue;
        if (ext && ext[0]) {
            size_t nlen = strlen(name), elen = strlen(ext);
            if (nlen < elen || strcmp(name + nlen - elen, ext) != 0) continue;
        }
        out.push_back(std::string(dir) + "/" + name);
    }
    closedir(d);
#endif
    return out;
}

} // namespace xdk360
