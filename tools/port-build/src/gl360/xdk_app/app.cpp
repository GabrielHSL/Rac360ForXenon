#include "app.h"
#include "../d3d9_gl.h"
#include "../gltf_load_360.h"
#include "../xdk_file_360.h"
#include "../xdk_texture.h"
#include "../xdk_placements.h"
#include "../xdk_font.h"
#include "../xdk_time.h"
#include "../xdk_input.h"
#include "../xdk_audio.h"
#include "../xdk_movie.h"
#include "../xdk_level_scene.h"
#include "../xdk_game_host.h"
#include "../xdk_menu_draw.h"
#include "../xdk_decomp_bridge.h"
#include "../xdk_audio.h"
#include "renderer/gl/gl.h"

#ifdef _XBOX
#include <xtl.h>
#endif
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>
#include <map>

namespace xdkapp {
using namespace openrac::gl;

static void logmsg(const char* msg) {
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\openrac_d3d9.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD w = 0; WriteFile(f, msg, (DWORD)strlen(msg), &w, NULL);
        WriteFile(f, "\r\n", 2, &w, NULL); CloseHandle(f);
    }
#else
    printf("%s\n", msg);
#endif
}

struct DrawItem {
    std::vector<float> base; /* x,y,z,s,t,q,r,g,b,a in world-normalized space */
    std::vector<unsigned short> ibo;
    GLuint vbo;
    GLuint ebo;
    GLuint tex;
    bool alpha_blend;
    bool sky;
    DrawItem(): vbo(0), ebo(0), tex(0), alpha_blend(false), sky(false) {}
};

struct World {
    std::vector<DrawItem> items;
    float cx, cy, cz, scale;
    bool loaded;
    int level;
    float hero_x, hero_y, hero_z;
    bool has_hero;
    World(): cx(0),cy(0),cz(0),scale(1),loaded(false),level(-1),hero_x(0),hero_y(0),hero_z(0),has_hero(false) {}
};

enum AppState { STATE_BOOT, STATE_SPLASH, STATE_INTRO, STATE_TITLE, STATE_LOADING, STATE_INGAME };

static World g_world;
static xdklevel::Scene g_xscene;
static bool g_use_xscene = false;
static float g_cam_yaw = 0.0f;
static float g_cam_pitch = 0.15f;
static float g_cam_dist = 1.0f;
static float g_cam_x = 0.0f;
static float g_cam_y = 0.0f;
static float g_cam_z = 0.0f;
static AppState g_state = STATE_BOOT;
static int g_state_frames = 0;
static int g_selected_level = 0;

static void apply_mat4(const float m[16], float& x, float& y, float& z) {
    float ix=x, iy=y, iz=z;
    x = m[0]*ix + m[4]*iy + m[8]*iz  + m[12];
    y = m[1]*ix + m[5]*iy + m[9]*iz  + m[13];
    z = m[2]*ix + m[6]*iy + m[10]*iz + m[14];
}

static void build_item(const gltf360::Mesh& m, float tcx,float tcy,float tcz,float tsc, const float* mat4, DrawItem& it) {
    it.base.resize(m.verts.size()*10);
    for(size_t i=0;i<m.verts.size();i++){ const gltf360::Vertex& v=m.verts[i]; float* d=&it.base[i*10];
        float x=v.x, y=v.y, z=v.z;
        if (mat4) apply_mat4(mat4, x,y,z);
        d[0]=(x-tcx)*tsc; d[1]=(y-tcy)*tsc; d[2]=(z-tcz)*tsc;
        d[3]=v.u; d[4]=v.v; d[5]=v.w; d[6]=v.r; d[7]=v.g; d[8]=v.b; d[9]=v.a; }
    it.ibo = m.indices;
    if (it.vbo) { glDeleteBuffers(1,&it.vbo); it.vbo=0; }
    if (it.ebo) { glDeleteBuffers(1,&it.ebo); it.ebo=0; }
    glGenBuffers(1,&it.vbo); glGenBuffers(1,&it.ebo);
    glBindBuffer(GL_ARRAY_BUFFER,it.vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(it.base.size()*sizeof(float)),&it.base[0],GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,it.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(it.ibo.size()*sizeof(unsigned short)),&it.ibo[0],GL_STATIC_DRAW);
    it.alpha_blend = m.alpha_blend;
    if (it.tex == 0 && !m.texture_uri.empty()) {
        it.tex = xdktex::load_png_rgba(m.texture_uri.c_str(), 0, 0);
    }
}

static void draw_item(const DrawItem& it, const float* viewproj /*16 floats, col-major not used; we do CPU transform*/) {
    if (it.base.empty() || it.ibo.empty() || !it.vbo || !it.ebo) return;
    (void)viewproj;
    /* CPU transform: build temp VBO with camera+projection baked */
    /* Caller already filled a global temp; but simpler: transform in place into temp vector */
}

