#include "xdk_level_scene.h"
#include "gltf_load_360.h"
#include "xdk_fs.h"
#include "xdk_texture.h"
#include "xdk_log.h"
#include "xdk_placements.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <map>

namespace xdklevel {
using namespace openrac::gl;

static void set_err(char* err, int errsz, const char* msg) { if (err && errsz>0) { strncpy(err,msg,errsz-1); err[errsz-1]=0; } }

static void mat_identity(float m[16]) {
    m[0]=1;m[1]=0;m[2]=0;m[3]=0; m[4]=0;m[5]=1;m[6]=0;m[7]=0; m[8]=0;m[9]=0;m[10]=1;m[11]=0; m[12]=0;m[13]=0;m[14]=0;m[15]=1;
}
static void mat_mul(const float a[16], const float b[16], float out[16]) { /* out = a*b */
    float r[16];
    for(int c=0;c<4;c++) for(int row=0;row<4;row++) {
        r[c*4+row] = a[0*4+row]*b[c*4+0] + a[1*4+row]*b[c*4+1] + a[2*4+row]*b[c*4+2] + a[3*4+row]*b[c*4+3];
    }
    memcpy(out,r,sizeof(r));
}

static void build_frame_matrix(float tcx,float tcy,float tcz,float tsc, float out[16]) {
    /* matches pretransform: x' = x*ca + z*sa; y' = y*0.7 - z*0.2; z' = (-x*sa + z*ca)*0.3 + 0.5
       where x=(vx-tcx)*tsc etc. */
    float ca=0.866f, sa=0.5f;
    mat_identity(out);
    /* column-major matrix M such that M * (vx,vy,vz,1) gives (x',y',z',1) */
    /* after translate/scale: X=(vx-tcx)*tsc, Y=(vy-tcy)*tsc, Z=(vz-tcz)*tsc */
    /* x' = X*ca + Z*sa */
    /* y' = Y*0.7 - Z*0.2 */
    /* z' = -X*sa*0.3 + Z*ca*0.3 + 0.5 */
    out[0] = tsc*ca;      out[1] = 0.0f;        out[2] = tsc*(-sa*0.3f); out[3]=0;
    out[4] = 0.0f;        out[5] = tsc*0.7f;    out[6] = 0.0f;           out[7]=0;
    out[8] = tsc*sa;      out[9] = tsc*(-0.2f); out[10]= tsc*(ca*0.3f);  out[11]=0;
    /* translation: apply to (-tcx,-tcy,-tcz)*tsc */
    float tx=-tcx*tsc, ty=-tcy*tsc, tz=-tcz*tsc;
    out[12] = tx*ca + tz*sa;
    out[13] = ty*0.7f - tz*0.2f;
    out[14] = (-tx*sa + tz*ca)*0.3f + 0.5f;
    out[15] = 1.0f;
}

static void build_item(const gltf360::Mesh& m,
                       float tcx,float tcy,float tcz,float tsc,
                       bool pretransform,
                       DrawItem& out) {
    out.verts.clear(); out.indices.clear(); out.texture = 0;
    out.verts.resize(m.verts.size());
    float ca=0.866f, sa=0.5f;
    for(size_t i=0;i<m.verts.size();i++) {
        const gltf360::Vertex& v = m.verts[i];
        xdkdrawbridge::Vertex dv;
        if (pretransform) {
            float x=(v.x-tcx)*tsc, y=(v.y-tcy)*tsc, z=(v.z-tcz)*tsc;
            dv.x = x*ca + z*sa;
            dv.y = y*0.7f - z*0.2f;
            dv.z = (-x*sa + z*ca)*0.3f + 0.5f;
        } else {
            dv.x = v.x; dv.y = v.y; dv.z = v.z;
        }
        dv.s=v.u; dv.t=v.v; dv.q=v.w;
        dv.r=v.r; dv.g=v.g; dv.b=v.b; dv.a=v.a;
        out.verts[i] = dv;
    }
    out.indices = m.indices;
    if (!m.texture_uri.empty()) out.texture = xdktex::load_png_rgba(m.texture_uri.c_str(), 0, 0);
    out.state = gs360::DrawState360();
    out.state.tex.enabled = (out.texture != 0);
    out.state.tex.tcc = out.texture ? 1 : 0;
    out.state.tex.tfx = 0;
    out.state.tex.alpha_scale = 1.0f;
    out.state.blend.mode = m.alpha_blend ? gs360::BLEND_MIX : gs360::BLEND_OPAQUE;
    out.state.depth.enable = true;
    out.state.depth.write = !m.alpha_blend;
    out.state.depth.func = openrac::gl::GL_LEQUAL;
    if (pretransform) mat_identity(out.model);
}

static bool load_one(const std::string& path, float tcx,float tcy,float tcz,float tsc, bool pretransform, Scene& scene) {
    gltf360::Mesh m; char err[256]; err[0]=0;
    if (!gltf360::load_first_mesh(path.c_str(), m, err, sizeof(err))) return false;
    if (m.verts.empty() || m.indices.empty()) return false;
    DrawItem it;
    build_item(m, tcx,tcy,tcz,tsc, pretransform, it);
    if (!it.verts.empty() && !it.indices.empty()) scene.items.push_back(it);
    return true;
}

static void append_dir_glbs(const std::string& dir, size_t limit, std::vector<std::string>& out) {
    std::vector<std::string> files = xdkfs::list_files(dir.c_str(), ".glb");
    for (size_t i=0;i<files.size() && i<limit;i++) out.push_back(files[i]);
}

struct Manifest {
    std::string terrain;
    std::string sky_mesh;
    std::map<int, std::string> tie_mesh;
    std::map<int, std::string> shrub_mesh;
    std::map<int, std::string> moby_mesh;
    bool loaded;
    Manifest(): loaded(false) {}
};

static bool read_text_file(const char* path, std::string& out) {
    std::vector<unsigned char> bytes;
    if (!xdkfs::read_all(path, bytes)) return false;
    out.assign((const char*)&bytes[0], bytes.size());
    return true;
}

static const char* skip_ws(const char* p){ while(p && *p && (unsigned char)*p<=32) p++; return p; }

static bool parse_json_string(const char*& p, std::string& out) {
    p = skip_ws(p);
    if (!p || *p != '"') return false;
    p++;
    out.clear();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) { p++; out.push_back(*p++); }
        else out.push_back(*p++);
    }
    if (*p != '"') return false;
    p++;
    return true;
}

