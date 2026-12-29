// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the Rac360ForXenon contributors
//
// D3D9 backend of openrac::gl (ADR-014). DirectX renderer path for Xbox 360 XDK.
// Implements the GL subset used by the direct renderer (clear/state/attribs/draw/readback)
// over real D3D9. Shader mapping: embedded HLSL compiled at runtime with D3DXCompileShader.
// Compiled with the official XDK (cl.exe) under Wine via tools/xdk-wine/.

#ifdef _XBOX
#include <xtl.h>
#include <d3d9.h>
#include <d3dx9.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#else
#error "d3d9_gl.cpp is built with the official Xbox 360 XDK (see tools/xdk-wine/)"
#endif

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

#include "renderer/gl/gl.h"
#include "d3d9_gl.h"

namespace {


struct TextureObject {
    IDirect3DTexture9* tex;
    int width;
    int height;
    D3DTEXTUREFILTERTYPE minf;
    D3DTEXTUREFILTERTYPE magf;
    D3DTEXTUREADDRESS wrap_s;
    D3DTEXTUREADDRESS wrap_t;
    TextureObject(): tex(0), width(0), height(0), minf(D3DTEXF_POINT), magf(D3DTEXF_POINT), wrap_s(D3DTADDRESS_CLAMP), wrap_t(D3DTADDRESS_CLAMP) {}
};

struct BufferObject {
    std::vector<uint8_t> data;
    openrac::gl::GLenum target;
    BufferObject(): target(0) {}
};

struct Attrib {
    bool enabled;
    openrac::gl::GLint size;
    openrac::gl::GLenum type;
    openrac::gl::GLboolean normalized;
    openrac::gl::GLsizei stride;
    const void* pointer; // offset when VBO bound
    openrac::gl::GLuint buffer;
    Attrib(): enabled(false), size(4), type(openrac::gl::GL_FLOAT), normalized(0), stride(0), pointer(0), buffer(0) {}
};

struct ProgramObject {
    IDirect3DVertexShader9* vs;
    IDirect3DPixelShader9* ps;
    bool linked;
    ProgramObject(): vs(0), ps(0), linked(false) {}
};

struct State {
    int width;
    int height;
    IDirect3D9* d3d;
    IDirect3DDevice9* dev;
    D3DCOLOR clear_color;
    float clear_depth;
    DWORD clear_stencil;
    openrac::gl::GLuint next_id;
    openrac::gl::GLuint bound_texture;
    openrac::gl::GLuint bound_array_buffer;
    openrac::gl::GLuint bound_element_array_buffer;
    openrac::gl::GLuint current_program;
    std::vector<std::pair<openrac::gl::GLuint, TextureObject> > textures;
    std::vector<std::pair<openrac::gl::GLuint, BufferObject> > buffers;
    std::vector<std::pair<openrac::gl::GLuint, ProgramObject> > programs;
    Attrib attribs[8];
};

static State g_state;
static bool g_state_init = false;
static State& g() {
    if (!g_state_init) {
        std::memset(&g_state, 0, sizeof(g_state));
        g_state.width = 512; g_state.height = 448;
        g_state.clear_depth = 1.0f;
        g_state.next_id = 1;
        g_state_init = true;
    }
    return g_state;
}

static TextureObject* find_tex(openrac::gl::GLuint id){ for(size_t i=0;i<g().textures.size();++i) if(g().textures[i].first==id) return &g().textures[i].second; return 0; }
static TextureObject& get_tex(openrac::gl::GLuint id){ TextureObject* t=find_tex(id); if(t) return *t; g().textures.push_back(std::make_pair(id,TextureObject())); return g().textures.back().second; }
static void erase_tex(openrac::gl::GLuint id){ for(size_t i=0;i<g().textures.size();++i) if(g().textures[i].first==id){ g().textures.erase(g().textures.begin()+i); return; } }
static BufferObject* find_buf(openrac::gl::GLuint id){ for(size_t i=0;i<g().buffers.size();++i) if(g().buffers[i].first==id) return &g().buffers[i].second; return 0; }
static BufferObject& get_buf(openrac::gl::GLuint id){ BufferObject* b=find_buf(id); if(b) return *b; g().buffers.push_back(std::make_pair(id,BufferObject())); return g().buffers.back().second; }
static void erase_buf(openrac::gl::GLuint id){ for(size_t i=0;i<g().buffers.size();++i) if(g().buffers[i].first==id){ g().buffers.erase(g().buffers.begin()+i); return; } }
static ProgramObject* find_prog(openrac::gl::GLuint id){ for(size_t i=0;i<g().programs.size();++i) if(g().programs[i].first==id) return &g().programs[i].second; return 0; }
static ProgramObject& get_prog(openrac::gl::GLuint id){ ProgramObject* p=find_prog(id); if(p) return *p; g().programs.push_back(std::make_pair(id,ProgramObject())); return g().programs.back().second; }

void dbg(const char* msg) {
    OutputDebugStringA("[d3d9_gl] ");
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
}

const char* kDirectHlsl =
"\n"
"struct VSIn { float3 pos:POSITION; float3 stq:TEXCOORD0; float4 col:COLOR0; float fog:TEXCOORD1; };\n"
"struct VSOut { float4 pos:POSITION; float3 stq:TEXCOORD0; float4 col:COLOR0; float fog:TEXCOORD1; };\n"
"float2 pixel_offset : register(c0);\n"
"float4 consts0 : register(c1); // textured,tcc,tfx,tex_alpha_scale\n"
"float4 consts1 : register(c2); // fog_enable,alpha_test,alpha_ref,alpha_keep_failing\n"
"float4 fog_colour : register(c3);\n"
"float4x4 world_matrix : register(c4);\n"
"float4 use_matrix : register(c8);\n"
"VSOut vs_main(VSIn i){\n"
"  VSOut o;\n"
"  float4 p = float4(i.pos.xyz, 1.0);\n"
"  if (use_matrix.x != 0.0) { o.pos = mul(p, world_matrix); }\n"
"  else { o.pos=float4(i.pos.xy+pixel_offset,i.pos.z,1.0); }\n"
"  o.stq=i.stq; o.col=float4(i.col.rgb*255.0,i.col.a*255.0); o.fog=i.fog; return o;\n"
"}\n"
"sampler2D tex0 : register(s0);\n"
"float4 ps_main(VSOut i):COLOR {\n"
"  float4 c=i.col;\n"
"  if (consts0.x != 0.0) {\n"
"    float4 t = tex2D(tex0, i.stq.xy / max(i.stq.z, 1e-6)) * 255.0;\n"
"    t.a *= consts0.w;\n"
"    if (consts0.z == 0.0) { c.rgb = c.rgb * t.rgb / 128.0; c.a = (consts0.y!=0.0)? floor(c.a*t.a/128.0):c.a; }\n"
"    else if (consts0.z == 1.0) { c.rgb=t.rgb; c.a=(consts0.y!=0.0)?t.a:c.a; }\n"
"    else { c.rgb = c.rgb * t.rgb / 128.0 + c.a; c.a=(consts0.y!=0.0)?(c.a+t.a):t.a; }\n"
"  }\n"
"  c = clamp(c,0.0,255.0);\n"
"  if (consts1.x != 0.0) { c.rgb = lerp(fog_colour.rgb, c.rgb, i.fog); }\n"
"  if (consts1.y != 0.0) {\n"
"    float v=floor(c.a+0.5); float refv=consts1.z; bool passv=true;\n"
"    int at=(int)consts1.y;\n"
"    if (at==2) passv = v < refv; else if (at==3) passv=v<=refv; else if (at==4) passv=v==refv;\n"
"    else if (at==5) passv=v>=refv; else if (at==6) passv=v>refv; else if (at==7) passv=v!=refv;\n"
"    bool fail = (passv == (consts1.w!=0.0));\n"
"    if (fail) clip(-1);\n"
"  }\n"
"  return float4(c.rgb/255.0, c.a/128.0);\n"
"}\n"
"\n"
;

bool ensure_program() {
    if (g().current_program != 0 && find_prog(g().current_program) && find_prog(g().current_program)->linked) return true;
    if (g().current_program == 0) { g().current_program = g().next_id++; get_prog(g().current_program) = ProgramObject(); }
    ProgramObject& p = get_prog(g().current_program);
    if (p.linked) return true;
    ID3DXBuffer* vs_code = 0; ID3DXBuffer* ps_code = 0; ID3DXBuffer* err = 0;
    HRESULT hr = D3DXCompileShader(kDirectHlsl, (UINT)strlen(kDirectHlsl), NULL, NULL, "vs_main", "vs_3_0", 0, &vs_code, &err, NULL);
    if (FAILED(hr)) { if (err) { dbg((const char*)err->GetBufferPointer()); err->Release(); } dbg("vs compile failed"); return false; }
    hr = g().dev->CreateVertexShader((const DWORD*)vs_code->GetBufferPointer(), &p.vs);
    vs_code->Release();
    if (FAILED(hr) || !p.vs) { dbg("CreateVertexShader failed"); return false; }
    hr = D3DXCompileShader(kDirectHlsl, (UINT)strlen(kDirectHlsl), NULL, NULL, "ps_main", "ps_3_0", 0, &ps_code, &err, NULL);
    if (FAILED(hr)) { if (err) { dbg((const char*)err->GetBufferPointer()); err->Release(); } dbg("ps compile failed"); return false; }
    hr = g().dev->CreatePixelShader((const DWORD*)ps_code->GetBufferPointer(), &p.ps);
    ps_code->Release();
    if (FAILED(hr) || !p.ps) { dbg("CreatePixelShader failed"); return false; }
    p.linked = true;
    return true;
}

bool ensure_device() {
    if (g().dev) return true;
    g().d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!g().d3d) { dbg("Direct3DCreate9 failed"); return false; }
    D3DPRESENT_PARAMETERS pp; ZeroMemory(&pp, sizeof(pp));
    pp.BackBufferWidth = g().width; pp.BackBufferHeight = g().height;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    HRESULT hr = g().d3d->CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &g().dev);
    if (FAILED(hr) || !g().dev) { dbg("CreateDevice failed"); if (g().d3d){g().d3d->Release(); g().d3d=0;} return false; }
    dbg("device ready");
    return true;
}