static void draw_item_transformed(const DrawItem& it, float cam_x, float cam_y, float cam_z, float yaw, float pitch, float aspect) {
    if (it.base.empty() || it.ibo.empty() || !it.vbo || !it.ebo) return;
    static std::vector<float> tmp;
    tmp.resize(it.base.size());
    float ca=(float)cos(yaw), sa=(float)sin(yaw);
    float cp=(float)cos(pitch), sp=(float)sin(pitch);
    const float fov = 1.0f / (float)tan(60.0f * 3.14159265f / 360.0f);
    const float nearp = 0.02f, farp = 50.0f;
    for (size_t i=0;i+9<it.base.size(); i+=10) {
        float x = it.base[i+0];
        float y = it.base[i+1];
        float z = it.base[i+2];
        if (!it.sky) { x -= cam_x; y -= cam_y; z -= cam_z; }
        /* yaw around Y (world up in our normalized space is Y?) keep Y up */
        float x1=x*ca + z*sa;
        float z1=-x*sa + z*ca;
        /* pitch around X */
        float y2=y*cp - z1*sp;
        float z2=y*sp + z1*cp;
        /* move forward from camera */
        z2 = z2 + 0.35f;
        /* perspective projection (CPU) -> clip-like for pass-through shader */
        float px = x1 * (fov / aspect);
        float py = y2 * fov;
        /* depth mapped to 0..1 range for D3D9 */
        float pz = (z2 - nearp) / (farp - nearp);
        if (pz < 0.0f) pz = 0.0f; if (pz > 1.0f) pz = 1.0f;
        /* perspective divide approximation: scale by 1/z */
        float w = z2; if (w < 0.03f) w = 0.03f;
        tmp[i+0]=px / w; tmp[i+1]=py / w; tmp[i+2]=pz;
        tmp[i+3]=it.base[i+3]; tmp[i+4]=it.base[i+4]; tmp[i+5]=it.base[i+5];
        tmp[i+6]=it.base[i+6]; tmp[i+7]=it.base[i+7]; tmp[i+8]=it.base[i+8]; tmp[i+9]=it.base[i+9];
    }
    glBindBuffer(GL_ARRAY_BUFFER,it.vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(tmp.size()*sizeof(float)),&tmp[0],GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,it.ebo);
    const GLsizei stride = 10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    if (it.alpha_blend) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else {
        glDisable(GL_BLEND);
    }
    if (it.tex != 0) {
        glBindTexture(GL_TEXTURE_2D, it.tex);
        glUniform1f(glGetUniformLocation(0,"textured"),1.0f);
        glUniform1f(glGetUniformLocation(0,"tcc"),1.0f);
        glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
        glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    } else {
        glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
        glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
        glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
        glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    }
    glDrawElements(GL_TRIANGLES,(GLsizei)it.ibo.size(),GL_UNSIGNED_SHORT,(const void*)0);
}

App::App() : running_(false) {}
App::~App() { shutdown(); }