static const char* find_key_pos(const std::string& s, const char* key) {
    std::string pat = std::string("\"") + key + "\"";
    return strstr(s.c_str(), pat.c_str());
}

static bool parse_string_field(const std::string& s, const char* key, std::string& out) {
    const char* p = find_key_pos(s, key);
    if (!p) return false;
    p = strchr(p, ':'); if (!p) return false; p++;
    return parse_json_string(p, out);
}

/* Parse "sky": { ... "mesh": "..." ... } */
static bool parse_sky_mesh(const std::string& s, std::string& out) {
    const char* p = find_key_pos(s, "sky");
    if (!p) return false;
    p = strchr(p, ':'); if (!p) return false; p++;
    p = skip_ws(p);
    if (!p || *p != '{') return false;
    const char* end = strchr(p, '}');
    if (!end) return false;
    std::string obj(p, end - p + 1);
    return parse_string_field(obj, "mesh", out);
}

/* Parse class map: "tie": { "2020": { "mesh": "ties/tie_2020.glb" }, ... } */
static void parse_class_map(const std::string& obj, std::map<int,std::string>& out) {
    const char* p = obj.c_str();
    while (*p) {
        const char* q = strchr(p, '"');
        if (!q) break;
        const char* keyStart = q+1;
        const char* keyEnd = strchr(keyStart, '"');
        if (!keyEnd) break;
        std::string key(keyStart, keyEnd - keyStart);
        p = keyEnd + 1;
        p = skip_ws(p);
        if (*p != ':') continue;
        p++; p = skip_ws(p);
        if (*p != '{') continue;
        /* find matching brace for this object */
        int depth = 0; const char* objStart = p;
        while (*p) {
            if (*p == '{') depth++;
            else if (*p == '}') { depth--; if (depth == 0) { p++; break; } }
            else if (*p == '"') { p++; while(*p && *p!='"'){ if(*p=='\\'&&p[1]) p++; p++; } }
            if (*p) p++;
        }
        std::string valObj(objStart, p - objStart);
        char* e=NULL; long id = strtol(key.c_str(), &e, 10);
        if (e && *e == 0) {
            std::string mesh;
            if (parse_string_field(valObj, "mesh", mesh) && !mesh.empty()) {
                out[(int)id] = mesh;
            }
        }
        /* p already advanced */
    }
}

