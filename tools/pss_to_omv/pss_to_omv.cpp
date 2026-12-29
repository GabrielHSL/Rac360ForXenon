#include <cstdio>
#include <cstdint>
#include <vector>
#include <string>
#include <fstream>

#include "media/movie.h"
#include "media/mpeg2.h"
#include "assets/sound/pss.h"

static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    size_t sz = (size_t)f.tellg();
    f.seekg(0, std::ios::beg);
    out.resize(sz);
    if (sz && !f.read((char*)out.data(), sz)) return false;
    return true;
}

struct OMVHeader {
    char magic[4]; // OMV1 RGBA8888, OMV2 RGB565
    uint32_t width, height;
    uint32_t fps_num, fps_den;
    uint32_t frame_count;
    uint32_t audio_rate;
    uint32_t audio_channels;
    uint32_t audio_sample_frames;
    uint32_t audio_bytes;
    uint32_t video_offset;
};

static inline uint8_t clamp_u8(int v){ return (uint8_t)(v<0?0:(v>255?255:v)); }
static inline uint16_t rgb565(uint8_t r,uint8_t g,uint8_t b){ return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3)); }

static void ycbcr_to_rgba(const openrac::media::VideoFrame& fr, std::vector<uint8_t>& rgba) {
    int w = (int)fr.width, h = (int)fr.height;
    int cw = w/2, ch = h/2;
    rgba.assign((size_t)w*(size_t)h*4, 255);
    auto plane = [&](const std::vector<uint8_t>& p, int x, int y, int pw, int ph)->int{
        if (pw<=0||ph<=0) return 128;
        if (x<0) x=0; if(y<0) y=0; if(x>=pw) x=pw-1; if(y>=ph) y=ph-1;
        return p[(size_t)y*(size_t)pw + (size_t)x];
    };
    for(int y=0;y<h;y++){
        for(int x=0;x<w;x++){
            int Y = plane(fr.y, x, y, w, h);
            int Cb = plane(fr.cb, x/2, y/2, cw, ch);
            int Cr = plane(fr.cr, x/2, y/2, cw, ch);
            int c = Y - 16;
            int d = Cb - 128;
            int e = Cr - 128;
            int r = (298*c + 409*e + 128) >> 8;
            int g = (298*c - 100*d - 208*e + 128) >> 8;
            int b = (298*c + 516*d + 128) >> 8;
            size_t off = ((size_t)y*(size_t)w + (size_t)x)*4;
            rgba[off+0]=clamp_u8(r);
            rgba[off+1]=clamp_u8(g);
            rgba[off+2]=clamp_u8(b);
            rgba[off+3]=255;
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: pss_to_omv <input.pss> <output.omv> [channel] [--rgb565] [--fps N] [--scale N]\n");
        return 2;
    }
    std::string inPath = argv[1];
    std::string outPath = argv[2];
    int channel = 0;
    bool use_rgb565 = false;
    int out_fps = 0;
    int scale = 1;
    for (int i=3;i<argc;i++) {
        std::string a = argv[i];
        if (a == "--rgb565") use_rgb565 = true;
        else if (a == "--fps" && i+1 < argc) { out_fps = std::atoi(argv[++i]); }
        else if (a == "--scale" && i+1 < argc) { scale = std::atoi(argv[++i]); if(scale<1) scale=1; }
        else if (a[0] != '-') channel = std::atoi(a.c_str());
    }

    std::vector<uint8_t> file;
    if (!read_file(inPath, file)) { std::fprintf(stderr, "failed to read %s\n", inPath.c_str()); return 1; }

    try {
        auto movie = openrac::media::Movie::open(std::span<const uint8_t>(file.data(), file.size()), (uint8_t)channel);
        const auto& seq = movie.sequence();
        int w = seq.width;
        int h = seq.height;
        double fps = seq.fps();
        if (fps <= 0.1) fps = 30.0;
        int target_fps = out_fps > 0 ? out_fps : (int)(fps + 0.5);
        int step = (target_fps > 0 && fps > target_fps) ? (int)(fps/target_fps + 0.5) : 1;
        if (step < 1) step = 1;

        std::vector<std::vector<uint8_t> > frames;
        int frame_no = 0;
        for (;;) {
            auto fr = movie.next_frame();
            if (!fr) break;
            if ((frame_no % step) != 0) { frame_no++; continue; }
            std::vector<uint8_t> rgba;
            ycbcr_to_rgba(*fr, rgba);
            int ow = w/scale, oh = h/scale;
            if (ow<1) ow=1; if (oh<1) oh=1;
            std::vector<uint8_t> outpx;
            if (use_rgb565) {
                outpx.resize((size_t)ow*(size_t)oh*2);
                for(int y=0;y<oh;y++) for(int x=0;x<ow;x++){
                    int sx = x*scale; int sy = y*scale;
                    size_t so = ((size_t)sy*(size_t)w + (size_t)sx)*4;
                    uint16_t px = rgb565(rgba[so+0], rgba[so+1], rgba[so+2]);
                    size_t d = ((size_t)y*(size_t)ow + (size_t)x)*2;
                    outpx[d+0] = (uint8_t)(px & 0xFF);
                    outpx[d+1] = (uint8_t)((px>>8) & 0xFF);
                }
            } else {
                outpx.resize((size_t)ow*(size_t)oh*4);
                for(int y=0;y<oh;y++) for(int x=0;x<ow;x++){
                    int sx = x*scale; int sy = y*scale;
                    size_t so = ((size_t)sy*(size_t)w + (size_t)sx)*4;
                    size_t d = ((size_t)y*(size_t)ow + (size_t)x)*4;
                    outpx[d+0]=rgba[so+0]; outpx[d+1]=rgba[so+1]; outpx[d+2]=rgba[so+2]; outpx[d+3]=255;
                }
            }
            frames.push_back(outpx);
            frame_no++;
            if ((frames.size() % 30) == 0) std::fprintf(stderr, "decoded %zu frames\n", frames.size());
        }

        const auto& audio = movie.audio(); // int16 interleaved stereo 48k
        OMVHeader hdr;
        memset(&hdr,0,sizeof(hdr));
        memcpy(hdr.magic, use_rgb565 ? "OMV2" : "OMV1", 4);
        hdr.width = (uint32_t)(w/scale);
        hdr.height = (uint32_t)(h/scale);
        double actual_fps = fps / (double)step;
        hdr.fps_num = (uint32_t)(actual_fps * 1000.0 + 0.5);
        hdr.fps_den = 1000;
        hdr.frame_count = (uint32_t)frames.size();
        hdr.audio_rate = 48000;
        hdr.audio_channels = 2;
        hdr.audio_sample_frames = (uint32_t)(audio.size() / 2);
        hdr.audio_bytes = (uint32_t)(audio.size() * sizeof(int16_t));
        hdr.video_offset = (uint32_t)(sizeof(hdr) + hdr.audio_bytes);

        std::ofstream out(outPath, std::ios::binary);
        if (!out) { std::fprintf(stderr, "failed to write %s\n", outPath.c_str()); return 1; }
        out.write((const char*)&hdr, sizeof(hdr));
        if (!audio.empty()) out.write((const char*)audio.data(), (std::streamsize)hdr.audio_bytes);
        for (size_t i=0;i<frames.size();i++) out.write((const char*)frames[i].data(), (std::streamsize)frames[i].size());
        out.close();
        std::fprintf(stderr, "ok %s frames=%zu size=%ux%u fps=%.3f audio_bytes=%u\n", outPath.c_str(), frames.size(), hdr.width,hdr.height,actual_fps,hdr.audio_bytes);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
