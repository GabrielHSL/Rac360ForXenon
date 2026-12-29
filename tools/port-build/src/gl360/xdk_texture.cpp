#include "xdk_texture.h"
#include "xdk_fs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#ifdef _XBOX
#include <xtl.h>
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"

using namespace openrac::gl;

namespace xdktex {

struct TexCacheEntry { std::string path; openrac::gl::GLuint tex; int w; int h; };
static std::vector<TexCacheEntry> g_cache;

static bool read_file(const char* path, std::vector<unsigned char>& out) {
    return xdkfs::read_all(path, out);
}

static TexCacheEntry* cache_find(const char* path) {
    if(!path) return 0;
    for(size_t i=0;i<g_cache.size();++i) if(g_cache[i].path == path) return &g_cache[i];
    return 0;
}

openrac::gl::GLuint load_png_rgba(const char* path, int* out_w, int* out_h) {
    if (out_w) *out_w = 0; if (out_h) *out_h = 0;
    TexCacheEntry* ce = cache_find(path);
    if (ce) { if(out_w)*out_w=ce->w; if(out_h)*out_h=ce->h; return ce->tex; }
    std::vector<unsigned char> bytes;
    if (!read_file(path, bytes)) return 0;
    int w=0,h=0,comp=0;
    unsigned char* pixels = stbi_load_from_memory(&bytes[0], (int)bytes.size(), &w, &h, &comp, 4);
    if (!pixels || w<=0 || h<=0) { if(pixels) stbi_image_free(pixels); return 0; }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    stbi_image_free(pixels);
    if (out_w) *out_w = w; if (out_h) *out_h = h;
    TexCacheEntry e; e.path = path; e.tex = tex; e.w=w; e.h=h; g_cache.push_back(e);
    return tex;
}

} // namespace xdktex