D3DCMPFUNC d3d_cmp(openrac::gl::GLenum func) {
    switch (func) {
        case openrac::gl::GL_NEVER: return D3DCMP_NEVER;
        case openrac::gl::GL_LESS: return D3DCMP_LESS;
        case openrac::gl::GL_EQUAL: return D3DCMP_EQUAL;
        case openrac::gl::GL_LEQUAL: return D3DCMP_LESSEQUAL;
        case openrac::gl::GL_GREATER: return D3DCMP_GREATER;
        case openrac::gl::GL_NOTEQUAL: return D3DCMP_NOTEQUAL;
        case openrac::gl::GL_GEQUAL: return D3DCMP_GREATEREQUAL;
        case openrac::gl::GL_ALWAYS: return D3DCMP_ALWAYS;
        default: return D3DCMP_LESS;
    }
}
D3DBLEND d3d_blend(openrac::gl::GLenum f) {
    switch (f) {
        case openrac::gl::GL_ZERO: return D3DBLEND_ZERO;
        case openrac::gl::GL_ONE: return D3DBLEND_ONE;
        case openrac::gl::GL_SRC_ALPHA: return D3DBLEND_SRCALPHA;
        case openrac::gl::GL_ONE_MINUS_SRC_ALPHA: return D3DBLEND_INVSRCALPHA;
        case openrac::gl::GL_DST_ALPHA: return D3DBLEND_DESTALPHA;
        case openrac::gl::GL_ONE_MINUS_DST_ALPHA: return D3DBLEND_INVDESTALPHA;
        case openrac::gl::GL_SRC_COLOR: return D3DBLEND_SRCCOLOR;
        case openrac::gl::GL_ONE_MINUS_SRC_COLOR: return D3DBLEND_INVSRCCOLOR;
        case openrac::gl::GL_DST_COLOR: return D3DBLEND_DESTCOLOR;
        case openrac::gl::GL_ONE_MINUS_DST_COLOR: return D3DBLEND_INVDESTCOLOR;
        case openrac::gl::GL_CONSTANT_COLOR: return D3DBLEND_BLENDFACTOR;
        case openrac::gl::GL_ONE_MINUS_CONSTANT_COLOR: return D3DBLEND_INVBLENDFACTOR;
        default: return D3DBLEND_ONE;
    }
}

const uint8_t* attrib_ptr(const Attrib& a, std::size_t index) {
    const uint8_t* base = 0;
    if (a.buffer != 0) {
        BufferObject* _b = find_buf(a.buffer);
        if (!_b) return 0;
        base = _b->data.data();
    }
    base += reinterpret_cast<uintptr_t>(a.pointer);
    return base + index * static_cast<std::size_t>(a.stride);
}

float read_float_component(const uint8_t* p, openrac::gl::GLenum type, openrac::gl::GLboolean normalized) {
    switch (type) {
        case openrac::gl::GL_FLOAT: { float v; std::memcpy(&v, p, sizeof(v)); return v; }
        case openrac::gl::GL_UNSIGNED_BYTE: return normalized ? (p[0] / 255.0f) : (float)p[0];
        case openrac::gl::GL_UNSIGNED_SHORT: { uint16_t v; std::memcpy(&v,p,2); return normalized ? (v/65535.0f) : (float)v; }
        default: { float v; std::memcpy(&v,p,sizeof(v)); return v; }
    }
}
size_t type_size(openrac::gl::GLenum type) {
    switch (type) {
        case openrac::gl::GL_FLOAT: return 4;
        case openrac::gl::GL_UNSIGNED_BYTE: return 1;
        case openrac::gl::GL_UNSIGNED_SHORT: return 2;
        case openrac::gl::GL_UNSIGNED_INT: return 4;
        default: return 4;
    }
}

} // namespace


namespace openrac { namespace gl { void bind_d3d9_pfn(); } }
namespace openrac { namespace d3d9_gl {
void set_screen(int width, int height) { g().width = width; g().height = height; static bool bound=false; if(!bound){ openrac::gl::bind_d3d9_pfn(); bound=true; } }
void present() { if (g().dev) g().dev->Present(NULL, NULL, NULL, NULL); }
void shutdown() {
    for (size_t i=0;i<g().textures.size();++i) if (g().textures[i].second.tex) g().textures[i].second.tex->Release();
    for (size_t i=0;i<g().programs.size();++i) { if (g().programs[i].second.vs) g().programs[i].second.vs->Release(); if (g().programs[i].second.ps) g().programs[i].second.ps->Release(); }
    g().textures.clear(); g().buffers.clear(); g().programs.clear();
    if (g().dev) { g().dev->Release(); g().dev = 0; }
    if (g().d3d) { g().d3d->Release(); g().d3d = 0; }
}
} } // namespace openrac::d3d9_gl

