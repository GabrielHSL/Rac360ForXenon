// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal GLB/glTF loader for XDK (C++03/VS2010). Reads file, applies BE swaps
// (same as port/scene/gltf_read.h), extracts first mesh positions+indices.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace gltf360 {

struct Vertex {
    float x,y,z;
    float u,v,w;
    float r,g,b,a;
};

struct Mesh {
    std::vector<Vertex> verts;
    std::vector<unsigned short> indices; /* uint16 for simplicity */
};

bool load_first_mesh(const char* path, Mesh& out, char* err, size_t errsz);

} // namespace gltf360