static bool parse_manifest(const std::string& ldir, Manifest& m) {
    std::string text;
    if (!read_text_file((ldir + "\\manifest.json").c_str(), text)) return false;
    m.loaded = true;
    parse_string_field(text, "terrain", m.terrain);
    parse_sky_mesh(text, m.sky_mesh);
    /* locate classes block */
    const char* classes = find_key_pos(text, "classes");
    if (classes) {
        const char* p = strchr(classes, ':'); if (p) p++; p = skip_ws(p);
        if (p && *p == '{') {
            /* extract sub-objects for tie/shrub/moby */
            const char* kinds[3] = {"tie","shrub","moby"};
            std::map<int,std::string>* maps[3] = {&m.tie_mesh, &m.shrub_mesh, &m.moby_mesh};
            for (int k=0;k<3;k++) {
                const char* kp = find_key_pos(std::string(p), kinds[k]);
                if (!kp) continue;
                kp = strchr(kp, ':'); if (!kp) continue; kp++; kp = skip_ws(kp);
                if (!kp || *kp != '{') continue;
                int depth=0; const char* os=kp;
                while(*kp){ if(*kp=='{')depth++; else if(*kp=='}'){depth--; if(depth==0){kp++; break;}} else if(*kp=='"'){kp++; while(*kp && *kp!='"'){ if(*kp=='\\'&&kp[1]) kp++; kp++; }} if(*kp) kp++; }
                std::string obj(os, kp-os);
                parse_class_map(obj, *maps[k]);
            }
        }
    }
    char msg[256]; sprintf(msg, "xdklevel: manifest terrain=%s sky=%s ties=%u shrubs=%u mobys=%u",
        m.terrain.c_str(), m.sky_mesh.c_str(), (unsigned)m.tie_mesh.size(), (unsigned)m.shrub_mesh.size(), (unsigned)m.moby_mesh.size());
    xdklog::write(msg);
    return true;
}

static std::string resolve_mesh_path(const std::string& ldir, const char* subdir, int cls, const std::map<int,std::string>* class_map) {
    if (class_map) {
        std::map<int,std::string>::const_iterator it = class_map->find(cls);
        if (it != class_map->end() && !it->second.empty()) return ldir + "\\" + it->second;
    }
    char clsname[64]; sprintf(clsname, "%d.glb", cls);
    return ldir + "\\" + subdir + "\\" + clsname;
}

static void load_instanced_dir(const std::string& ldir, const char* subdir,
                               const std::vector<Placement>& placements, size_t /*limit*/,
                               const std::map<int,std::string>* class_map,
                               float tcx,float tcy,float tcz,float tsc,
                               const LoadLimits& limits, Scene& out) {
    std::vector<std::string> mfiles;
    if (!class_map || class_map->empty())
        mfiles = xdkfs::list_files((ldir + "\\" + subdir).c_str(), ".glb");
    if (!placements.empty()) {
        for(size_t pidx=0;pidx<placements.size() && out.items.size() < limits.max_total_items; pidx++) {
            std::string mpath = resolve_mesh_path(ldir, subdir, placements[pidx].cls, class_map);
            gltf360::Mesh m; char merr[128]; merr[0]=0;
            if (!gltf360::load_first_mesh(mpath.c_str(), m, merr, sizeof(merr))) {
                /* fallback: try <cls>.glb */
                char clsname[64]; sprintf(clsname, "%d.glb", placements[pidx].cls);
                mpath = ldir + "\\" + subdir + "\\" + clsname;
                if (!gltf360::load_first_mesh(mpath.c_str(), m, merr, sizeof(merr))) {
                    if (mfiles.empty()) continue;
                    mpath = mfiles[pidx % mfiles.size()];
                    if (!gltf360::load_first_mesh(mpath.c_str(), m, merr, sizeof(merr))) continue;
                }
            }
            DrawItem it; build_item(m, tcx,tcy,tcz,tsc, false, it);
            mat_mul(out.frame, placements[pidx].matrix, it.model);
            if(!it.verts.empty() && !it.indices.empty()) out.items.push_back(it);
        }
    } else {
        /* no placements: load from manifest class map or directory */
        if (class_map && !class_map->empty()) {
            for (std::map<int,std::string>::const_iterator itc = class_map->begin(); itc != class_map->end() && out.items.size() < limits.max_total_items; ++itc) {
                std::string mpath = ldir + "\\" + itc->second;
                gltf360::Mesh m; char merr[128]; merr[0]=0;
                if(!gltf360::load_first_mesh(mpath.c_str(), m, merr, sizeof(merr))) continue;
                DrawItem it; build_item(m, tcx,tcy,tcz,tsc, false, it);
                memcpy(it.model, out.frame, sizeof(it.model));
                if(!it.verts.empty() && !it.indices.empty()) out.items.push_back(it);
            }
        } else {
            for(size_t i=0;i<mfiles.size() && out.items.size() < limits.max_total_items;i++) {
                gltf360::Mesh m; char merr[128]; merr[0]=0;
                if(!gltf360::load_first_mesh(mfiles[i].c_str(), m, merr, sizeof(merr))) continue;
                DrawItem it; build_item(m, tcx,tcy,tcz,tsc, false, it);
                memcpy(it.model, out.frame, sizeof(it.model));
                if(!it.verts.empty() && !it.indices.empty()) out.items.push_back(it);
            }
        }
    }
}