namespace d3d9_gl_impl {
using openrac::gl::GLenum;
using openrac::gl::GLint;
using openrac::gl::GLsizei;
using openrac::gl::GLuint;
using openrac::gl::GLfloat;
using openrac::gl::GLdouble;
using openrac::gl::GLboolean;
using openrac::gl::GLbitfield;
using openrac::gl::GLubyte;
using openrac::gl::GLsizeiptr;
using openrac::gl::GLintptr;
using openrac::gl::GLchar;

const GLubyte* glGetString(GLenum) { return reinterpret_cast<const GLubyte*>("OpenRAC D3D9 (XDK)"); }
GLenum glGetError() { return openrac::gl::GL_NO_ERROR; }
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height) { if (!ensure_device()) return; D3DVIEWPORT9 vp; vp.X=(DWORD)x; vp.Y=(DWORD)y; vp.Width=(DWORD)width; vp.Height=(DWORD)height; vp.MinZ=0.0f; vp.MaxZ=1.0f; g().dev->SetViewport(&vp); }
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height) { if (!ensure_device()) return; RECT rc; rc.left=(LONG)x; rc.top=(LONG)y; rc.right=(LONG)(x+width); rc.bottom=(LONG)(y+height); g().dev->SetScissorRect(&rc); }
void glClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) { float _ar=a<0?0:(a>1?1:a); float _rr=r<0?0:(r>1?1:r); float _gr=gg<0?0:(gg>1?1:gg); float _br=b<0?0:(b>1?1:b); g().clear_color=D3DCOLOR_ARGB((DWORD)(_ar*255.0f+0.5f),(DWORD)(_rr*255.0f+0.5f),(DWORD)(_gr*255.0f+0.5f),(DWORD)(_br*255.0f+0.5f)); }
void glClearDepth(GLdouble depth) { g().clear_depth = (float)depth; }
void glClearStencil(GLint s) { g().clear_stencil = (DWORD)s; }
void glClear(GLbitfield mask) { if (!ensure_device()) return; DWORD m=0; if(mask&openrac::gl::GL_COLOR_BUFFER_BIT)m|=D3DCLEAR_TARGET; if(mask&openrac::gl::GL_DEPTH_BUFFER_BIT)m|=D3DCLEAR_ZBUFFER; if(mask&openrac::gl::GL_STENCIL_BUFFER_BIT)m|=D3DCLEAR_STENCIL; g().dev->Clear(0,NULL,m,g().clear_color,g().clear_depth,g().clear_stencil); }
void glEnable(GLenum cap) { if(!ensure_device())return; if(cap==openrac::gl::GL_DEPTH_TEST) g().dev->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE); else if(cap==openrac::gl::GL_BLEND) g().dev->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE); else if(cap==openrac::gl::GL_SCISSOR_TEST) g().dev->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE); else if(cap==openrac::gl::GL_CULL_FACE) g().dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_CCW); else if(cap==openrac::gl::GL_STENCIL_TEST) g().dev->SetRenderState(D3DRS_STENCILENABLE,TRUE); }
void glDisable(GLenum cap) { if(!ensure_device())return; if(cap==openrac::gl::GL_DEPTH_TEST) g().dev->SetRenderState(D3DRS_ZENABLE,D3DZB_FALSE); else if(cap==openrac::gl::GL_BLEND) g().dev->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE); else if(cap==openrac::gl::GL_SCISSOR_TEST) g().dev->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE); else if(cap==openrac::gl::GL_CULL_FACE) g().dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE); else if(cap==openrac::gl::GL_STENCIL_TEST) g().dev->SetRenderState(D3DRS_STENCILENABLE,FALSE); }
void glDepthFunc(GLenum func) { if(!ensure_device())return; g().dev->SetRenderState(D3DRS_ZFUNC,d3d_cmp(func)); }
void glDepthMask(GLboolean flag) { if(!ensure_device())return; g().dev->SetRenderState(D3DRS_ZWRITEENABLE,flag?TRUE:FALSE); }
void glColorMask(GLboolean r, GLboolean gg, GLboolean b, GLboolean a) { if(!ensure_device())return; DWORD m=0; if(r)m|=D3DCOLORWRITEENABLE_RED; if(gg)m|=D3DCOLORWRITEENABLE_GREEN; if(b)m|=D3DCOLORWRITEENABLE_BLUE; if(a)m|=D3DCOLORWRITEENABLE_ALPHA; g().dev->SetRenderState(D3DRS_COLORWRITEENABLE,m); }
static DWORD d3d_blend_op(GLenum op){
    if (op == openrac::gl::GL_FUNC_ADD) return D3DBLENDOP_ADD;
    if (op == openrac::gl::GL_FUNC_SUBTRACT) return D3DBLENDOP_SUBTRACT;
    if (op == openrac::gl::GL_FUNC_REVERSE_SUBTRACT) return D3DBLENDOP_REVSUBTRACT;
    return D3DBLENDOP_ADD;
}
void glBlendFunc(GLenum src, GLenum dst) {
    if(!ensure_device())return;
    g().dev->SetRenderState(D3DRS_SRCBLEND,d3d_blend(src));
    g().dev->SetRenderState(D3DRS_DESTBLEND,d3d_blend(dst));
    g().dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
}
void glBlendFuncSeparate(GLenum srcRGB, GLenum dstRGB, GLenum srcA, GLenum dstA) {
    if(!ensure_device())return;
    g().dev->SetRenderState(D3DRS_SRCBLEND,d3d_blend(srcRGB));
    g().dev->SetRenderState(D3DRS_DESTBLEND,d3d_blend(dstRGB));
    g().dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
    g().dev->SetRenderState(D3DRS_SRCBLENDALPHA,d3d_blend(srcA));
    g().dev->SetRenderState(D3DRS_DESTBLENDALPHA,d3d_blend(dstA));
}
void glBlendEquation(GLenum op) {
    if(!ensure_device())return;
    g().dev->SetRenderState(D3DRS_BLENDOP, d3d_blend_op(op));
    g().dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
}
void glBlendEquationSeparate(GLenum opRGB, GLenum opA) {
    if(!ensure_device())return;
    g().dev->SetRenderState(D3DRS_BLENDOP, d3d_blend_op(opRGB));
    g().dev->SetRenderState(D3DRS_BLENDOPALPHA, d3d_blend_op(opA));
}
void glDepthRange(GLdouble, GLdouble) {}
void glPolygonOffset(GLfloat, GLfloat) {}
void glCullFace(GLenum mode) {
    if(!ensure_device())return;
    /* D3D9 cull mode is set as CW/CCW/NONE; keep simple mapping */
    if (mode == openrac::gl::GL_FRONT) g().dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
    else if (mode == openrac::gl::GL_BACK) g().dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    else if (mode == openrac::gl::GL_FRONT_AND_BACK) g().dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW); /* approx */
}
void glFrontFace(GLenum mode) { (void)mode; /* assume CCW default */ }
void glPixelStorei(GLenum, GLint) {}
void glLineWidth(GLfloat) {}

void glGenTextures(GLsizei n, GLuint* textures) { for(GLsizei i=0;i<n;++i) textures[i]=g().next_id++; }
void glBindTexture(GLenum, GLuint texture) { g().bound_texture=texture; if(!ensure_device())return; TextureObject* _t=find_tex(texture); g().dev->SetTexture(0, _t?_t->tex:NULL); if(_t){ g().dev->SetSamplerState(0, D3DSAMP_MINFILTER, _t->minf); g().dev->SetSamplerState(0, D3DSAMP_MAGFILTER, _t->magf); g().dev->SetSamplerState(0, D3DSAMP_ADDRESSU, _t->wrap_s); g().dev->SetSamplerState(0, D3DSAMP_ADDRESSV, _t->wrap_t);} }
static D3DTEXTUREFILTERTYPE d3d_filter(GLint v){
    switch(v){
        case 0x2600: return D3DTEXF_POINT; /* GL_NEAREST */
        case 0x2601: return D3DTEXF_LINEAR; /* GL_LINEAR */
        case 0x2700: return D3DTEXF_POINT; /* GL_NEAREST_MIPMAP_NEAREST */
        case 0x2701: return D3DTEXF_LINEAR; /* GL_LINEAR_MIPMAP_NEAREST */
        case 0x2702: return D3DTEXF_POINT; /* GL_NEAREST_MIPMAP_LINEAR */
        case 0x2703: return D3DTEXF_LINEAR; /* GL_LINEAR_MIPMAP_LINEAR */
        default: return D3DTEXF_POINT;
    }
}
static D3DTEXTUREADDRESS d3d_wrap(GLint v){
    switch(v){
        case 0x2901: return D3DTADDRESS_WRAP; /* GL_REPEAT */
        case 0x812F: return D3DTADDRESS_CLAMP; /* GL_CLAMP_TO_EDGE */
        case 0x8370: return D3DTADDRESS_MIRROR; /* GL_MIRRORED_REPEAT */
        default: return D3DTADDRESS_CLAMP;
    }
}
void glTexParameteri(GLenum, GLenum pname, GLint param) {
    if(g().bound_texture==0) return;
    TextureObject* t=find_tex(g().bound_texture); if(!t) return;
    if(pname==openrac::gl::GL_TEXTURE_MIN_FILTER) t->minf=d3d_filter(param);
    else if(pname==openrac::gl::GL_TEXTURE_MAG_FILTER) t->magf=d3d_filter(param);
    else if(pname==openrac::gl::GL_TEXTURE_WRAP_S) t->wrap_s=d3d_wrap(param);
    else if(pname==openrac::gl::GL_TEXTURE_WRAP_T) t->wrap_t=d3d_wrap(param);
    if(g().dev && t->tex){
        g().dev->SetSamplerState(0, D3DSAMP_MINFILTER, t->minf);
        g().dev->SetSamplerState(0, D3DSAMP_MAGFILTER, t->magf);
        g().dev->SetSamplerState(0, D3DSAMP_ADDRESSU, t->wrap_s);
        g().dev->SetSamplerState(0, D3DSAMP_ADDRESSV, t->wrap_t);
    }
}
void glTexImage2D(GLenum, GLint, GLint, GLsizei width, GLsizei height, GLint, GLenum, GLenum, const void* data) {
    if(!ensure_device()||g().bound_texture==0) return; TextureObject& t=get_tex(g().bound_texture); if(t.tex){t.tex->Release(); t.tex=0;} t.width=width; t.height=height;
    /* Use linear format for CPU-lockable upload on Xbox 360 (tiled formats need XG swizzle). */
    D3DFORMAT fmt = D3DFMT_LIN_A8R8G8B8;
    if(FAILED(g().dev->CreateTexture(width,height,1,0,fmt,D3DPOOL_DEFAULT,&t.tex,NULL))) { dbg("CreateTexture failed"); return; }
    if(data){ D3DLOCKED_RECT lr; if(SUCCEEDED(t.tex->LockRect(0,&lr,NULL,0))){ const uint8_t* src=(const uint8_t*)data; for(int y=0;y<height;++y){ uint8_t* dst=(uint8_t*)lr.pBits + y*lr.Pitch; for(int x=0;x<width;++x){ const uint8_t* p=src+(y*width+x)*4; /* LIN_A8R8G8B8 bytes in 360 big-endian memory: [A,R,G,B] */ dst[x*4+0]=p[3]; dst[x*4+1]=p[0]; dst[x*4+2]=p[1]; dst[x*4+3]=p[2]; } } t.tex->UnlockRect(0); } else { dbg("Texture LockRect failed"); } }
}
void glTexSubImage2D(GLenum, GLint, GLint xoff, GLint yoff, GLsizei width, GLsizei height, GLenum, GLenum, const void* data) {
    if(!ensure_device()||g().bound_texture==0||!data) return;
    TextureObject* to = find_tex(g().bound_texture); if(!to||!to->tex) return;
    D3DLOCKED_RECT lr;
    if(SUCCEEDED(to->tex->LockRect(0,&lr,NULL,0))){
        const uint8_t* src=(const uint8_t*)data;
        for(int y=0;y<height;++y){
            int dy=yoff+y; if(dy<0||dy>=to->height) continue;
            uint8_t* dst=(uint8_t*)lr.pBits + (size_t)dy*lr.Pitch;
            for(int x=0;x<width;++x){
                int dx=xoff+x; if(dx<0||dx>=to->width) continue;
                const uint8_t* p=src+((size_t)y*(size_t)width+(size_t)x)*4;
                /* LIN_A8R8G8B8 bytes in 360 big-endian memory: [A,R,G,B] */
                dst[(size_t)dx*4+0]=p[3]; dst[(size_t)dx*4+1]=p[0]; dst[(size_t)dx*4+2]=p[1]; dst[(size_t)dx*4+3]=p[2];
            }
        }
        to->tex->UnlockRect(0);
    }
}
void glDeleteTextures(GLsizei n, const GLuint* textures) { for(GLsizei i=0;i<n;++i){ TextureObject* _dt=find_tex(textures[i]); if(_dt){ if(_dt->tex) _dt->tex->Release(); erase_tex(textures[i]); } } }
void glActiveTexture(GLenum) {}

