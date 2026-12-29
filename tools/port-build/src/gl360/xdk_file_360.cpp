#include "xdk_file_360.h"
#include "xdk_fs.h"

namespace xdk360 {
std::vector<std::string> list_files(const char* dir, const char* ext) {
    return xdkfs::list_files(dir, ext);
}
} // namespace xdk360
