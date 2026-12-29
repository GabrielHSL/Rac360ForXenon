#include "xdk_movie.h"
#include "xdk_audio.h"
#include "renderer/gl/gl.h"
#include <stdio.h>
#include <string.h>
#include <vector>
#include "movie360/pss_demux.h"
#ifdef _XBOX
#include <xtl.h>
#endif

using namespace openrac::gl;

namespace xdkmovie {

/* OMV1/OMV2 format
   Header:
     char magic[4]; // 'O','M','V','1' or 'O','M','V','2'
     uint32_t width, height;
     uint32_t fps_num, fps_den;
     uint32_t frame_count;
     uint32_t audio_rate;
     uint32_t audio_channels;
     uint32_t audio_sample_frames; // per channel
     uint32_t audio_bytes;
     uint32_t video_offset; // from file start
   OMV1 video: frame_count * (width*height*4) RGBA8888
   OMV2 video: frame_count * (width*height*2) RGB565 little-endian
*/

struct OMVHeader {
    char magic[4];
    uint32_t width, height;
    uint32_t fps_num, fps_den;
    uint32_t frame_count;
    uint32_t audio_rate;
    uint32_t audio_channels;
    uint32_t audio_sample_frames;
    uint32_t audio_bytes;
    uint32_t video_offset;
};

struct PlayerImpl {
    FILE* f;
#ifdef _XBOX
    HANDLE hf;
#endif
    OMVHeader hdr;
    bool open;
    bool rgb565;
    bool pss_audio_only;
    std::vector<unsigned char> frame_rgba;
    std::vector<unsigned char> frame_src;
    std::vector<int16_t> audio;
    uint32_t frame_index;
    uint32_t pss_frame_count;
    GLuint tex;
    PlayerImpl(): f(NULL),
#ifdef _XBOX
        hf(INVALID_HANDLE_VALUE),
#endif
        open(false), rgb565(false), pss_audio_only(false), frame_index(0), pss_frame_count(0), tex(0) { memset(&hdr,0,sizeof(hdr)); }
};

static bool read_exact(PlayerImpl* p, void* dst, size_t n) {
#ifdef _XBOX
    if (p->hf != INVALID_HANDLE_VALUE) {
        DWORD rd = 0;
        if (!ReadFile(p->hf, dst, (DWORD)n, &rd, NULL)) return false;
        return rd == (DWORD)n;
    }
#endif
    if (!p->f) return false;
    return fread(dst, 1, n, p->f) == n;
}

static bool seek_to(PlayerImpl* p, uint32_t off) {
#ifdef _XBOX
    if (p->hf != INVALID_HANDLE_VALUE) {
        LONG lo = (LONG)off;
        return SetFilePointer(p->hf, lo, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
    }
#endif
    if (!p->f) return false;
    return fseek(p->f, (long)off, SEEK_SET) == 0;
}

Player::Player() { impl_ = new PlayerImpl(); }
Player::~Player() { close(); delete (PlayerImpl*)impl_; }

static bool ends_with_ci(const char* s, const char* suf) {
    size_t sl = strlen(s), su = strlen(suf);
    if (su > sl) return false;
    const char* p = s + (sl - su);
    for (size_t i = 0; i < su; ++i) {
        char a = p[i], b = suf[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

bool Player::open_pss(const char* path, int /*audio_channel*/) {
    /* Supports pre-converted OMV1/OMV2. Direct PSS decode (movie360) is TODO:
     * PSS files are detected and rejected with a clear log for now. */
    close();
    PlayerImpl* p = (PlayerImpl*)impl_;
#ifdef _XBOX
    p->hf = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (p->hf == INVALID_HANDLE_VALUE) return false;
#else
    p->f = fopen(path, "rb");
    if (!p->f) return false;
#endif
    if (!read_exact(p, &p->hdr, sizeof(p->hdr))) { close(); return false; }
    if (memcmp(p->hdr.magic, "OMV1", 4) == 0) p->rgb565 = false;
    else if (memcmp(p->hdr.magic, "OMV2", 4) == 0) p->rgb565 = true;
    else {
        /* PSS pack start code 00 00 01 BA or raw PSS container */
        unsigned char* m = (unsigned char*)p->hdr.magic;
        if ((m[0]==0x00 && m[1]==0x00 && m[2]==0x01 && m[3]==0xBA) || ends_with_ci(path, ".pss")) {
            /* Read full file and demux (video decode still TODO). */
            /* Rewind: we already read header bytes; simplest is reopen/read all. */
            /* Close and reopen to read full file. */
            char pathcopy[512]; strncpy(pathcopy, path, sizeof(pathcopy)-1); pathcopy[sizeof(pathcopy)-1]=0;
            close();
            PlayerImpl* p2 = (PlayerImpl*)impl_;
#ifdef _XBOX
            p2->hf = CreateFileA(pathcopy, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (p2->hf == INVALID_HANDLE_VALUE) return false;
            DWORD sz = GetFileSize(p2->hf, NULL);
            if (sz == INVALID_FILE_SIZE || sz == 0) { close(); return false; }
            std::vector<uint8_t> buf(sz);
            DWORD rd=0; if (!ReadFile(p2->hf, &buf[0], sz, &rd, NULL) || rd != sz) { close(); return false; }
#else
            p2->f = fopen(pathcopy, "rb");
            if (!p2->f) return false;
            fseek(p2->f, 0, SEEK_END); long sz = ftell(p2->f); fseek(p2->f, 0, SEEK_SET);
            if (sz <= 0) { close(); return false; }
            std::vector<uint8_t> buf((size_t)sz);
            if (fread(&buf[0], 1, (size_t)sz, p2->f) != (size_t)sz) { close(); return false; }
#endif
            m360::PssStreams ps;
            bool ok = m360::demux_pss(&buf[0], buf.size(), 0, ps);
            fprintf(stderr, "xdk_movie: PSS demux %s ok=%d video=%u audio=%u ch=%u rate=%u\n",
                    pathcopy, ok?1:0, (unsigned)ps.video.size(), (unsigned)ps.audio.size(), (unsigned)ps.audio_channel, (unsigned)ps.audio_rate);
            if (!ok) { close(); return false; }
            /* Decode ADPCM audio (video decode TODO - MPEG2 C++03 port pending). */
            std::vector<int16_t> pcm;
            uint32_t rate = ps.audio_rate ? ps.audio_rate : 48000;
            uint16_t ch = ps.audio_channels ? ps.audio_channels : 2;
            if (ps.has_audio && !ps.audio.empty()) {
                m360::decode_pss_audio(&ps.audio[0], ps.audio.size(), rate, ch, pcm);
            }
            p2->audio.swap(pcm);
            p2->pss_audio_only = true;
            p2->hdr.width = 512; p2->hdr.height = 416;
            p2->hdr.fps_num = 25; p2->hdr.fps_den = 1;
            p2->hdr.audio_rate = rate;
            p2->hdr.audio_channels = 2;
            /* Estimate duration: prefer audio samples; fallback 10s. */
            size_t frames = 0;
            if (!p2->audio.empty()) frames = (p2->audio.size() / 2); /* stereo samples -> frames */
            double secs = (frames > 0 && rate > 0) ? ((double)frames / (double)rate) : 10.0;
            p2->pss_frame_count = (uint32_t)(secs * 25.0);
            if (p2->pss_frame_count < 25) p2->pss_frame_count = 25;
            p2->hdr.frame_count = p2->pss_frame_count;
            p2->frame_rgba.assign((size_t)p2->hdr.width * (size_t)p2->hdr.height * 4, 0);
            /* simple dark placeholder */
            for (size_t i=0;i<p2->frame_rgba.size();i+=4) { p2->frame_rgba[i]=0; p2->frame_rgba[i+1]=0; p2->frame_rgba[i+2]=0; p2->frame_rgba[i+3]=255; }
            p2->frame_index = 0;
            p2->open = true;
            fprintf(stderr, "xdk_movie: PSS audio-only open (%u audio frames, %u pseudo video frames)\n", (unsigned)frames, (unsigned)p2->pss_frame_count);
            return true;
        } else {
            fprintf(stderr, "xdk_movie: unknown movie magic %02X %02X %02X %02X: %s\n", m[0],m[1],m[2],m[3], path);
        }
        close();
        return false;
    }
    if (p->hdr.width == 0 || p->hdr.height == 0 || p->hdr.frame_count == 0) { close(); return false; }
    p->frame_rgba.resize((size_t)p->hdr.width * (size_t)p->hdr.height * 4);
    p->frame_src.resize((size_t)p->hdr.width * (size_t)p->hdr.height * (p->rgb565 ? 2 : 4));
    /* read audio if present */
    if (p->hdr.audio_bytes > 0) {
        p->audio.resize(p->hdr.audio_bytes / 2);
        if (!read_exact(p, &p->audio[0], p->hdr.audio_bytes)) { /* non-fatal */ p->audio.clear(); }
    }
    if (!seek_to(p, p->hdr.video_offset)) { close(); return false; }
    p->frame_index = 0;
    p->open = true;
    return true;
}

bool Player::open_pss_memory(const uint8_t*, size_t, int) { return false; }

void Player::close() {
    PlayerImpl* p = (PlayerImpl*)impl_;
    if (!p) return;
#ifdef _XBOX
    if (p->hf != INVALID_HANDLE_VALUE) { CloseHandle(p->hf); p->hf = INVALID_HANDLE_VALUE; }
#endif
    if (p->f) { fclose(p->f); p->f = NULL; }
    if (p->tex) { glDeleteTextures(1, &p->tex); p->tex = 0; }
    p->frame_rgba.clear();
    p->frame_src.clear();
    p->audio.clear();
    p->open = false;
    p->rgb565 = false;
    p->pss_audio_only = false;
    p->frame_index = 0;
    p->pss_frame_count = 0;
    memset(&p->hdr, 0, sizeof(p->hdr));
}

bool Player::is_open() const { return ((PlayerImpl*)impl_)->open; }

static inline uint8_t expand5(uint16_t v){ return (uint8_t)((v<<3) | (v>>2)); }
static inline uint8_t expand6(uint16_t v){ return (uint8_t)((v<<2) | (v>>4)); }

bool Player::next_frame(Frame& out) {
    PlayerImpl* p = (PlayerImpl*)impl_;
    if (!p->open) return false;
    if (p->frame_index >= p->hdr.frame_count) return false;
    if (p->pss_audio_only) {
        /* Video decode not wired yet: return placeholder black frame at PTS. */
        out.rgba = &p->frame_rgba[0];
        out.width = (int)p->hdr.width;
        out.height = (int)p->hdr.height;
        double fps = (p->hdr.fps_den != 0) ? ((double)p->hdr.fps_num / (double)p->hdr.fps_den) : 30.0;
        out.pts_seconds = (double)p->frame_index / fps;
        p->frame_index++;
        return true;
    }
    size_t frame_bytes = (size_t)p->hdr.width * (size_t)p->hdr.height * (p->rgb565 ? 2 : 4);
    if (!read_exact(p, &p->frame_src[0], frame_bytes)) return false;
    if (p->rgb565) {
        const uint8_t* src = &p->frame_src[0];
        uint8_t* dst = &p->frame_rgba[0];
        size_t n = (size_t)p->hdr.width * (size_t)p->hdr.height;
        for (size_t i=0;i<n;i++) {
            uint16_t px = (uint16_t)src[i*2] | ((uint16_t)src[i*2+1] << 8);
            uint8_t r = expand5((px >> 11) & 0x1F);
            uint8_t g = expand6((px >> 5) & 0x3F);
            uint8_t b = expand5(px & 0x1F);
            dst[i*4+0]=r; dst[i*4+1]=g; dst[i*4+2]=b; dst[i*4+3]=255;
        }
    } else {
        memcpy(&p->frame_rgba[0], &p->frame_src[0], frame_bytes);
    }
    out.rgba = &p->frame_rgba[0];
    out.width = (int)p->hdr.width;
    out.height = (int)p->hdr.height;
    double fps = (p->hdr.fps_den != 0) ? ((double)p->hdr.fps_num / (double)p->hdr.fps_den) : 30.0;
    out.pts_seconds = (double)p->frame_index / fps;
    p->frame_index++;
    return true;
}

const int16_t* Player::audio_samples() const { const PlayerImpl* p=(const PlayerImpl*)impl_; return p->audio.empty()?NULL:&p->audio[0]; }
size_t Player::audio_sample_count() const { const PlayerImpl* p=(const PlayerImpl*)impl_; return p->audio.size(); }
double Player::fps() const { const PlayerImpl* p=(const PlayerImpl*)impl_; return (p->hdr.fps_den!=0)?((double)p->hdr.fps_num/(double)p->hdr.fps_den):30.0; }

} // namespace xdkmovie