void glGenBuffers(GLsizei n, GLuint* buffers) { for(GLsizei i=0;i<n;++i) buffers[i]=g().next_id++; }
void glBindBuffer(GLenum target, GLuint buffer) { if(target==openrac::gl::GL_ARRAY_BUFFER) g().bound_array_buffer=buffer; else if(target==openrac::gl::GL_ELEMENT_ARRAY_BUFFER) g().bound_element_array_buffer=buffer; if(buffer!=0) get_buf(buffer).target=target; }
void glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum) { openrac::gl::GLuint b=(target==openrac::gl::GL_ELEMENT_ARRAY_BUFFER)?g().bound_element_array_buffer:g().bound_array_buffer; BufferObject& buf=get_buf(b); buf.data.assign((const uint8_t*)data,(const uint8_t*)data+size); }
void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) { openrac::gl::GLuint b=(target==openrac::gl::GL_ELEMENT_ARRAY_BUFFER)?g().bound_element_array_buffer:g().bound_array_buffer; BufferObject& buf=get_buf(b); if((size_t)(offset+size)>buf.data.size()) buf.data.resize((size_t)(offset+size)); std::memcpy(buf.data.data()+offset,data,(size_t)size); }
void glDeleteBuffers(GLsizei n, const GLuint* buffers) { for(GLsizei i=0;i<n;++i) erase_buf(buffers[i]); }

void glGenVertexArrays(GLsizei n, GLuint* arrays) { for(GLsizei i=0;i<n;++i) arrays[i]=g().next_id++; }
void glBindVertexArray(GLuint) {}
void glDeleteVertexArrays(GLsizei, const GLuint*) {}
void glEnableVertexAttribArray(GLuint index) { if(index<8) g().attribs[index].enabled=true; }
void glDisableVertexAttribArray(GLuint index) { if(index<8) g().attribs[index].enabled=false; }
void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer) {
    if(index>=8) return; auto& a=g().attribs[index]; a.size=size; a.type=type; a.normalized=normalized; a.stride=stride; a.pointer=pointer; a.buffer=g().bound_array_buffer; a.enabled=true;
}
void glVertexAttribIPointer(GLuint, GLint, GLenum, GLsizei, const void*) {}