static void present_loading_frame(const Config& cfg, float r, float g, float b) {
    glViewport(0,0,cfg.width,cfg.height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glClearColor(r,g,b,1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    char line[64]; sprintf(line, "LOADING LEVEL %02d...", g_selected_level);
    xdkfont::draw_text(80, 320, 3.0f, 1.0f, 1.0f, 1.0f, 1.0f, line, cfg.width, cfg.height);
    glDisable(GL_BLEND);
    glFinish();
    openrac::d3d9_gl::present();
}

bool App::init(const Config& cfg) {
    cfg_ = cfg;
    openrac::d3d9_gl::set_screen(cfg_.width, cfg_.height);
    logmsg("xdkapp: init");
    xdktime::init();
    xdkinput::init();
    xdkaudio::init();
    xdkfont::init();
    /* J6: game-host skeleton (original runtime integration point). */
    {
        xdkgame::Config gc;
        gc.game_root = cfg_.level_root;
        gc.region = "pal";
        gc.boot_level = cfg_.start_level;
        xdkgame::init(gc);
        xdkaudio::set_master_volume(g_opt_music ? 1.0f : 0.0f);
    }
    running_ = true;
    g_selected_level = cfg_.start_level;
    g_state = STATE_TITLE;
    g_state_frames = 0;
    logmsg("xdkapp: init done (title)");
    return true;
}

static std::string level_dir(const Config& cfg, int level) {
    char buf[32]; sprintf(buf, "level_%02d", level);
    return std::string(cfg.level_root) + "\\" + buf;
}

bool App::init_world(int level) {
    g_world = World();
    g_use_xscene = false;
    g_xscene = xdklevel::Scene();
    g_world.level = level;
    std::string dir = level_dir(cfg_, level);
    char msg[256]; sprintf(msg, "xdkapp: loading %s", dir.c_str()); logmsg(msg);

    /* Preferred path: manifest-aware loader (OpenRAC export). */
    {
        xdklevel::LoadLimits lim;
        /* Safe limits (console stability): keep small for now. */
        lim.max_tfrags = 12; lim.max_ties = 8; lim.max_shrubs = 8; lim.max_mobys = 0; lim.max_total_items = 40;
        char err[256]; err[0]=0;
        if (xdklevel::load_level_ex(cfg_.level_root, level, g_xscene, lim, err, sizeof(err))) {
            g_use_xscene = true;
            g_world.loaded = true;
            /* Place camera near level center in pretransformed space. */
            g_cam_x = 0.0f; g_cam_y = 0.0f; g_cam_z = -0.8f;
            g_cam_yaw = 0.0f; g_cam_pitch = 0.20f;
            sprintf(msg, "xdkapp: xdk_level_scene loaded level %d items=%u", level, (unsigned)g_xscene.items.size());
            logmsg(msg);
            return true;
        } else {
            sprintf(msg, "xdkapp: xdk_level_scene failed: %s (falling back)", err); logmsg(msg);
        }
    }

    std::vector<std::string> files;
    files.push_back(dir + "\\terrain.glb");
    files.push_back(dir + "\\sky.glb");
    /* static world geometry (tfrags are world-space) */
    {
        std::vector<std::string> tfrags = xdk360::list_files((dir + "\\tfrags").c_str(), ".glb");
        for (size_t i=0;i<tfrags.size() && i<60;i++) files.push_back(tfrags[i]);
    }

    /* First pass: load terrain to establish bounds */
    std::vector<gltf360::Mesh> terrainMeshes;
    {
        char err[256]; err[0]=0;
        gltf360::load_meshes(files[0].c_str(), terrainMeshes, err, sizeof(err));
    }
    if (terrainMeshes.empty()) { logmsg("xdkapp: no terrain"); return false; }
    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for (size_t mi=0; mi<terrainMeshes.size(); mi++) {
        const gltf360::Mesh& tm = terrainMeshes[mi];
        for (size_t i=0;i<tm.verts.size();i++){ const gltf360::Vertex& v=tm.verts[i];
            if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
            if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z; }
    }
    g_world.cx=(minx+maxx)*0.5f; g_world.cy=(miny+maxy)*0.5f; g_world.cz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext<1e-3f) ext=1.0f; g_world.scale = 1.8f/ext;

    /* add terrain (already loaded) */
    for (size_t k=0;k<terrainMeshes.size();k++) {
        if (terrainMeshes[k].verts.empty()) continue;
        DrawItem it; build_item(terrainMeshes[k], g_world.cx,g_world.cy,g_world.cz,g_world.scale, NULL, it);
        g_world.items.push_back(it);
    }
    for (size_t i=1;i<files.size();i++) {
        std::vector<gltf360::Mesh> part; char err[256]; err[0]=0;
        bool ok = gltf360::load_meshes(files[i].c_str(), part, err, sizeof(err));
        if (ok) {
            bool isSky = (files[i].find("sky.glb") != std::string::npos);
            for (size_t k=0;k<part.size();k++) {
                if (part[k].verts.empty()) continue;
                DrawItem it; build_item(part[k], g_world.cx,g_world.cy,g_world.cz,g_world.scale, NULL, it);
                it.sky = isSky;
                g_world.items.push_back(it);
            }
        }
        if (i==1 || (i%25)==0) { sprintf(msg, "xdkapp: %u/%u %s (%u items)", (unsigned)i, (unsigned)files.size(), ok?"ok":"fail", (unsigned)g_world.items.size()); logmsg(msg); }
    }
    if (g_world.items.empty()) { logmsg("xdkapp: no items"); return false; }

    /* placements: ties/shrubs instanced at world matrices */
    xdklevel::LevelPlacements pl;
    if (xdklevel::load_placements((dir + "\\placements.json").c_str(), pl)) {
        sprintf(msg, "xdkapp: placements ties=%u shrubs=%u", (unsigned)pl.ties.size(), (unsigned)pl.shrubs.size()); logmsg(msg);
        std::map<int, std::vector<gltf360::Mesh> > tieCache;
        std::map<int, std::vector<gltf360::Mesh> > shrubCache;

        for (size_t i=0;i<pl.ties.size() && i<30;i++) {
            int cls = pl.ties[i].cls;
            std::map<int, std::vector<gltf360::Mesh> >::iterator itc = tieCache.find(cls);
            if (itc == tieCache.end()) {
                char pth[256]; sprintf(pth, "%s\\ties\\tie_%d.glb", dir.c_str(), cls);
                std::vector<gltf360::Mesh> part; char err[256]; err[0]=0;
                gltf360::load_meshes(pth, part, err, sizeof(err));
                tieCache[cls] = part;
                itc = tieCache.find(cls);
            }
            const std::vector<gltf360::Mesh>& part = itc->second;
            for (size_t k=0;k<part.size();k++) {
                if (part[k].verts.empty()) continue;
                DrawItem it; build_item(part[k], g_world.cx,g_world.cy,g_world.cz,g_world.scale, pl.ties[i].matrix, it);
                g_world.items.push_back(it);
            }
        }

        for (size_t i=0;i<pl.shrubs.size() && i<20;i++) {
            int cls = pl.shrubs[i].cls;
            std::map<int, std::vector<gltf360::Mesh> >::iterator itc = shrubCache.find(cls);
            if (itc == shrubCache.end()) {
                std::vector<gltf360::Mesh> part; char err[256]; err[0]=0;
                char pth[256]; sprintf(pth, "%s\\shrubs\\shrub_%d.glb", dir.c_str(), cls);
                if (!gltf360::load_meshes(pth, part, err, sizeof(err))) {
                    char pth2[256]; sprintf(pth2, "%s\\shrubs\\billboard_%d.glb", dir.c_str(), cls);
                    gltf360::load_meshes(pth2, part, err, sizeof(err));
                }
                shrubCache[cls] = part;
                itc = shrubCache.find(cls);
            }
            const std::vector<gltf360::Mesh>& part = itc->second;
            for (size_t k=0;k<part.size();k++) {
                if (part[k].verts.empty()) continue;
                DrawItem it; build_item(part[k], g_world.cx,g_world.cy,g_world.cz,g_world.scale, pl.shrubs[i].matrix, it);
                g_world.items.push_back(it);
            }
        }

        /* mobys (static placement render) */
        std::map<int, std::vector<gltf360::Mesh> > mobyCache;
        int mobyLoaded = 0;
        for (size_t i=0;i<pl.mobys.size() && i<10;i++) {
            int cls = pl.mobys[i].cls;
            std::map<int, std::vector<gltf360::Mesh> >::iterator itc = mobyCache.find(cls);
            if (itc == mobyCache.end()) {
                std::vector<gltf360::Mesh> part; char err[256]; err[0]=0;
                char pth[256]; sprintf(pth, "%s\\mobys\\moby_%d.glb", dir.c_str(), cls);
                gltf360::load_meshes(pth, part, err, sizeof(err));
                mobyCache[cls] = part;
                itc = mobyCache.find(cls);
            }
            const std::vector<gltf360::Mesh>& part = itc->second;
            for (size_t k=0;k<part.size();k++) {
                if (part[k].verts.empty()) continue;
                DrawItem it; build_item(part[k], g_world.cx,g_world.cy,g_world.cz,g_world.scale, pl.mobys[i].matrix, it);
                g_world.items.push_back(it);
                mobyLoaded++;
            }
        }
        sprintf(msg, "xdkapp: mobys placed=%u classes=%u", (unsigned)mobyLoaded, (unsigned)mobyCache.size()); logmsg(msg);

        /* hero spawn (moby class 0) */
        for (size_t i=0;i<pl.mobys.size();i++) {
            if (pl.mobys[i].cls == 0) {
                g_world.hero_x = (pl.mobys[i].matrix[12] - g_world.cx) * g_world.scale;
                g_world.hero_y = (pl.mobys[i].matrix[13] - g_world.cy) * g_world.scale;
                g_world.hero_z = (pl.mobys[i].matrix[14] - g_world.cz) * g_world.scale;
                g_world.has_hero = true;
                sprintf(msg, "xdkapp: hero spawn at %.3f %.3f %.3f (norm)", g_world.hero_x, g_world.hero_y, g_world.hero_z);
                logmsg(msg);
                break;
            }
        }
    } else {
        logmsg("xdkapp: no placements.json");
    }
    g_world.loaded = true;
    if (g_world.has_hero) {
        g_cam_x = g_world.hero_x;
        g_cam_y = g_world.hero_y;
        g_cam_z = g_world.hero_z;
    } else {
        g_cam_x = 0.0f; g_cam_y = 0.0f; g_cam_z = 0.0f;
    }
    g_cam_yaw = 0.0f;
    g_cam_pitch = 0.20f;
    sprintf(msg, "xdkapp: level %d ready (%u draw items)", level, (unsigned)g_world.items.size()); logmsg(msg);
    return true;
}

static xdkinput::PadState g_pad_prev;

void App::handle_input() {
    xdkinput::PadState pad;
    xdkinput::poll(0, pad);
    if (!pad.connected) { g_pad_prev = pad; return; }

    bool a = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_A);
    bool start = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_START);
    bool left = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_LEFT);
    bool right = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_RIGHT);
    bool bHeld = (pad.buttons & xdkinput::PAD_B) != 0;

    if (g_state == STATE_BOOT || g_state == STATE_SPLASH || g_state == STATE_INTRO) {
        if (a || start) {
            xdkgame::native_enter_main_menu();
            g_state = STATE_TITLE;
            g_state_frames = 0;
        }
    } else if (g_state == STATE_TITLE) {
        MenuInput mi;
        mi.up = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_UP) ? 1 : 0;
        mi.down = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_DOWN) ? 1 : 0;
        mi.left = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_LEFT) ? 1 : 0;
        mi.right = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_DPAD_RIGHT) ? 1 : 0;
        mi.a = a ? 1 : 0;
        mi.b = xdkinput::pressed(pad, g_pad_prev, xdkinput::PAD_B) ? 1 : 0;
        mi.start = start ? 1 : 0;
        int music_before = g_opt_music;
        /* Level select remains app-owned for now (debug/dev convenience). */
        if (g_menu_page == MENU_PAGE_MAIN) {
            if (mi.right) g_selected_level++;
            if (mi.left) { if (g_selected_level>0) g_selected_level--; }
        }
        decomp_menu_handle_input(mi);
        if (g_opt_music != music_before) xdkaudio::set_master_volume(g_opt_music ? 1.0f : 0.0f);
        if (g_menu_action_new_game) {
            g_menu_action_new_game = 0;
            xdkgame::native_new_game(g_selected_level);
            g_state = STATE_LOADING;
            g_state_frames = 0;
        }
    } else if (g_state == STATE_INGAME) {
        /* right stick: look */
        g_cam_yaw += pad.rx * 0.035f;
        g_cam_pitch += pad.ry * 0.025f;
        if (g_cam_pitch > 1.2f) g_cam_pitch = 1.2f;
        if (g_cam_pitch < -1.2f) g_cam_pitch = -1.2f;
        /* left stick: move on XZ plane */
        float ca = (float)cos(g_cam_yaw), sa = (float)sin(g_cam_yaw);
        float move = 0.01f;
        g_cam_x += (pad.lx * ca + pad.ly * sa) * move;
        g_cam_z += (-pad.lx * sa + pad.ly * ca) * move;
        if (start) { xdkgame::notify_title(); g_state = STATE_TITLE; g_state_frames = 0; }
        if (right) { g_selected_level = g_world.level + 1; g_state = STATE_LOADING; g_state_frames = 0; }
        if (left) { if (g_world.level>0) { g_selected_level = g_world.level - 1; g_state = STATE_LOADING; g_state_frames = 0; } }
        if (bHeld) {
            if (g_use_xscene) { g_cam_x = 0.0f; g_cam_y = 0.0f; g_cam_z = -0.8f; g_cam_yaw = 0.0f; g_cam_pitch = 0.20f; }
            else { g_cam_x = g_world.hero_x; g_cam_y = g_world.hero_y; g_cam_z = g_world.hero_z; }
        }
    }

    g_pad_prev = pad;
}

