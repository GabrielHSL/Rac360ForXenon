// SPDX-License-Identifier: GPL-3.0-or-later
#include "gltf_load_360.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

#ifdef _XBOX
#include <xtl.h>
#endif

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

#ifdef _MSC_VER
#include <stdlib.h>
#ifndef atoll
#define atoll _atoi64
#endif
#endif
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

namespace gltf360 {

static bool is_big_endian_host() {
    union { unsigned int i; unsigned char c[4]; } u;
    u.i = 1;
    return u.c[0] == 0;
}

static void bswap16(void* p) {
    unsigned char* b = (unsigned char*)p;
    unsigned char t = b[0]; b[0] = b[1]; b[1] = t;
}
static void bswap32(void* p) {
    unsigned char* b = (unsigned char*)p;
    unsigned char t;
    t=b[0]; b[0]=b[3]; b[3]=t;
    t=b[1]; b[1]=b[2]; b[2]=t;
}
static uint16_t rd16le(const void* p) {
    const unsigned char* b = (const unsigned char*)p;
    return (uint16_t)(b[0] | ((uint16_t)b[1] << 8));
}
static uint32_t rd32le(const void* p) {
    const unsigned char* b = (const unsigned char*)p;
    return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static float rd_f32le(const void* p) {
    uint32_t v = rd32le(p);
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

static bool read_file(const char* path, std::vector<unsigned char>& out) {
#ifdef _XBOX
    {
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(f, NULL);
            if (sz == INVALID_FILE_SIZE || sz == 0) { CloseHandle(f); return false; }
            out.resize((size_t)sz);
            DWORD rd = 0;
            BOOL ok = ReadFile(f, &out[0], sz, &rd, NULL);
            CloseHandle(f);
            return ok && rd == sz;
        }
    }
#endif
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    out.resize((size_t)sz);
    size_t rd = fread(&out[0], 1, (size_t)sz, f);
    fclose(f);
    return rd == (size_t)sz;
}

static void swap_mesh_indices(cgltf_data* data) {
    if (!data) return;
    for (cgltf_size mi = 0; mi < data->meshes_count; ++mi) {
        cgltf_mesh* mesh = &data->meshes[mi];
        for (cgltf_size pi = 0; pi < mesh->primitives_count; ++pi) {
            cgltf_accessor* indices = mesh->primitives[pi].indices;
            if (!indices || indices->is_sparse || !indices->buffer_view) continue;
            if (indices->component_type == cgltf_component_type_r_8u) continue;
            cgltf_buffer_view* view = indices->buffer_view;
            if (!view->buffer || !view->buffer->data) continue;
            unsigned char* base = (unsigned char*)view->buffer->data + view->offset + indices->offset;
            size_t comp_size = (indices->component_type == cgltf_component_type_r_16u) ? 2 : 4;
            size_t count = (size_t)indices->count;
            for (size_t i = 0; i < count; ++i) {
                unsigned char* p = base + i * comp_size;
                if (comp_size == 2) bswap16(p); else bswap32(p);
            }
        }
    }
}

static const char* accessor_ptr(const cgltf_accessor* acc, size_t index, size_t* out_stride) {
    if (!acc || acc->is_sparse || !acc->buffer_view || !acc->buffer_view->buffer) return NULL;
    const cgltf_buffer_view* view = acc->buffer_view;
    const unsigned char* base = (const unsigned char*)view->buffer->data;
    if (!base) return NULL;
    size_t stride = view->stride;
    if (stride == 0) {
        /* component size * num components */
        size_t comp = 4;
        if (acc->component_type == cgltf_component_type_r_16u || acc->component_type == cgltf_component_type_r_16) comp = 2;
        else if (acc->component_type == cgltf_component_type_r_8u || acc->component_type == cgltf_component_type_r_8) comp = 1;
        size_t ncomp = 1;
        if (acc->type == cgltf_type_vec2) ncomp = 2;
        else if (acc->type == cgltf_type_vec3) ncomp = 3;
        else if (acc->type == cgltf_type_vec4) ncomp = 4;
        stride = comp * ncomp;
    }
    *out_stride = stride;
    return (const char*)(base + view->offset + acc->offset + stride * index);
}

static float read_float_component(const cgltf_accessor* acc, size_t index, int comp) {
    size_t stride = 0;
    const char* p = accessor_ptr(acc, index, &stride);
    if (!p) return 0.0f;
    /* assume float components */
    if (acc->component_type == cgltf_component_type_r_32f) {
        return rd_f32le(p + comp * 4);
    }
    if (acc->component_type == cgltf_component_type_r_16u) {
        return (float)rd16le(p + comp * 2) / 65535.0f;
    }
    if (acc->component_type == cgltf_component_type_r_8u) {
        return (float)((const unsigned char*)p)[comp] / 255.0f;
    }
    return 0.0f;
}

static bool is_glb(const std::vector<unsigned char>& b) {
    return b.size() >= 12 && rd32le(&b[0]) == 0x46546C67u; /* 'glTF' */
}

bool load_first_mesh(const char* path, Mesh& out, char* err, size_t errsz) {
    out.verts.clear();
    out.indices.clear();
    out.texture_uri.clear();
    std::vector<unsigned char> bytes;
    if (!read_file(path, bytes)) {
        if (err && errsz) { snprintf(err, errsz, "cannot read %s", path); err[errsz-1]=0; }
        return false;
    }
    cgltf_options options;
    memset(&options, 0, sizeof(options));
    cgltf_data* data = NULL;
    cgltf_result res = cgltf_result_invalid_options;

    std::vector<unsigned char> bin_chunk;

    if (is_glb(bytes)) {
        /* Dismantle GLB manually (bytewise LE) so it works on BE hosts too. */
        if (bytes.size() < 20) {
            if (err && errsz) { snprintf(err, errsz, "glb too small %s", path); err[errsz-1]=0; }
            return false;
        }
        size_t off = 12; /* skip header */
        const unsigned char* json_ptr = NULL; size_t json_size = 0;
        const unsigned char* bin_ptr = NULL; size_t bin_size = 0;
        while (off + 8 <= bytes.size()) {
            uint32_t chunk_len = rd32le(&bytes[off]);
            uint32_t chunk_type = rd32le(&bytes[off + 4]);
            off += 8;
            if (off + chunk_len > bytes.size()) break;
            if (chunk_type == 0x4E4F534Au) { json_ptr = &bytes[off]; json_size = chunk_len; } /* JSON */
            else if (chunk_type == 0x004E4942u) { bin_ptr = &bytes[off]; bin_size = chunk_len; } /* BIN */
            off += chunk_len;
        }
        if (!json_ptr || json_size == 0) {
            if (err && errsz) { snprintf(err, errsz, "glb no JSON chunk %s", path); err[errsz-1]=0; }
            return false;
        }
        res = cgltf_parse(&options, json_ptr, json_size, &data);
        if (res != cgltf_result_success) {
            if (err && errsz) { snprintf(err, errsz, "cgltf_parse(json) %d for %s", (int)res, path); err[errsz-1]=0; }
            return false;
        }
        /* attach BIN chunk to buffer */
        if (bin_ptr && bin_size > 0 && data->buffers_count > 0) {
            bin_chunk.assign(bin_ptr, bin_ptr + bin_size);
            data->buffers[0].data = &bin_chunk[0];
            data->buffers[0].data_free_method = cgltf_data_free_method_none;
        }
    } else {
        res = cgltf_parse(&options, &bytes[0], bytes.size(), &data);
        if (res != cgltf_result_success) {
            if (err && errsz) { snprintf(err, errsz, "cgltf_parse %d for %s", (int)res, path); err[errsz-1]=0; }
            return false;
        }
        /* try to load external buffers */
        res = cgltf_load_buffers(&options, data, path);
        (void)res;
    }

    /* On big-endian host, swap index components in buffer before read. */
    const bool be = is_big_endian_host();
    if (be) {
        swap_mesh_indices(data);
    }
    (void)cgltf_validate(data);

    /* collect all primitives (all meshes) into one mesh, capped for memory */
    const size_t kMaxVerts = 60000;
    const size_t kMaxIdx = 180000;
    /* find first texture uri */
    for (cgltf_size mi = 0; mi < data->meshes_count && out.texture_uri.empty(); ++mi) {
        cgltf_mesh* mesh = &data->meshes[mi];
        for (cgltf_size pi = 0; pi < mesh->primitives_count && out.texture_uri.empty(); ++pi) {
            cgltf_primitive* prim = &mesh->primitives[pi];
            if (!prim->material) continue;
            cgltf_texture* tex = prim->material->pbr_metallic_roughness.base_color_texture.texture;
            if (!tex && prim->material->has_pbr_specular_glossiness) tex = prim->material->pbr_specular_glossiness.diffuse_texture.texture;
            if (!tex) continue;
            cgltf_image* img = tex->image;
            if (!img) continue;
            if (img->uri && img->uri[0]) {
                std::string uri = img->uri;
                /* resolve relative to glb path */
                std::string base(path);
                size_t slash = base.find_last_of("\\\\/");
                std::string dir = (slash == std::string::npos) ? std::string() : base.substr(0, slash+1);
                out.texture_uri = dir + uri;
            }
        }
    }
    for (cgltf_size mi = 0; mi < data->meshes_count; ++mi) {
        cgltf_mesh* mesh = &data->meshes[mi];
        for (cgltf_size pi = 0; pi < mesh->primitives_count; ++pi) {
            cgltf_primitive* prim = &mesh->primitives[pi];
            cgltf_accessor* pos = NULL;
            cgltf_accessor* uv = NULL;
            cgltf_accessor* col = NULL;
            for (cgltf_size ai = 0; ai < prim->attributes_count; ++ai) {
                cgltf_attribute* a = &prim->attributes[ai];
                if (a->type == cgltf_attribute_type_position) pos = a->data;
                else if (a->type == cgltf_attribute_type_texcoord && a->index == 0) uv = a->data;
                else if (a->type == cgltf_attribute_type_color && a->index == 0) col = a->data;
            }
            if (!pos) continue;
            size_t vcount = (size_t)pos->count;
            if (out.verts.size() + vcount > kMaxVerts) continue;
            unsigned short base = (unsigned short)out.verts.size();
            for (size_t i = 0; i < vcount; ++i) {
                Vertex v;
                v.x = read_float_component(pos, i, 0);
                v.y = read_float_component(pos, i, 1);
                v.z = read_float_component(pos, i, 2);
                v.u = uv ? read_float_component(uv, i, 0) : 0.0f;
                v.v = uv ? read_float_component(uv, i, 1) : 0.0f;
                v.w = 1.0f;
                v.r = col ? read_float_component(col, i, 0) : 1.0f;
                v.g = col ? read_float_component(col, i, 1) : 1.0f;
                v.b = col ? read_float_component(col, i, 2) : 1.0f;
                v.a = (col && col->type == cgltf_type_vec4) ? read_float_component(col, i, 3) : 1.0f;
                out.verts.push_back(v);
            }
            if (prim->indices) {
                cgltf_accessor* acc = prim->indices;
                size_t icount = (size_t)acc->count;
                if (out.indices.size() + icount > kMaxIdx) { /* drop verts we just added */ out.verts.resize(base); continue; }
                for (size_t i = 0; i < icount; ++i) {
                    unsigned int vtx = 0;
                    /* read index as LE-aware (buffer already swapped to native on BE? no - we swapped raw bytes).
                       safest: read raw LE from original? but we swapped in place. */
                    /* After swap_mesh_indices, 16/32-bit index values are native-endian in buffer. */
                    size_t stride = 0;
                    const char* ip = accessor_ptr(acc, i, &stride);
                    if (ip) {
                        if (acc->component_type == cgltf_component_type_r_16u) {
                            unsigned short sv; memcpy(&sv, ip, 2); vtx = sv;
                        } else if (acc->component_type == cgltf_component_type_r_32u) {
                            unsigned int iv; memcpy(&iv, ip, 4); vtx = iv;
                        } else if (acc->component_type == cgltf_component_type_r_8u) {
                            vtx = (unsigned int)(unsigned char)ip[0];
                        } else {
                            cgltf_accessor_read_uint(acc, i, &vtx, 1);
                        }
                    }
                    out.indices.push_back((unsigned short)(base + (unsigned short)vtx));
                }
            } else {
                if (out.indices.size() + vcount > kMaxIdx) { out.verts.resize(base); continue; }
                for (size_t i = 0; i < vcount; ++i) out.indices.push_back((unsigned short)(base + (unsigned short)i));
            }
        }
    }
    if (out.verts.empty()) {
        if (err && errsz) { snprintf(err, errsz, "no primitives in %s", path); err[errsz-1]=0; }
        cgltf_free(data);
        return false;
    }

    cgltf_free(data);
    if (err && errsz) { snprintf(err, errsz, "ok verts=%u idx=%u", (unsigned)out.verts.size(), (unsigned)out.indices.size()); err[errsz-1]=0; }
    return true;
}

} // namespace gltf360