GLuint glCreateShader(GLenum) { return g().next_id++; }
void glShaderSource(GLuint, GLsizei, const GLchar* const*, const GLint*) {}
void glCompileShader(GLuint) {}
void glDeleteShader(GLuint) {}
GLuint glCreateProgram() { GLuint p=g().next_id++; get_prog(p)=ProgramObject(); g().current_program=p; return p; }
void glAttachShader(GLuint, GLuint) {}
void glBindAttribLocation(GLuint, GLuint, const GLchar*) {}
void glLinkProgram(GLuint) {}
void glUseProgram(GLuint program) { g().current_program=program; }
void glDeleteProgram(GLuint) {}
GLint glGetUniformLocation(GLuint, const GLchar* name) {
    // Return stable synthetic locations for known direct renderer uniforms.
    if(!name) return -1; std::string n(name);
    if(n=="pixel_offset") return 0; if(n=="textured") return 1; if(n=="tcc") return 2; if(n=="tfx") return 3;
    if(n=="tex_alpha_scale") return 4; if(n=="fog_enable") return 5; if(n=="fog_colour") return 6;
    if(n=="alpha_test") return 7; if(n=="alpha_ref") return 8; if(n=="alpha_keep_failing") return 9;
    if(n=="tex_T0") return 10; if(n=="tex_T1") return 11;
    return 100; // unknown but accepted
}
static float g_uniforms[64*4] = {};
static float g_use_matrix = 0.0f;
static void set_u(GLint loc, int comp, float v){ if(loc>=0){ int i=loc*4+comp; if(i < (int)(sizeof(g_uniforms)/sizeof(g_uniforms[0]))) g_uniforms[i]=v; } }
void glUniform1i(GLint loc, GLint v) { set_u(loc,0,(float)v); }
void glUniform1f(GLint loc, GLfloat v) { set_u(loc,0,v); }
void glUniform2f(GLint loc, GLfloat a, GLfloat b) { set_u(loc,0,a); set_u(loc,1,b); }
void glUniform3f(GLint loc, GLfloat a, GLfloat b, GLfloat c) { set_u(loc,0,a); set_u(loc,1,b); set_u(loc,2,c); }
void glUniform4f(GLint loc, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { set_u(loc,0,a); set_u(loc,1,b); set_u(loc,2,c); set_u(loc,3,d); }
void glUniform1fv(GLint loc, GLsizei count, const GLfloat* v) { for(GLsizei i=0;i<count;i++) set_u(loc+i,0,v[i]); }
void glUniform2fv(GLint loc, GLsizei count, const GLfloat* v) { for(GLsizei i=0;i<count;i++){ set_u(loc+i,0,v[i*2+0]); set_u(loc+i,1,v[i*2+1]); } }
void glUniform3fv(GLint loc, GLsizei count, const GLfloat* v) { for(GLsizei i=0;i<count;i++){ set_u(loc+i,0,v[i*3+0]); set_u(loc+i,1,v[i*3+1]); set_u(loc+i,2,v[i*3+2]); } }
void glUniform4fv(GLint loc, GLsizei count, const GLfloat* v) { for(GLsizei i=0;i<count;i++){ set_u(loc+i,0,v[i*4+0]); set_u(loc+i,1,v[i*4+1]); set_u(loc+i,2,v[i*4+2]); set_u(loc+i,3,v[i*4+3]); } }
static float g_matrix4[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
void glUniformMatrix3fv(GLint, GLsizei count, GLboolean, const GLfloat* v) {
    if (count > 0 && v) {
        float m[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        m[0]=v[0]; m[1]=v[1]; m[2]=v[2];
        m[4]=v[3]; m[5]=v[4]; m[6]=v[5];
        m[8]=v[6]; m[9]=v[7]; m[10]=v[8];
        memcpy(g_matrix4, m, sizeof(m));
        g_use_matrix = 1.0f;
    }
}
void glUniformMatrix4fv(GLint loc, GLsizei count, GLboolean /*transpose*/, const GLfloat* v) {
    (void)loc;
    if (count > 0 && v) {
        memcpy(g_matrix4, v, sizeof(float)*16);
        g_use_matrix = 1.0f;
    }
}

static void apply_uniforms() {
    // loc 0=pixel_offset(vec2), 1=textured,2=tcc,3=tfx,4=tex_alpha_scale,5=fog_enable,6=fog_colour(vec3),7=alpha_test,8=alpha_ref,9=alpha_keep_failing
    float c0[4] = { g_uniforms[0*4+0], g_uniforms[0*4+1], 0, 0 };
    float c1b[4] = { g_uniforms[1*4+0], g_uniforms[2*4+0], g_uniforms[3*4+0], g_uniforms[4*4+0] };
    float c2b[4] = { g_uniforms[5*4+0], g_uniforms[7*4+0], g_uniforms[8*4+0], g_uniforms[9*4+0] };
    float c3b[4] = { g_uniforms[6*4+0], g_uniforms[6*4+1], g_uniforms[6*4+2], 0 };
    g().dev->SetVertexShaderConstantF(0, c0, 1);
    g().dev->SetPixelShaderConstantF(1, c1b, 1);
    g().dev->SetPixelShaderConstantF(2, c2b, 1);
    g().dev->SetPixelShaderConstantF(3, c3b, 1);
    /* matrix (c4-c7) + use_matrix flag (c8) */
    g().dev->SetVertexShaderConstantF(4, g_matrix4, 4);
    float c8[4] = { g_use_matrix, 0, 0, 0 };
    g().dev->SetVertexShaderConstantF(8, c8, 1);
}

struct Vtx { float x,y,z; float s,t,q; DWORD color; float fog; };
static void fill_vertex(Vtx& v, size_t idx) {
    v.x=v.y=v.z=0; v.s=v.t=0; v.q=1; v.color=0xFFFFFFFF; v.fog=0;
    for(int aidx=0;aidx<4;++aidx){
        if(!g().attribs[aidx].enabled) continue;
        const auto& at=g().attribs[aidx];
        const uint8_t* p = attrib_ptr(at, idx);
        if(!p) continue;
        if(aidx==0){ v.x=read_float_component(p,at.type,at.normalized); if(at.size>1) v.y=read_float_component(p+type_size(at.type),at.type,at.normalized); if(at.size>2) v.z=read_float_component(p+2*type_size(at.type),at.type,at.normalized); }
        else if(aidx==1){ v.s=read_float_component(p,at.type,at.normalized); if(at.size>1) v.t=read_float_component(p+type_size(at.type),at.type,at.normalized); if(at.size>2) v.q=read_float_component(p+2*type_size(at.type),at.type,at.normalized); }
        else if(aidx==2){
            if(at.type==openrac::gl::GL_UNSIGNED_BYTE && at.size>=4){ v.color = D3DCOLOR_ARGB(p[3],p[0],p[1],p[2]); }
            else { float r=read_float_component(p,at.type,at.normalized); float gg=at.size>1?read_float_component(p+type_size(at.type),at.type,at.normalized):0; float bb=at.size>2?read_float_component(p+2*type_size(at.type),at.type,at.normalized):0; float aa=at.size>3?read_float_component(p+3*type_size(at.type),at.type,at.normalized):1; float _a=aa<0?0:(aa>1?1:aa); float _r=r<0?0:(r>1?1:r); float _g=gg<0?0:(gg>1?1:gg); float _b=bb<0?0:(bb>1?1:bb); v.color=D3DCOLOR_ARGB((DWORD)(_a*255.0f+0.5f),(DWORD)(_r*255.0f+0.5f),(DWORD)(_g*255.0f+0.5f),(DWORD)(_b*255.0f+0.5f)); }
        }
        else if(aidx==3){ v.fog = read_float_component(p,at.type,at.normalized); }
    }
}
void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if(!ensure_device() || count <= 0) return;
    if(!ensure_program()) return;
    ProgramObject& prog = get_prog(g().current_program);
    g().dev->SetVertexShader(prog.vs);
    g().dev->SetPixelShader(prog.ps);
    apply_uniforms();
    TextureObject* _tt = find_tex(g().bound_texture);
    g().dev->SetTexture(0, _tt?_tt->tex:NULL);

    std::vector<Vtx> verts;
    if (mode == openrac::gl::GL_TRIANGLES) {
        verts.resize((size_t)count);
        for(GLsizei i=0;i<count;++i) fill_vertex(verts[(size_t)i], (size_t)(first+i));
    } else if (mode == openrac::gl::GL_TRIANGLE_STRIP) {
        for(GLsizei i=2;i<count;++i){ Vtx a; Vtx b; Vtx c; std::memset(&a,0,sizeof(a)); std::memset(&b,0,sizeof(b)); std::memset(&c,0,sizeof(c)); size_t i0=(size_t)first + (i-2); size_t i1v=(size_t)first + (i-1); size_t i2v=(size_t)first + i; if(i%2){ size_t t=i0;i0=i1v;i1v=t; } fill_vertex(a,i0); fill_vertex(b,i1v); fill_vertex(c,i2v); verts.push_back(a); verts.push_back(b); verts.push_back(c); }
    } else if (mode == openrac::gl::GL_TRIANGLE_FAN) {
        for(GLsizei i=2;i<count;++i){ Vtx a; Vtx b; Vtx c; std::memset(&a,0,sizeof(a)); std::memset(&b,0,sizeof(b)); std::memset(&c,0,sizeof(c)); fill_vertex(a,(size_t)first); fill_vertex(b,(size_t)first+i-1); fill_vertex(c,(size_t)first+i); verts.push_back(a); verts.push_back(b); verts.push_back(c); }
    } else {
        return;
    }
    if (verts.empty()) return;
    D3DVERTEXELEMENT9 decl[] = {
        {0, 0,  D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
        {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
        {0, 28, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1},
        D3DDECL_END()
    };
    IDirect3DVertexDeclaration9* vdecl = 0;
    if(FAILED(g().dev->CreateVertexDeclaration(decl, &vdecl)) || !vdecl) return;
    g().dev->SetVertexDeclaration(vdecl);
    g().dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(verts.size()/3), verts.data(), sizeof(Vtx));
    vdecl->Release();
}

void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if(!ensure_device() || count <= 0) return;
    std::vector<uint32_t> idx((size_t)count);
    const uint8_t* p = (const uint8_t*)indices;
    if (g().bound_element_array_buffer != 0) {
        BufferObject* _ib = find_buf(g().bound_element_array_buffer);
        if (!_ib) return;
        p = _ib->data.data() + reinterpret_cast<uintptr_t>(indices);
    }
    for (GLsizei i=0;i<count;++i) {
        if (type == openrac::gl::GL_UNSIGNED_SHORT) { uint16_t v; std::memcpy(&v,p+i*2,2); idx[i]=v; }
        else if (type == openrac::gl::GL_UNSIGNED_INT) { uint32_t v; std::memcpy(&v,p+i*4,4); idx[i]=v; }
        else { idx[i] = p[i]; }
    }
    // Expand to a triangle list and reuse DrawArrays-style emission.
    std::vector<Vtx> verts;
    verts.clear();
    if (mode == openrac::gl::GL_TRIANGLES) {
        verts.resize((size_t)count);
        for (GLsizei i=0;i<count;++i) fill_vertex(verts[(size_t)i], (size_t)idx[(size_t)i]);
    } else if (mode == openrac::gl::GL_TRIANGLE_STRIP) {
        for (GLsizei i=2;i<count;++i){ Vtx a; Vtx b; Vtx c; std::memset(&a,0,sizeof(a)); std::memset(&b,0,sizeof(b)); std::memset(&c,0,sizeof(c)); uint32_t i0=idx[i-2],i1v=idx[i-1],i2v=idx[i]; if(i%2){uint32_t t=i0;i0=i1v;i1v=t;} fill_vertex(a,i0); fill_vertex(b,i1v); fill_vertex(c,i2v); verts.push_back(a);verts.push_back(b);verts.push_back(c); }
    } else if (mode == openrac::gl::GL_TRIANGLE_FAN) {
        for (GLsizei i=2;i<count;++i){ Vtx a; Vtx b; Vtx c; std::memset(&a,0,sizeof(a)); std::memset(&b,0,sizeof(b)); std::memset(&c,0,sizeof(c)); fill_vertex(a,idx[0]); fill_vertex(b,idx[i-1]); fill_vertex(c,idx[i]); verts.push_back(a);verts.push_back(b);verts.push_back(c); }
    } else { return; }
    if (verts.empty()) return;
    if(!ensure_program()) return;
    ProgramObject& prog = get_prog(g().current_program);
    g().dev->SetVertexShader(prog.vs); g().dev->SetPixelShader(prog.ps); apply_uniforms();
    TextureObject* _tt2 = find_tex(g().bound_texture);
    g().dev->SetTexture(0, _tt2?_tt2->tex:NULL);
    D3DVERTEXELEMENT9 decl[] = {
        {0, 0,  D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
        {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
        {0, 28, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1},
        D3DDECL_END()
    };
    IDirect3DVertexDeclaration9* vdecl = 0;
    if(FAILED(g().dev->CreateVertexDeclaration(decl, &vdecl)) || !vdecl) return;
    g().dev->SetVertexDeclaration(vdecl);
    g().dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(verts.size()/3), verts.data(), sizeof(Vtx));
    vdecl->Release();
}

void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum, GLenum, void* data) {
    if(!data || width<=0 || height<=0) return;
    memset(data, 0, (size_t)width * (size_t)height * 4);
    if(!ensure_device()) return;

    /* Xbox 360: backbuffer is tiled in EDRAM. Resolve RT0 to a linear texture,
       then LockRect to read pixels. (No GetRenderTargetData on XDK D3D9.) */
    IDirect3DTexture9* linear = 0;
    HRESULT hr = g().dev->CreateTexture((UINT)g().width, (UINT)g().height, 1, 0,
        D3DFMT_LIN_A8R8G8B8, D3DPOOL_DEFAULT, &linear, NULL);
    if (FAILED(hr) || !linear) {
        dbg("CreateTexture(linear) failed for readback");
        return;
    }

    g().dev->Resolve(D3DRESOLVE_RENDERTARGET0, NULL, linear, NULL, 0, 0, NULL, 1.0f, 0, NULL);

    D3DLOCKED_RECT lr;
    if (SUCCEEDED(linear->LockRect(0, &lr, NULL, D3DLOCK_READONLY))) {
        uint8_t* out = (uint8_t*)data;
        for (int row = 0; row < height; ++row) {
            /* glReadPixels origin is bottom-left; D3D texture origin is top-left. */
            int src_y = (g().height - 1) - (y + row);
            if (src_y < 0 || src_y >= g().height) continue;
            for (int col = 0; col < width; ++col) {
                int src_x = x + col;
                if (src_x < 0 || src_x >= g().width) continue;
                const uint8_t* src = (const uint8_t*)lr.pBits + (size_t)src_y * lr.Pitch + (size_t)src_x * 4;
                size_t dst_i = ((size_t)row * (size_t)width + (size_t)col) * 4;
                /* Xbox 360 is big-endian: LIN_A8R8G8B8 bytes in memory are [A,R,G,B]. */
                out[dst_i + 0] = src[1]; /* R */
                out[dst_i + 1] = src[2]; /* G */
                out[dst_i + 2] = src[3]; /* B */
                out[dst_i + 3] = src[0]; /* A */
            }
        }
        linear->UnlockRect(0);
    } else {
        dbg("LockRect failed for readback");
    }
    linear->Release();
}

void glFinish() { if(g().dev) g().dev->BlockUntilIdle(); }
void glFlush() {}
void glGenFramebuffers(GLsizei n, GLuint* ids) { for(GLsizei i=0;i<n;++i) ids[i]=g().next_id++; }
void glBindFramebuffer(GLenum, GLuint) {}
void glFramebufferTexture2D(GLenum,GLenum,GLenum,GLuint,GLint) {}
void glFramebufferRenderbuffer(GLenum,GLenum,GLenum,GLuint) {}
void glDeleteFramebuffers(GLsizei, const GLuint*) {}
GLenum glCheckFramebufferStatus(GLenum) { return openrac::gl::GL_FRAMEBUFFER_COMPLETE; }
void glGenRenderbuffers(GLsizei n, GLuint* ids) { for(GLsizei i=0;i<n;++i) ids[i]=g().next_id++; }
void glBindRenderbuffer(GLenum, GLuint) {}
void glRenderbufferStorage(GLenum, GLenum, GLsizei, GLsizei) {}
void glDeleteRenderbuffers(GLsizei, const GLuint*) {}
void glDrawBuffers(GLsizei, const GLenum*) {}
void glReadBuffer(GLenum) {}
void glGetIntegerv(GLenum, GLint* data) { if(data) *data=0; }
void glGetFloatv(GLenum, GLfloat* data) { if(data) *data=0.0f; }
void glGetBooleanv(GLenum, GLboolean* data) { if(data) *data=openrac::gl::GL_FALSE; }
GLboolean glIsEnabled(GLenum) { return openrac::gl::GL_FALSE; }



void glGenSamplers(GLsizei n, GLuint* s){ for(GLsizei i=0;i<n;i++) s[i]=g().next_id++; }
void glDeleteSamplers(GLsizei, const GLuint*){}
void glBindSampler(GLuint, GLuint){}
void glSamplerParameteri(GLuint, GLenum, GLint){}
void glBlendColor(GLfloat rr, GLfloat gg, GLfloat bb, GLfloat aa){
    if(!ensure_device()) return;
    float _r=rr<0?0:(rr>1?1:rr); float _g=gg<0?0:(gg>1?1:gg); float _b=bb<0?0:(bb>1?1:bb); float _a=aa<0?0:(aa>1?1:aa);
    g().dev->SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB((DWORD)(_a*255.0f+0.5f),(DWORD)(_r*255.0f+0.5f),(DWORD)(_g*255.0f+0.5f),(DWORD)(_b*255.0f+0.5f)));
}
void glCopyTexSubImage2D(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei){ /* TODO: StretchRect/Resolve path */ }

static DWORD stencil_op(GLenum o){
    if (o == openrac::gl::GL_KEEP) return D3DSTENCILOP_KEEP;
    if (o == openrac::gl::GL_ZERO) return D3DSTENCILOP_ZERO;
    if (o == openrac::gl::GL_INCR_WRAP) return D3DSTENCILOP_INCR;
    if (o == openrac::gl::GL_DECR_WRAP) return D3DSTENCILOP_DECR;
    /* GL_REPLACE/GL_INCR/GL_DECR/GL_INVERT not all present in minimal gl.h; default safe */
    return D3DSTENCILOP_KEEP;
}
void glStencilFunc(GLenum func, GLint ref, GLuint mask) {
    if(!ensure_device()) return;
    g().dev->SetRenderState(D3DRS_STENCILENABLE, TRUE);
    g().dev->SetRenderState(D3DRS_STENCILFUNC, d3d_cmp(func));
    g().dev->SetRenderState(D3DRS_STENCILREF, (DWORD)ref);
    g().dev->SetRenderState(D3DRS_STENCILMASK, (DWORD)mask);
}
void glStencilOpSeparate(GLenum face, GLenum sfail, GLenum dpfail, GLenum dppass) {
    (void)face; if(!ensure_device()) return;
    g().dev->SetRenderState(D3DRS_STENCILFAIL, stencil_op(sfail));
    g().dev->SetRenderState(D3DRS_STENCILZFAIL, stencil_op(dpfail));
    g().dev->SetRenderState(D3DRS_STENCILPASS, stencil_op(dppass));
}
void glStencilMask(GLuint mask) { if(!ensure_device()) return; g().dev->SetRenderState(D3DRS_STENCILWRITEMASK, (DWORD)mask); }
void glTexParameterf(GLenum target, GLenum pname, GLfloat param) { glTexParameteri(target, pname, (GLint)param); }
void glGenerateMipmap(GLenum target) { (void)target; }
const GLubyte* glGetStringi(GLenum name, GLuint index) { (void)name; (void)index; return (const GLubyte*)""; }
void glPolygonMode(GLenum face, GLenum mode) { (void)face; (void)mode; }
void glGetShaderiv(GLuint shader, GLenum pname, GLint *params) { (void)shader; (void)pname; if(params) *params = 1; }
void glGetProgramiv(GLuint program, GLenum pname, GLint *params) { (void)program; (void)pname; if(params) *params = 1; }
void glGetShaderInfoLog(GLuint shader, GLsizei size, GLsizei *length, GLchar *log) { (void)shader; if(length)*length=0; if(log&&size>0) log[0]=0; }
void glGetProgramInfoLog(GLuint program, GLsizei size, GLsizei *length, GLchar *log) { (void)program; if(length)*length=0; if(log&&size>0) log[0]=0; }
void glDrawArraysInstanced(GLenum mode, GLint first, GLsizei count, GLsizei instances) { (void)instances; glDrawArrays(mode, first, count); }
void glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instances) { (void)instances; glDrawElements(mode, count, type, indices); }
void glVertexAttribDivisor(GLuint index, GLuint divisor) { (void)index; (void)divisor; }
void glUniform1ui(GLint location, GLuint v0) { glUniform1i(location, (GLint)v0); }
void glBindBufferBase(GLenum target, GLuint index, GLuint buffer) { (void)target; (void)index; (void)buffer; }
void glUniformBlockBinding(GLuint program, GLuint block, GLuint binding) { (void)program; (void)block; (void)binding; }
GLuint glGetUniformBlockIndex(GLuint program, const GLchar *name) { (void)program; (void)name; return 0; }
void glTexBuffer(GLenum target, GLenum internal_format, GLuint buffer) { (void)target; (void)internal_format; (void)buffer; }
void glProgramBinary(GLuint program, GLenum format, const void *binary, GLsizei length) { (void)program; (void)format; (void)binary; (void)length; }
void glGetProgramBinary(GLuint program, GLsizei size, GLsizei *length, GLenum *format, void *binary) { (void)program; (void)size; if(length)*length=0; if(format)*format=0; (void)binary; }
void glProgramParameteri(GLuint program, GLenum pname, GLint value) { (void)program; (void)pname; (void)value; }
void glMemoryBarrier(GLbitfield barriers) { (void)barriers; }
void glDispatchCompute(GLuint x, GLuint y, GLuint z) { (void)x; (void)y; (void)z; }
void glInvalidateFramebuffer(GLenum target, GLsizei count, const GLenum *attachments) { (void)target; (void)count; (void)attachments; }
void glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask, GLenum filter) {
    (void)sx0;(void)sy0;(void)sx1;(void)sy1;(void)dx0;(void)dy0;(void)dx1;(void)dy1;(void)mask;(void)filter;
}
void glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h) { (void)samples; glRenderbufferStorage(target, format, w, h); }
void glRenderbufferStorageMultisampleEXT(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h) { glRenderbufferStorageMultisample(target,samples,format,w,h); }
void glFramebufferTexture2DMultisampleEXT(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level, GLsizei samples) { (void)samples; glFramebufferTexture2D(target,attachment,textarget,texture,level); }
void glCompressedTexImage2D(GLenum target, GLint level, GLenum format, GLsizei w, GLsizei h, GLint border, GLsizei size, const void *pixels) { (void)target;(void)level;(void)format;(void)w;(void)h;(void)border;(void)size;(void)pixels; }
void glCompressedTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLsizei size, const void *pixels) { (void)target;(void)level;(void)x;(void)y;(void)w;(void)h;(void)format;(void)size;(void)pixels; }
} // namespace d3d9_gl_impl

