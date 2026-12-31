#include "xdk_draw_bridge.h"
#include "renderer/gl/gl.h"
#include <string.h>

namespace xdkdrawbridge {
using namespace openrac::gl;

static GLuint g_vbo = 0;
static GLuint g_ebo = 0;
static GLsizeiptr g_vbo_cap = 0;
static GLsizeiptr g_ebo_cap = 0;

void apply_state(const gs360::DrawState360& st) {
    gs360::apply_draw_state(st);
}

void draw_indexed_triangles(const Vertex* verts, int vcount, const uint16_t* idx, int icount) {
    if (!verts || !idx || vcount <= 0 || icount <= 0) return;
    if (!g_vbo) glGenBuffers(1,&g_vbo);
    if (!g_ebo) glGenBuffers(1,&g_ebo);
    if (!g_vbo || !g_ebo) return;

    GLsizeiptr vbytes = (GLsizeiptr)(vcount * (int)sizeof(Vertex));
    GLsizeiptr ibytes = (GLsizeiptr)(icount * (int)sizeof(uint16_t));

    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    if (vbytes > g_vbo_cap) { glBufferData(GL_ARRAY_BUFFER, vbytes, verts, GL_DYNAMIC_DRAW); g_vbo_cap = vbytes; }
    else { glBufferSubData(GL_ARRAY_BUFFER, 0, vbytes, verts); }

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ebo);
    if (ibytes > g_ebo_cap) { glBufferData(GL_ELEMENT_ARRAY_BUFFER, ibytes, idx, GL_DYNAMIC_DRAW); g_ebo_cap = ibytes; }
    else { glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, ibytes, idx); }

    const GLsizei stride = (GLsizei)sizeof(Vertex);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glDrawElements(GL_TRIANGLES, icount, GL_UNSIGNED_SHORT, (const void*)0);
}

} // namespace xdkdrawbridge