void App::frame(float /*dt*/) {
    float aspect = (float)cfg_.width / (float)(cfg_.height > 0 ? cfg_.height : 1);
    bool ingame3d = false; /* disabled: console crash in 3D render path */
    if (ingame3d && g_use_xscene) {
        xdklevel::Camera cam;
        cam.pos[0] = g_cam_x; cam.pos[1] = g_cam_y; cam.pos[2] = g_cam_z;
        cam.target[0] = g_cam_x + sinf(g_cam_yaw) * cosf(g_cam_pitch);
        cam.target[1] = g_cam_y + sinf(g_cam_pitch);
        cam.target[2] = g_cam_z + cosf(g_cam_yaw) * cosf(g_cam_pitch);
        cam.up[0]=0; cam.up[1]=1; cam.up[2]=0;
        cam.fov_y_deg = 60.0f; cam.aspect = aspect; cam.znear = 0.01f; cam.zfar = 20.0f;
        xdklevel::render_scene(g_xscene, cam, cfg_.width, cfg_.height);
    } else if (g_use_xscene) {
        /* Safe fallback: no 3D draw (render path crashes on console). */
        glViewport(0,0,cfg_.width,cfg_.height);
        glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(0.05f,0.08f,0.12f,1.0f); glClearDepth(1.0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    } else {
        glViewport(0,0,cfg_.width,cfg_.height);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
        glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glUniform2f(glGetUniformLocation(0,"pixel_offset"),0.0f,0.0f);
        glUniform1f(glGetUniformLocation(0,"fog_enable"),0.0f);
        glUniform3f(glGetUniformLocation(0,"fog_colour"),0.0f,0.0f,0.0f);
        glUniform1f(glGetUniformLocation(0,"alpha_test"),0.0f);
        glUniform1f(glGetUniformLocation(0,"alpha_ref"),0.0f);
        glUniform1f(glGetUniformLocation(0,"alpha_keep_failing"),0.0f);
        glUniform1i(glGetUniformLocation(0,"tex_T0"),0);
        glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        for (size_t mi=0; mi<g_world.items.size(); mi++) {
            const bool isSky = g_world.items[mi].sky;
            if (isSky) glDepthMask(GL_FALSE);
            draw_item_transformed(g_world.items[mi], g_cam_x, g_cam_y, g_cam_z, g_cam_yaw, g_cam_pitch, aspect);
            if (isSky) glDepthMask(GL_TRUE);
        }
    }

    /* HUD (debug in-game only) */
    if (g_state == STATE_INGAME) {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        char hud[160];
        unsigned itemCount = g_use_xscene ? (unsigned)g_xscene.items.size() : (unsigned)g_world.items.size();
        const xdkgame::Status& gs = xdkgame::status();
        sprintf(hud, "LEVEL %02d ITEMS %u  GM=%d MS=%d", g_selected_level, itemCount, (int)gs.boot_state, (int)gs.module_count);
        xdkfont::draw_text(20, 20, 1.8f, 1.0f, 1.0f, 0.6f, 1.0f, hud, cfg_.width, cfg_.height);
        xdkfont::draw_text(20, 42, 1.5f, 0.8f, 0.8f, 0.8f, 1.0f, "LS:MOVE RS:LOOK  DPAD:LEVEL  START:TITLE  B:RESET CAM", cfg_.width, cfg_.height);
        xdkfont::draw_text(20, 64, 1.2f, 0.95f, 0.55f, 0.25f, 1.0f, "3D world render disabled (console crash) - input/flow active", cfg_.width, cfg_.height);
        glDisable(GL_BLEND);
    }

    glFinish();
    openrac::d3d9_gl::present();
}

static void draw_boot_screen(const Config& cfg, int frame_no) {
    glViewport(0,0,cfg.width,cfg.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    float t = (float)frame_no / 180.0f;
    float a = 1.0f;
    if (t < 0.15f) a = t / 0.15f;
    else if (t > 0.85f) a = (1.0f - t) / 0.15f;
    if (a < 0) a = 0; if (a > 1) a = 1;
    /* Minimal legal/boot text (real logo art assets not bundled). */
    xdkfont::draw_text(220, 260, 2.2f, 0.95f, 0.95f, 0.95f, a, "Sony Computer Entertainment America", cfg.width, cfg.height);
    xdkfont::draw_text(320, 320, 1.6f, 0.80f, 0.80f, 0.80f, a, "presents", cfg.width, cfg.height);
    xdkfont::draw_text(300, 390, 1.8f, 0.90f, 0.90f, 0.90f, a, "An Insomniac Games Production", cfg.width, cfg.height);
    glDisable(GL_BLEND);
    glFinish();
    openrac::d3d9_gl::present();
}

/* 0=not opened, 1=played, 2=skipped by user */
static int play_movie_file(const Config& cfg, const char* path) {
    xdkmovie::Player player;
    if (!player.open_pss(path, 0)) return 0;
    logmsg("xdkapp: movie open");

    /* Push audio in capped chunks (avoid huge upfront queue). */
    const int16_t* audio = player.audio_samples();
    size_t audio_count = player.audio_sample_count();
    size_t audio_frames_total = audio_count / 2;
    size_t audio_pos = 0;
    const size_t audio_chunk_frames = 4096;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    float verts[] = {
        -1,  1, 0,  0,0,0,  1,1,1,1,
         1,  1, 0,  1,0,0,  1,1,1,1,
         1, -1, 0,  1,1,0,  1,1,1,1,
        -1, -1, 0,  0,1,0,  1,1,1,1,
    };
    unsigned short idx[] = {0,1,2, 0,2,3};
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo); glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)sizeof(verts),verts,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)sizeof(idx),idx,GL_STATIC_DRAW);

    xdkmovie::Frame f;
    int frame_no = 0;
    while (player.next_frame(f)) {
        /* skip on input */
        xdkinput::PadState pad; xdkinput::poll(0, pad);
        if (pad.connected && (pad.buttons & (xdkinput::PAD_A | xdkinput::PAD_START | xdkinput::PAD_B))) {
            glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
            if (tex) glDeleteTextures(1,&tex);
            logmsg("xdkapp: movie skipped");
            return 2;
        }

        /* Stream audio a bit ahead of video. */
        if (audio && audio_pos < audio_frames_total) {
            double fps = player.fps(); if (fps <= 0) fps = 30.0;
            size_t target = (size_t)(((double)(frame_no + 30) / fps) * 48000.0); /* ~1s ahead */
            if (target > audio_frames_total) target = audio_frames_total;
            while (audio_pos < target) {
                size_t n = target - audio_pos;
                if (n > audio_chunk_frames) n = audio_chunk_frames;
                xdkaudio::push_pcm16(audio + audio_pos*2, (int)n);
                audio_pos += n;
            }
        }

        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f.width, f.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, f.rgba);

        glViewport(0,0,cfg.width,cfg.height);
        glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glDisable(GL_BLEND);

        glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
        const GLsizei stride = 10*sizeof(float);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
        glBindTexture(GL_TEXTURE_2D, tex);
        glUniform1f(glGetUniformLocation(0,"textured"),1.0f);
        glUniform1f(glGetUniformLocation(0,"tcc"),1.0f);
        glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
        glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,(const void*)0);
        glFinish();
        openrac::d3d9_gl::present();

        frame_no++;
        double fps = player.fps();
        if (fps <= 0) fps = 30.0;
        xdktime::sleep_ms((uint32_t)(1000.0 / fps));
        xdkaudio::pump();
    }

    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
    if (tex) glDeleteTextures(1,&tex);
    logmsg("xdkapp: movie end");
    return 1;
}