bool load_level_ex(const char* region_dir, int level_index, Scene& out, const LoadLimits& limits, char* err, int errsz) {
    out.items.clear(); out.center[0]=out.center[1]=out.center[2]=0; out.extent=1;
    char levelName[64]; sprintf(levelName, "level_%02d", level_index);
    std::string base = std::string(region_dir);
    if (!base.empty()) { char c=base[base.size()-1]; if(c!='\\' && c!='/') base += "\\"; }
    std::string ldir = base + levelName;

    Manifest manifest;
    parse_manifest(ldir, manifest);

    gltf360::Mesh terrain; char terrErr[256]; terrErr[0]=0;
    std::string terrainPath = ldir + "\\" + (manifest.terrain.empty() ? std::string("terrain.glb") : manifest.terrain);
    if (!gltf360::load_first_mesh(terrainPath.c_str(), terrain, terrErr, sizeof(terrErr))) {
        set_err(err,errsz,terrErr[0]?terrErr:"terrain load failed");
        return false;
    }
    float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
    for(size_t i=0;i<terrain.verts.size();i++){ const gltf360::Vertex& v=terrain.verts[i];
        if(v.x<minx)minx=v.x; if(v.y<miny)miny=v.y; if(v.z<minz)minz=v.z;
        if(v.x>maxx)maxx=v.x; if(v.y>maxy)maxy=v.y; if(v.z>maxz)maxz=v.z; }
    float tcx=(minx+maxx)*0.5f, tcy=(miny+maxy)*0.5f, tcz=(minz+maxz)*0.5f;
    float ext=maxx-minx; if(maxy-miny>ext)ext=maxy-miny; if(maxz-minz>ext)ext=maxz-minz;
    if(ext<1e-3f) ext=1.0f; float tsc = 1.8f/ext;
    out.center[0]=tcx; out.center[1]=tcy; out.center[2]=tcz; out.extent=ext;
    build_frame_matrix(tcx,tcy,tcz,tsc, out.frame);

    load_one(terrainPath, tcx,tcy,tcz,tsc, true, out);
    std::string skyPath = ldir + "\\" + (manifest.sky_mesh.empty() ? std::string("sky.glb") : manifest.sky_mesh);
    load_one(skyPath, tcx,tcy,tcz,tsc, true, out);

    std::vector<std::string> files;
    append_dir_glbs(ldir + "\\tfrags", limits.max_tfrags, files);
    for(size_t i=0;i<files.size() && out.items.size() < limits.max_total_items;i++) load_one(files[i], tcx,tcy,tcz,tsc, true, out);

    LevelPlacements pl;
    bool hasPl = load_placements((ldir + "\\placements.json").c_str(), pl);
    if (!hasPl) {
        LevelPlacements pl2;
        if (load_placements((ldir + "\\instances.json").c_str(), pl2)) pl = pl2;
    }
    load_instanced_dir(ldir, "ties", pl.ties, limits.max_ties, manifest.loaded ? &manifest.tie_mesh : NULL, tcx,tcy,tcz,tsc, limits, out);
    load_instanced_dir(ldir, "shrubs", pl.shrubs, limits.max_shrubs, manifest.loaded ? &manifest.shrub_mesh : NULL, tcx,tcy,tcz,tsc, limits, out);
    load_instanced_dir(ldir, "mobys", pl.mobys, limits.max_mobys, manifest.loaded ? &manifest.moby_mesh : NULL, tcx,tcy,tcz,tsc, limits, out);

    char msg[256]; sprintf(msg, "xdklevel: loaded %s items=%u (limits t=%u ti=%u s=%u m=%u max=%u)", levelName, (unsigned)out.items.size(),
        (unsigned)limits.max_tfrags,(unsigned)limits.max_ties,(unsigned)limits.max_shrubs,(unsigned)limits.max_mobys,(unsigned)limits.max_total_items);
    xdklog::write(msg);
    return !out.items.empty();
}

