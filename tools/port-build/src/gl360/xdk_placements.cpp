#include "xdk_placements.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <vector>
#ifdef _XBOX
#include <xtl.h>
#endif

namespace xdklevel {

static bool read_file(const char* path, std::vector<char>& out) {
#ifdef _XBOX
    {
        HANDLE hf = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(hf, NULL);
            if (sz == INVALID_FILE_SIZE || sz == 0) { CloseHandle(hf); return false; }
            out.resize((size_t)sz + 1);
            DWORD rd = 0; BOOL ok = ReadFile(hf, &out[0], sz, &rd, NULL); CloseHandle(hf);
            if (!ok) return false; out[rd]=0; return true;
        }
    }
#endif
    FILE* f = fopen(path, "rb"); if (!f) return false;
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    if (sz<=0){ fclose(f); return false; }
    out.resize((size_t)sz+1); size_t rd=fread(&out[0],1,(size_t)sz,f); fclose(f); out[rd]=0; return rd==(size_t)sz;
}

static const char* skip_ws(const char* p){ while(p && *p && (unsigned char)*p<=32) p++; return p; }
static const char* find_key(const char* p, const char* key){
    char pat[128]; sprintf(pat, "\"%s\"", key);
    return strstr(p, pat);
}

static bool parse_int_after(const char* p, int& v){
    p = strchr(p, ':'); if(!p) return false; p++;
    p = skip_ws(p); v = atoi(p); return true;
}

static const char* parse_matrix(const char* p, float m[16]){
    p = strchr(p, '['); if(!p) return NULL; p++;
    for(int i=0;i<16;i++){
        p = skip_ws(p);
        if(!p || !*p) return NULL;
        char* end=NULL; m[i] = (float)strtod(p, &end);
        if(end==p) return NULL;
        p = end;
        p = skip_ws(p);
        if (*p == ',') p++;
    }
    p = strchr(p, ']'); if(p) p++;
    return p;
}

static void parse_array(const char* start, const char* end, std::vector<Placement>& out){
    const char* p = start;
    while (p && p < end) {
        const char* obj = strchr(p, '{');
        if (!obj || obj >= end) break;
        /* find end of this object (rough: next "class" or closing brace at same level) */
        const char* cls = find_key(obj, "class");
        const char* mat = find_key(obj, "matrix");
        if (!cls || cls >= end || !mat || mat >= end) { p = obj+1; continue; }
        /* make sure class belongs to this object by checking it comes before next '{'? crude but ok */
        Placement pl; memset(&pl,0,sizeof(pl));
        parse_int_after(cls, pl.cls);
        const char* after = parse_matrix(mat, pl.matrix);
        if (!after) { p = mat+1; continue; }
        out.push_back(pl);
        p = after;
    }
}

bool load_placements(const char* path, LevelPlacements& out){
    out.ties.clear(); out.shrubs.clear(); out.mobys.clear();
    std::vector<char> buf;
    if (!read_file(path, buf)) return false;
    const char* text = &buf[0];
    const char* ties = find_key(text, "ties");
    const char* shrubs = find_key(text, "shrubs");
    const char* mobys = find_key(text, "mobys");
    if (ties) parse_array(ties, shrubs?shrubs:(mobys?mobys:text+strlen(text)), out.ties);
    if (shrubs) parse_array(shrubs, mobys?mobys:(text+strlen(text)), out.shrubs);
    if (mobys) parse_array(mobys, text+strlen(text), out.mobys);
    return true;
}

} // namespace xdklevel
