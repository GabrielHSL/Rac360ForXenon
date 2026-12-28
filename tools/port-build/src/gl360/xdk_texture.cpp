#include "xdk_texture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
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

static bool read_file(const char* path, std::vector<unsigned char>& out) {
#ifdef _XBOX
    {
        HANDLE hf = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(hf, NULL);
            if (sz == INVALID_FILE_SIZE || sz == 0) { CloseHandle(hf); return false; }
            out.resize((size_t)sz);
            DWORD rd = 0; BOOL ok = ReadFile(hf, &out[0], sz, &rd, NULL); CloseHandle(hf);
            return ok && rd == sz;
        }
    }
#endif
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f,0,SEEK_END); long sz=ftell(f); fseek(f,0,SEEK_SET);
    if (sz<=0){ fclose(f); return false; }
    out.resize((size_t)sz); size_t rd=fread(&out[0],1,(size_t)sz,f); fclose(f);
    return rd==(size_t)sz;
}

openrac::gl::GLuint load_png_rgba(const char* path, int* out_w, int* out_h) {
    if (out_w) *out_w = 0; if (out_h) *out_h = 0;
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
    return tex;
}

} // namespace xdktex