bool load_level(const char* region_dir, int level_index, Scene& out, char* err, int errsz) {
    LoadLimits lim;
    return load_level_ex(region_dir, level_index, out, lim, err, errsz);
}

static void mat_perspective(float fov_y_deg, float aspect, float znear, float zfar, float out[16]) {
    float f = 1.0f / tanf((fov_y_deg * 3.14159265f / 180.0f) * 0.5f);
    mat_identity(out);
    out[0] = f / (aspect > 0.001f ? aspect : 1.0f);
    out[5] = f;
    out[10] = (zfar + znear) / (znear - zfar);
    out[11] = -1.0f;
    out[14] = (2.0f * zfar * znear) / (znear - zfar);
    out[15] = 0.0f;
}
static void vec3_norm(float v[3]) {
    float l = sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]); if(l<1e-6f) return; v[0]/=l; v[1]/=l; v[2]/=l;
}
static void vec3_cross(const float a[3], const float b[3], float o[3]) {
    o[0]=a[1]*b[2]-a[2]*b[1]; o[1]=a[2]*b[0]-a[0]*b[2]; o[2]=a[0]*b[1]-a[1]*b[0];
}
static float vec3_dot(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static void mat_lookat(const float eye[3], const float target[3], const float up[3], float out[16]) {
    float f[3] = { target[0]-eye[0], target[1]-eye[1], target[2]-eye[2] }; vec3_norm(f);
    float s[3]; vec3_cross(f, up, s); vec3_norm(s);
    float u[3]; vec3_cross(s, f, u);
    mat_identity(out);
    out[0]=s[0]; out[4]=s[1]; out[8]=s[2];
    out[1]=u[0]; out[5]=u[1]; out[9]=u[2];
    out[2]=-f[0]; out[6]=-f[1]; out[10]=-f[2];
    out[12]=-vec3_dot(s,eye); out[13]=-vec3_dot(u,eye); out[14]=vec3_dot(f,eye);
}

void render_scene(const Scene& scene, const Camera& cam, int fb_w, int fb_h) {
    glViewport(0,0,fb_w,fb_h);
    glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    float proj[16], view[16], vp[16], mvp[16];
    mat_perspective(cam.fov_y_deg, cam.aspect, cam.znear, cam.zfar, proj);
    mat_lookat(cam.pos, cam.target, cam.up, view);
    mat_mul(proj, view, vp);
    GLint wm = glGetUniformLocation(0,"world_matrix");
    for(size_t i=0;i<scene.items.size();i++) {
        const DrawItem& it = scene.items[i];
        if (it.texture) glBindTexture(GL_TEXTURE_2D, it.texture);
        mat_mul(vp, it.model, mvp);
        glUniformMatrix4fv(wm, 1, GL_FALSE, mvp);
        xdkdrawbridge::apply_state(it.state);
        xdkdrawbridge::draw_indexed_triangles(&it.verts[0], (int)it.verts.size(), &it.indices[0], (int)it.indices.size());
    }
}

void render_scene(const Scene& scene, int fb_w, int fb_h) {
    glViewport(0,0,fb_w,fb_h);
    glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    GLint wm = glGetUniformLocation(0,"world_matrix");
    for(size_t i=0;i<scene.items.size();i++) {
        const DrawItem& it = scene.items[i];
        if (it.texture) glBindTexture(GL_TEXTURE_2D, it.texture);
        glUniformMatrix4fv(wm, 1, GL_FALSE, it.model);
        xdkdrawbridge::apply_state(it.state);
        xdkdrawbridge::draw_indexed_triangles(&it.verts[0], (int)it.verts.size(), &it.indices[0], (int)it.indices.size());
    }
}

void unload_scene(Scene& scene) {
    for(size_t i=0;i<scene.items.size();i++) {
        if (scene.items[i].texture) { openrac::gl::GLuint t=scene.items[i].texture; glDeleteTextures(1,&t); scene.items[i].texture=0; }
    }
    scene.items.clear();
}

} // namespace xdklevel
