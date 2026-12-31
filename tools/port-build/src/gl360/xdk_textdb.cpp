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

static const char* known_label(unsigned short text_id) {
    /* Decoded from PAL decomp start-page screens (D_001D49D0/D_001D49E8/D_001D4A00).
     * IDs are real; labels are stable English fallbacks until full PAL language-table parsing lands. */
    switch (text_id) {
        case 0x4F2A: return "New Game";
        case 0x4F28: return "Load Game";
        case 0x4EE7: return "Options";
        default: return NULL;
    }
}

static bool is_string_start(const std::vector<unsigned char>& db, unsigned int off) {
    if (off == 0 || off >= db.size()) return false;
    unsigned char prev = db[off - 1];
    /* Accept start-of-string: previous is NUL or control/padding. */
    return (prev == 0x00 || prev == 0x0A || prev == 0x0D);
}

static const char* find_in_pairs(unsigned short text_id, unsigned int prefer_section) {
    if (!g_loaded) return NULL;
    /* PAL all_text: (u32 string_offset, u32 text_id) pairs. Same ID repeats per language section.
     * Sections are large contiguous blocks (~128KB apart in observed PAL file). */
    const size_t n = g_db.size();
    const char* first = NULL;
    const char* best = NULL;
    unsigned int match = 0;
    size_t last_i = 0;
    for (size_t i = 0; i + 8 <= n; i += 4) {
        unsigned int off = (unsigned int)g_db[i] | ((unsigned int)g_db[i+1]<<8) | ((unsigned int)g_db[i+2]<<16) | ((unsigned int)g_db[i+3]<<24);
        unsigned int id  = (unsigned int)g_db[i+4] | ((unsigned int)g_db[i+5]<<8) | ((unsigned int)g_db[i+6]<<16) | ((unsigned int)g_db[i+7]<<24);
        if ((id & 0xFFFFu) != (unsigned int)text_id) continue;
        if (off <= 0 || off >= n) continue;
        if (!is_string_start(g_db, off)) continue;
        const char* s = (const char*)&g_db[off];
        if (s[0] < 32 || s[0] >= 127) continue;
        /* detect new section by large gap in pair table position */
        if (first && (i - last_i) > 4096) match++;
        if (!first) first = s;
        if (match == prefer_section) { best = s; break; }
        last_i = i;
        if (!best) best = s;
    }
    return best ? best : first;
}

const char* lookup(unsigned short text_id, const char* fallback) {
    /* Known start-menu IDs: keep stable labels until section/language mapping is fully verified. */
    const char* k = known_label(text_id);
    if (k) return k;
    const char* s = find_in_pairs(text_id, 0);
    if (s) return s;
    return fallback;
}
}
