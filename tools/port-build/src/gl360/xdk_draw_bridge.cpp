#include "xdk_draw_bridge.h"
#include "renderer/gl/gl.h"
#include <string.h>

namespace xdkdrawbridge {
using namespace openrac::gl;

void apply_state(const gs360::DrawState360& st) {
    gs360::apply_draw_state(st);
}

void draw_indexed_triangles(const Vertex* verts, int vcount, const uint16_t* idx, int icount) {
    if (!verts || !idx || vcount <= 0 || icount <= 0) return;
    GLuint vbo=0, ebo=0;
    glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vcount * (int)sizeof(Vertex)), verts, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(icount * (int)sizeof(uint16_t)), idx, GL_STATIC_DRAW);
    const GLsizei stride = (GLsizei)sizeof(Vertex);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glDrawElements(GL_TRIANGLES, icount, GL_UNSIGNED_SHORT, (const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}

} // namespace xdkdrawbridge