static void draw_title_screen(const Config& cfg, int frame_no) {
    glViewport(0,0,cfg.width,cfg.height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    float t = (float)frame_no * 0.02f;
    float pulse = 0.04f + 0.03f * (float)sin(t);
    glClearColor(0.02f, 0.03f, 0.08f + pulse, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    /* Logo-style title */
    xdkfont::draw_text(140, 110, 4.8f, 1.0f, 0.86f, 0.18f, 1.0f, "RATCHET & CLANK", cfg.width, cfg.height);
    xdkfont::draw_text(260, 175, 1.6f, 0.80f, 0.80f, 0.85f, 1.0f, "PAL  -  Xbox 360 Port", cfg.width, cfg.height);

    /* Menu panel */
    float selA = 0.85f + 0.15f * (float)sin(t*2.0f);
    xdkfont::draw_text(180, 300, 2.4f, 1.0f, 0.95f, 0.55f, selA, "> New Game", cfg.width, cfg.height);
    xdkfont::draw_text(180, 345, 2.0f, 0.75f, 0.75f, 0.75f, 1.0f, "  Level Select (DPAD L/R)", cfg.width, cfg.height);
    char line[128];
    sprintf(line, "  Planet/Level: %02d", g_selected_level);
    xdkfont::draw_text(180, 380, 1.8f, 0.70f, 0.80f, 0.95f, 1.0f, line, cfg.width, cfg.height);

    /* Buttons hint */
    xdkfont::draw_text(180, 470, 1.5f, 0.90f, 0.90f, 0.90f, 1.0f, "A / START  -  Play", cfg.width, cfg.height);
    xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, "DPAD       -  Select level", cfg.width, cfg.height);
    xdkfont::draw_text(180, 530, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, "B          -  (in game) reset camera", cfg.width, cfg.height);

    glDisable(GL_BLEND);
    glFinish();
    openrac::d3d9_gl::present();
}

void App::run() {
    logmsg("xdkapp: run");
    /* TEMP SAFE MODE: skip intro movie playback (movie path caused hard console shutdown). */
    g_state = STATE_TITLE;
    g_state_frames = 0;
    g_selected_level = cfg_.start_level;
    xdkgame::notify_movies_done();
    xdkgame::native_enter_main_menu();
    logmsg("xdkapp: SAFE MODE -> TITLE (intro skipped)");
    int frame_no = 0;
    while (running_) {
        handle_input();
        if (g_state == STATE_BOOT || g_state == STATE_SPLASH) {
            /* Fallback only (normally unused). */
            draw_boot_screen(cfg_, g_state_frames);
            g_state_frames++;
            xdkinput::PadState pad; xdkinput::poll(0, pad);
            bool skip = pad.connected && (pad.buttons & (xdkinput::PAD_A | xdkinput::PAD_START | xdkinput::PAD_B));
            if (g_state_frames > 120 || skip) {
                g_state = STATE_INTRO;
                g_state_frames = 0;
                logmsg("xdkapp: state -> INTRO");
            }
        } else if (g_state == STATE_INTRO) {
            /* Step 2: play pre-rendered intro videos (OMV1) with sound. */
            logmsg("xdkapp: INTRO begin");
            {
                /* R&C1 PAL boot movies: start_level() uses DiscTable.alt when pal_mode!=0
                 * (decomp bmain.c). alt/start_movies_alt: 88127,106464,116289,128890 */
                const char* slots[][3] = {
                    { "game:\\movies\\start_movies_alt_0.omv", "game:\\movies\\start_movies_alt_0.pss", NULL },
                    { "game:\\movies\\start_movies_alt_1.omv", "game:\\movies\\start_movies_alt_1.pss", NULL },
                    { "game:\\movies\\start_movies_alt_2.omv", "game:\\movies\\start_movies_alt_2.pss", NULL },
                    { "game:\\movies\\start_movies_alt_3.omv", "game:\\movies\\start_movies_alt_3.pss", NULL },
                };
                bool played_any = false;
                bool skipped = false;
                for (int si=0; si<4 && !skipped; si++) {
                    for (int ci=0; ci<2 && slots[si][ci]; ci++) {
                        char m[256]; sprintf(m, "xdkapp: try movie %s", slots[si][ci]); logmsg(m);
                        int r = play_movie_file(cfg_, slots[si][ci]);
                        sprintf(m, "xdkapp: movie result %d", r); logmsg(m);
                        if (r == 2) { skipped = true; played_any = true; break; }
                        if (r == 1) { played_any = true; break; }
                    }
                }
                if (!played_any) logmsg("xdkapp: no intro movies found (skipping)");
            }
            xdkgame::notify_movies_done();
            xdkgame::native_enter_main_menu();
            g_state = STATE_TITLE;
            g_state_frames = 0;
            logmsg("xdkapp: state -> TITLE");
        } else if (g_state == STATE_TITLE) {
            /* J6e: load real level scene as title background (game visuals). */
            if (!g_world.loaded || g_world.level != g_selected_level) {
                init_world(g_selected_level);
                logmsg("xdkapp: title world init done");
            }
            bool title3d = false; /* disabled: console freeze/black screen */
            if (title3d && g_use_xscene && !g_xscene.items.empty()) {
                if (g_state_frames == 0) logmsg("xdkapp: title render start");
                float t = (float)g_state_frames * 0.003f;
                xdklevel::Camera cam;
                cam.pos[0] = sinf(t) * 0.8f; cam.pos[1] = 0.15f; cam.pos[2] = -0.8f + cosf(t) * 0.3f;
                cam.target[0] = 0.0f; cam.target[1] = 0.0f; cam.target[2] = 0.2f;
                cam.up[0]=0; cam.up[1]=1; cam.up[2]=0;
                cam.fov_y_deg = 60.0f; cam.aspect = (float)cfg_.width/(float)(cfg_.height>0?cfg_.height:1);
                cam.znear = 0.01f; cam.zfar = 20.0f;
                xdklevel::render_scene(g_xscene, cam, cfg_.width, cfg_.height);
                if (g_state_frames == 0) logmsg("xdkapp: title render_scene ok");
                /* dim + menu overlay */
                glDisable(GL_DEPTH_TEST);
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                float dimv[] = {
                    -1, 1,0, 0,0,0, 0,0,0,0.50f,
                     1, 1,0, 1,0,0, 0,0,0,0.50f,
                     1,-1,0, 1,1,0, 0,0,0,0.50f,
                    -1,-1,0, 0,1,0, 0,0,0,0.50f,
                };
                unsigned short dimi[] = {0,1,2,0,2,3};
                GLuint dv=0,de=0; glGenBuffers(1,&dv); glGenBuffers(1,&de);
                glBindBuffer(GL_ARRAY_BUFFER,dv); glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)sizeof(dimv),dimv,GL_DYNAMIC_DRAW);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,de); glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)sizeof(dimi),dimi,GL_DYNAMIC_DRAW);
                const GLsizei stride=10*sizeof(float);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
                glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
                glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
                glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
                glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
                glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
                glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,(const void*)0);
                glDeleteBuffers(1,&dv); glDeleteBuffers(1,&de);
                /* menu text (driven by decomp state) */
                float pulse = 0.85f + 0.15f * (float)sin((float)g_state_frames*0.04f);
                (void)pulse;
                xdkfont::draw_text(140, 110, 4.8f, 1.0f, 0.86f, 0.18f, 1.0f, "RATCHET & CLANK", cfg_.width, cfg_.height);
                xdkfont::draw_text(260, 175, 1.6f, 0.85f, 0.85f, 0.90f, 1.0f, "PAL  -  Xbox 360", cfg_.width, cfg_.height);
                xdkmenu::draw_from_decomp_state(cfg_.width, cfg_.height);
                char line[128]; sprintf(line, "Level Select: %02d (DPAD)", g_selected_level);
                xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, line, cfg_.width, cfg_.height);
                glDisable(GL_BLEND);
                glFinish();
                openrac::d3d9_gl::present();
            } else {
                /* Safe 2D title: keeps decomp menu flow but avoids 3D render hang. */
                glDisable(GL_SCISSOR_TEST);
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                glDisable(GL_DEPTH_TEST);
                glClearColor(0.04f, 0.06f, 0.12f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                xdkfont::draw_text(140, 110, 4.8f, 1.0f, 0.86f, 0.18f, 1.0f, "RATCHET & CLANK", cfg_.width, cfg_.height);
                xdkfont::draw_text(260, 175, 1.6f, 0.85f, 0.85f, 0.90f, 1.0f, "PAL  -  Xbox 360", cfg_.width, cfg_.height);
                xdkmenu::draw_from_decomp_state(cfg_.width, cfg_.height);
                char line[128]; sprintf(line, "Level Select: %02d (DPAD)", g_selected_level);
                xdkfont::draw_text(180, 500, 1.4f, 0.65f, 0.65f, 0.65f, 1.0f, line, cfg_.width, cfg_.height);
                glDisable(GL_BLEND);
                glFinish();
                openrac::d3d9_gl::present();
            }
            g_state_frames++;
            /* No auto-load in normal mode; wait for user input (A/START). */
        } else if (g_state == STATE_LOADING) {
            present_loading_frame(cfg_, 0.05f, 0.08f, 0.15f);
            char msg[64]; sprintf(msg, "xdkapp: loading level %d", g_selected_level); logmsg(msg);
            if (g_selected_level != g_world.level) {
                if (!init_world(g_selected_level)) {
                    /* failed to load: go back to title */
                    logmsg("xdkapp: level load failed, back to title");
                    xdkgame::notify_title();
                    g_state = STATE_TITLE;
                    g_state_frames = 0;
                    frame_no++;
                    continue;
                }
            }
            xdkgame::notify_level_loaded(g_selected_level);
            g_state = STATE_INGAME;
            logmsg("xdkapp: state -> INGAME");
        } else { /* INGAME */
            frame(1.0f/60.0f);
        }
        xdkgame::tick(1.0f/60.0f);
        frame_no++;
        if (frame_no==1 || frame_no%300==0) { char msg[64]; sprintf(msg, "xdkapp: frame %d state=%d level=%d", frame_no, (int)g_state, g_world.level); logmsg(msg); }
        xdkaudio::pump();
        xdktime::sleep_ms(16);
    }
}

void App::shutdown() {
    xdkgame::shutdown();
    xdkaudio::shutdown();
    g_world = World();
}

} // namespace xdkapp