namespace openrac { namespace gl {
PFN_glActiveTexture glActiveTexture = 0;
PFN_glAttachShader glAttachShader = 0;
PFN_glBindAttribLocation glBindAttribLocation = 0;
PFN_glBindBuffer glBindBuffer = 0;
PFN_glBindFramebuffer glBindFramebuffer = 0;
PFN_glBindRenderbuffer glBindRenderbuffer = 0;
PFN_glBindTexture glBindTexture = 0;
PFN_glBindVertexArray glBindVertexArray = 0;
PFN_glBlendEquation glBlendEquation = 0;
PFN_glBlendFuncSeparate glBlendFuncSeparate = 0;
PFN_glBufferData glBufferData = 0;
PFN_glBufferSubData glBufferSubData = 0;
PFN_glCheckFramebufferStatus glCheckFramebufferStatus = 0;
PFN_glClear glClear = 0;
PFN_glClearColor glClearColor = 0;
PFN_glClearDepth glClearDepth = 0;
PFN_glClearStencil glClearStencil = 0;
PFN_glColorMask glColorMask = 0;
PFN_glCompileShader glCompileShader = 0;
PFN_glCreateProgram glCreateProgram = 0;
PFN_glCreateShader glCreateShader = 0;
PFN_glCullFace glCullFace = 0;
PFN_glDeleteBuffers glDeleteBuffers = 0;
PFN_glDeleteFramebuffers glDeleteFramebuffers = 0;
PFN_glDeleteProgram glDeleteProgram = 0;
PFN_glDeleteRenderbuffers glDeleteRenderbuffers = 0;
PFN_glDeleteShader glDeleteShader = 0;
PFN_glDeleteTextures glDeleteTextures = 0;
PFN_glDeleteVertexArrays glDeleteVertexArrays = 0;
PFN_glDepthFunc glDepthFunc = 0;
PFN_glDepthMask glDepthMask = 0;
PFN_glDisable glDisable = 0;
PFN_glDrawArrays glDrawArrays = 0;
PFN_glDrawElements glDrawElements = 0;
PFN_glEnable glEnable = 0;
PFN_glEnableVertexAttribArray glEnableVertexAttribArray = 0;
PFN_glFinish glFinish = 0;
PFN_glFramebufferRenderbuffer glFramebufferRenderbuffer = 0;
PFN_glFramebufferTexture2D glFramebufferTexture2D = 0;
PFN_glFrontFace glFrontFace = 0;
PFN_glGenBuffers glGenBuffers = 0;
PFN_glGenFramebuffers glGenFramebuffers = 0;
PFN_glGenRenderbuffers glGenRenderbuffers = 0;
PFN_glGenTextures glGenTextures = 0;
PFN_glGenVertexArrays glGenVertexArrays = 0;
PFN_glGetError glGetError = 0;
PFN_glGetFloatv glGetFloatv = 0;
PFN_glGetIntegerv glGetIntegerv = 0;
PFN_glGetString glGetString = 0;
PFN_glGetUniformLocation glGetUniformLocation = 0;
PFN_glLinkProgram glLinkProgram = 0;
PFN_glPixelStorei glPixelStorei = 0;
PFN_glReadPixels glReadPixels = 0;
PFN_glRenderbufferStorage glRenderbufferStorage = 0;
PFN_glScissor glScissor = 0;
PFN_glShaderSource glShaderSource = 0;
PFN_glTexImage2D glTexImage2D = 0;
PFN_glTexParameteri glTexParameteri = 0;
PFN_glTexSubImage2D glTexSubImage2D = 0;
PFN_glUniform1f glUniform1f = 0;
PFN_glUniform1i glUniform1i = 0;
PFN_glUniform2f glUniform2f = 0;
PFN_glUniform3f glUniform3f = 0;
PFN_glUniform4f glUniform4f = 0;
PFN_glUniform4fv glUniform4fv = 0;
PFN_glUniformMatrix4fv glUniformMatrix4fv = 0;
PFN_glUseProgram glUseProgram = 0;
PFN_glVertexAttribIPointer glVertexAttribIPointer = 0;
PFN_glVertexAttribPointer glVertexAttribPointer = 0;
PFN_glViewport glViewport = 0;


PFN_glGenSamplers glGenSamplers = 0;
PFN_glDeleteSamplers glDeleteSamplers = 0;
PFN_glBindSampler glBindSampler = 0;
PFN_glSamplerParameteri glSamplerParameteri = 0;
PFN_glBlendColor glBlendColor = 0;
PFN_glCopyTexSubImage2D glCopyTexSubImage2D = 0;
PFN_glStencilFunc glStencilFunc = 0;
PFN_glStencilOpSeparate glStencilOpSeparate = 0;
PFN_glStencilMask glStencilMask = 0;
PFN_glTexParameterf glTexParameterf = 0;
PFN_glGenerateMipmap glGenerateMipmap = 0;
PFN_glGetStringi glGetStringi = 0;
PFN_glPolygonMode glPolygonMode = 0;
PFN_glGetShaderiv glGetShaderiv = 0;
PFN_glGetProgramiv glGetProgramiv = 0;
PFN_glGetShaderInfoLog glGetShaderInfoLog = 0;
PFN_glGetProgramInfoLog glGetProgramInfoLog = 0;
PFN_glDrawArraysInstanced glDrawArraysInstanced = 0;
PFN_glDrawElementsInstanced glDrawElementsInstanced = 0;
PFN_glVertexAttribDivisor glVertexAttribDivisor = 0;
PFN_glUniform1ui glUniform1ui = 0;
PFN_glBindBufferBase glBindBufferBase = 0;
PFN_glUniformBlockBinding glUniformBlockBinding = 0;
PFN_glGetUniformBlockIndex glGetUniformBlockIndex = 0;
PFN_glTexBuffer glTexBuffer = 0;
PFN_glProgramBinary glProgramBinary = 0;
PFN_glGetProgramBinary glGetProgramBinary = 0;
PFN_glProgramParameteri glProgramParameteri = 0;
PFN_glMemoryBarrier glMemoryBarrier = 0;
PFN_glDispatchCompute glDispatchCompute = 0;
PFN_glInvalidateFramebuffer glInvalidateFramebuffer = 0;
PFN_glBlitFramebuffer glBlitFramebuffer = 0;
PFN_glRenderbufferStorageMultisample glRenderbufferStorageMultisample = 0;
PFN_glRenderbufferStorageMultisampleEXT glRenderbufferStorageMultisampleEXT = 0;
PFN_glFramebufferTexture2DMultisampleEXT glFramebufferTexture2DMultisampleEXT = 0;
PFN_glCompressedTexImage2D glCompressedTexImage2D = 0;
PFN_glCompressedTexSubImage2D glCompressedTexSubImage2D = 0;


void bind_d3d9_pfn() {
  glActiveTexture = &d3d9_gl_impl::glActiveTexture;
  glAttachShader = &d3d9_gl_impl::glAttachShader;
  glBindAttribLocation = &d3d9_gl_impl::glBindAttribLocation;
  glBindBuffer = &d3d9_gl_impl::glBindBuffer;
  glBindFramebuffer = &d3d9_gl_impl::glBindFramebuffer;
  glBindRenderbuffer = &d3d9_gl_impl::glBindRenderbuffer;
  glBindTexture = &d3d9_gl_impl::glBindTexture;
  glBindVertexArray = &d3d9_gl_impl::glBindVertexArray;
  glBlendEquation = &d3d9_gl_impl::glBlendEquation;
  glBlendFuncSeparate = &d3d9_gl_impl::glBlendFuncSeparate;
  glBufferData = &d3d9_gl_impl::glBufferData;
  glBufferSubData = &d3d9_gl_impl::glBufferSubData;
  glCheckFramebufferStatus = &d3d9_gl_impl::glCheckFramebufferStatus;
  glClear = &d3d9_gl_impl::glClear;
  glClearColor = &d3d9_gl_impl::glClearColor;
  glClearDepth = &d3d9_gl_impl::glClearDepth;
  glClearStencil = &d3d9_gl_impl::glClearStencil;
  glColorMask = &d3d9_gl_impl::glColorMask;
  glCompileShader = &d3d9_gl_impl::glCompileShader;
  glCreateProgram = &d3d9_gl_impl::glCreateProgram;
  glCreateShader = &d3d9_gl_impl::glCreateShader;
  glCullFace = &d3d9_gl_impl::glCullFace;
  glDeleteBuffers = &d3d9_gl_impl::glDeleteBuffers;
  glDeleteFramebuffers = &d3d9_gl_impl::glDeleteFramebuffers;
  glDeleteProgram = &d3d9_gl_impl::glDeleteProgram;
  glDeleteRenderbuffers = &d3d9_gl_impl::glDeleteRenderbuffers;
  glDeleteShader = &d3d9_gl_impl::glDeleteShader;
  glDeleteTextures = &d3d9_gl_impl::glDeleteTextures;
  glDeleteVertexArrays = &d3d9_gl_impl::glDeleteVertexArrays;
  glDepthFunc = &d3d9_gl_impl::glDepthFunc;
  glDepthMask = &d3d9_gl_impl::glDepthMask;
  glDisable = &d3d9_gl_impl::glDisable;
  glDrawArrays = &d3d9_gl_impl::glDrawArrays;
  glDrawElements = &d3d9_gl_impl::glDrawElements;
  glEnable = &d3d9_gl_impl::glEnable;
  glEnableVertexAttribArray = &d3d9_gl_impl::glEnableVertexAttribArray;
  glFinish = &d3d9_gl_impl::glFinish;
  glFramebufferRenderbuffer = &d3d9_gl_impl::glFramebufferRenderbuffer;
  glFramebufferTexture2D = &d3d9_gl_impl::glFramebufferTexture2D;
  glFrontFace = &d3d9_gl_impl::glFrontFace;
  glGenBuffers = &d3d9_gl_impl::glGenBuffers;
  glGenFramebuffers = &d3d9_gl_impl::glGenFramebuffers;
  glGenRenderbuffers = &d3d9_gl_impl::glGenRenderbuffers;
  glGenTextures = &d3d9_gl_impl::glGenTextures;
  glGenVertexArrays = &d3d9_gl_impl::glGenVertexArrays;
  glGetError = &d3d9_gl_impl::glGetError;
  glGetFloatv = &d3d9_gl_impl::glGetFloatv;
  glGetIntegerv = &d3d9_gl_impl::glGetIntegerv;
  glGetString = &d3d9_gl_impl::glGetString;
  glGetUniformLocation = &d3d9_gl_impl::glGetUniformLocation;
  glLinkProgram = &d3d9_gl_impl::glLinkProgram;
  glPixelStorei = &d3d9_gl_impl::glPixelStorei;
  glReadPixels = &d3d9_gl_impl::glReadPixels;
  glRenderbufferStorage = &d3d9_gl_impl::glRenderbufferStorage;
  glScissor = &d3d9_gl_impl::glScissor;
  glShaderSource = &d3d9_gl_impl::glShaderSource;
  glTexImage2D = &d3d9_gl_impl::glTexImage2D;
  glTexParameteri = &d3d9_gl_impl::glTexParameteri;
  glTexSubImage2D = &d3d9_gl_impl::glTexSubImage2D;
  glUniform1f = &d3d9_gl_impl::glUniform1f;
  glUniform1i = &d3d9_gl_impl::glUniform1i;
  glUniform2f = &d3d9_gl_impl::glUniform2f;
  glUniform3f = &d3d9_gl_impl::glUniform3f;
  glUniform4f = &d3d9_gl_impl::glUniform4f;
  glUniform4fv = &d3d9_gl_impl::glUniform4fv;
  glUniformMatrix4fv = &d3d9_gl_impl::glUniformMatrix4fv;
  glUseProgram = &d3d9_gl_impl::glUseProgram;
  glVertexAttribIPointer = &d3d9_gl_impl::glVertexAttribIPointer;
  glVertexAttribPointer = &d3d9_gl_impl::glVertexAttribPointer;
  glGenSamplers = &d3d9_gl_impl::glGenSamplers;
  glDeleteSamplers = &d3d9_gl_impl::glDeleteSamplers;
  glBindSampler = &d3d9_gl_impl::glBindSampler;
  glSamplerParameteri = &d3d9_gl_impl::glSamplerParameteri;
  glBlendColor = &d3d9_gl_impl::glBlendColor;
  glCopyTexSubImage2D = &d3d9_gl_impl::glCopyTexSubImage2D;
  glStencilFunc = &d3d9_gl_impl::glStencilFunc;
  glStencilOpSeparate = &d3d9_gl_impl::glStencilOpSeparate;
  glStencilMask = &d3d9_gl_impl::glStencilMask;
  glTexParameterf = &d3d9_gl_impl::glTexParameterf;
  glGenerateMipmap = &d3d9_gl_impl::glGenerateMipmap;
  glGetStringi = &d3d9_gl_impl::glGetStringi;
  glPolygonMode = &d3d9_gl_impl::glPolygonMode;
  glGetShaderiv = &d3d9_gl_impl::glGetShaderiv;
  glGetProgramiv = &d3d9_gl_impl::glGetProgramiv;
  glGetShaderInfoLog = &d3d9_gl_impl::glGetShaderInfoLog;
  glGetProgramInfoLog = &d3d9_gl_impl::glGetProgramInfoLog;
  glDrawArraysInstanced = &d3d9_gl_impl::glDrawArraysInstanced;
  glDrawElementsInstanced = &d3d9_gl_impl::glDrawElementsInstanced;
  glVertexAttribDivisor = &d3d9_gl_impl::glVertexAttribDivisor;
  glUniform1ui = &d3d9_gl_impl::glUniform1ui;
  glBindBufferBase = &d3d9_gl_impl::glBindBufferBase;
  glUniformBlockBinding = &d3d9_gl_impl::glUniformBlockBinding;
  glGetUniformBlockIndex = &d3d9_gl_impl::glGetUniformBlockIndex;
  glTexBuffer = &d3d9_gl_impl::glTexBuffer;
  glProgramBinary = &d3d9_gl_impl::glProgramBinary;
  glGetProgramBinary = &d3d9_gl_impl::glGetProgramBinary;
  glProgramParameteri = &d3d9_gl_impl::glProgramParameteri;
  glMemoryBarrier = &d3d9_gl_impl::glMemoryBarrier;
  glDispatchCompute = &d3d9_gl_impl::glDispatchCompute;
  glInvalidateFramebuffer = &d3d9_gl_impl::glInvalidateFramebuffer;
  glBlitFramebuffer = &d3d9_gl_impl::glBlitFramebuffer;
  glRenderbufferStorageMultisample = &d3d9_gl_impl::glRenderbufferStorageMultisample;
  glRenderbufferStorageMultisampleEXT = &d3d9_gl_impl::glRenderbufferStorageMultisampleEXT;
  glFramebufferTexture2DMultisampleEXT = &d3d9_gl_impl::glFramebufferTexture2DMultisampleEXT;
  glCompressedTexImage2D = &d3d9_gl_impl::glCompressedTexImage2D;
  glCompressedTexSubImage2D = &d3d9_gl_impl::glCompressedTexSubImage2D;
  glViewport = &d3d9_gl_impl::glViewport;
}
} } // namespace openrac::gl

