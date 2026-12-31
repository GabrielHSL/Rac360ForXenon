#include "xdk_textdb.h"
#include "xdk_fs.h"
#include "xdk_log.h"
#include <vector>
#include <string.h>
#include <stdio.h>

namespace xdktextdb {
static std::vector<unsigned char> g_db;
static bool g_loaded = false;

void init(const char* all_text_path) {
    g_loaded = false;
    g_db.clear();
    if (!all_text_path) return;
    if (xdkfs::read_all(all_text_path, g_db) && g_db.size() > 64) {
        g_loaded = true;
        char msg[128]; sprintf(msg, "textdb: loaded %u bytes", (unsigned)g_db.size());
        xdklog::write(msg);
    } else {
        xdklog::write("textdb: not loaded (fallback labels)");
    }
}

/* Best-effort lookup. Format is PAL multi-language; full parser TBD.
 * For now return fallback to keep menu stable. */
const char* lookup(unsigned short /*text_id*/, const char* fallback) {
    return fallback;
}
}
