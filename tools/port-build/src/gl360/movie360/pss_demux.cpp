#include "pss_demux.h"
#include <string.h>
#include <map>

namespace m360 {

static uint32_t rd_u32be(const uint8_t* p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];
}
static uint16_t rd_u16le(const uint8_t* p) { return (uint16_t)p[0] | ((uint16_t)p[1]<<8); }
static uint32_t rd_u32le(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }

static bool parse_audio_header(const uint8_t* p, size_t n, uint32_t& rate, uint16_t& channels, uint16_t& interleave, size_t& body_off, size_t& body_size) {
    if (n < 0x28) return false;
    /* "SShd" + size(4)=0x18 + type(4) + rate + channels + interleave + ... "SSbd" + size */
    if (!(p[0]=='S'&&p[1]=='S'&&p[2]=='h'&&p[3]=='d')) return false;
    uint32_t hdr_size = rd_u32le(p+4);
    if (hdr_size < 0x18) return false;
    /* fields at 8+ */
    /* type at 8 */
    rate = rd_u32le(p+12);
    channels = (uint16_t)rd_u32le(p+16);
    interleave = (uint16_t)rd_u32le(p+20);
    /* SSbd at 8+hdr_size */
    size_t ssbd = 8 + hdr_size;
    if (ssbd + 8 > n) { body_off = 0x28; body_size = n - 0x28; return true; }
    if (!(p[ssbd]=='S'&&p[ssbd+1]=='S'&&p[ssbd+2]=='b'&&p[ssbd+3]=='d')) { body_off = 0x28; body_size = n - 0x28; return true; }
    body_size = rd_u32le(p+ssbd+4);
    body_off = ssbd + 8;
    if (body_off + body_size > n) body_size = n - body_off;
    return true;
}

/* SPU ADPCM decode (Sony PS2/PSP style used in PSS). */
static const int16_t k_adpcm_coef[5][2] = {
    {   0,   0 },
    {  60,   0 },
    { 115, -52 },
    {  98, -55 },
    { 122, -60 }
};

static void decode_block_mono(const uint8_t* block, int16_t* out, int& hist1, int& hist2) {
    int shift = block[0] & 0x0F;
    int filter = (block[0] >> 4) & 0x0F;
    if (filter > 4) filter = 0;
    int f0 = k_adpcm_coef[filter][0];
    int f1 = k_adpcm_coef[filter][1];
    for (int i = 0; i < 28; ++i) {
        int b = block[2 + (i>>1)];
        int nib = (i & 1) ? ((b >> 4) & 0xF) : (b & 0xF);
        if (nib >= 8) nib -= 16;
        int sample = (nib << 12);
        if (shift < 13) sample >>= shift;
        else sample = 0;
        sample += ((hist1 * f0) + (hist2 * f1) + 32) / 64;
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        out[i] = (int16_t)sample;
        hist2 = hist1;
        hist1 = sample;
    }
}

bool decode_pss_audio(const uint8_t* payload, size_t size, uint32_t& rate_out, uint16_t& channels_out,
                      std::vector<int16_t>& pcm_out) {
    uint32_t rate=48000; uint16_t channels=2; uint16_t interleave=0x20; size_t body_off=0, body_size=0;
    if (!parse_audio_header(payload, size, rate, channels, interleave, body_off, body_size)) return false;
    if (channels == 0) channels = 1;
    if (channels > 2) channels = 2;
    if (interleave == 0) interleave = 0x20;
    rate_out = rate; channels_out = channels;
    const uint8_t* body = payload + body_off;
    size_t n = body_size;
    size_t frame_bytes = (size_t)interleave * channels;
    if (frame_bytes == 0) return false;
    size_t frames = n / frame_bytes;
    pcm_out.clear();
    pcm_out.reserve(frames * 28 * channels);
    int h1l=0,h2l=0,h1r=0,h2r=0;
    for (size_t f = 0; f < frames; ++f) {
        const uint8_t* blkL = body + f*frame_bytes;
        int16_t l[28]; int16_t r[28];
        decode_block_mono(blkL, l, h1l, h2l);
        if (channels == 2) decode_block_mono(blkL + interleave, r, h1r, h2r);
        else for(int i=0;i<28;i++) r[i]=l[i];
        for (int i=0;i<28;i++) { pcm_out.push_back(l[i]); pcm_out.push_back(r[i]); }
    }
    return !pcm_out.empty();
}

bool demux_pss(const uint8_t* data, size_t size, uint8_t want_channel, PssStreams& out) {
    out = PssStreams();
    std::map<uint8_t, std::vector<uint8_t> > audio_map;
    size_t i = 0;
    while (i + 4 <= size) {
        if (!(data[i]==0x00 && data[i+1]==0x00 && data[i+2]==0x01)) { ++i; continue; }
        uint8_t sid = data[i+3];
        if (sid == 0xB9) break; /* end */
        if (sid == 0xBA) { /* pack header */
            if (i + 14 > size) break;
            uint8_t stuffing = data[i+13] & 0x07;
            i += 14 + stuffing;
            continue;
        }
        if (sid == 0xBB) { /* system header */
            if (i + 6 > size) break;
            uint16_t len = (uint16_t)((data[i+4]<<8) | data[i+5]);
            i += 6 + len;
            continue;
        }
        /* PES packet */
        if (i + 6 > size) break;
        uint16_t pes_len = (uint16_t)((data[i+4]<<8) | data[i+5]);
        size_t pes_start = i + 6;
        size_t pes_end = pes_start + pes_len;
        if (pes_len == 0 || pes_end > size) {
            /* unbounded or broken; for video/audio in PSS usually bounded */
            if (pes_end > size) pes_end = size;
        }
        size_t payload = pes_start;
        if (sid != 0xBE && sid != 0xBF && sid != 0xB0 && sid != 0xB2 && (sid >= 0xBD || sid == 0xE0 || (sid>=0xC0 && sid<=0xDF))) {
            if (payload + 3 <= pes_end) {
                uint8_t b0 = data[payload]; uint8_t b1 = data[payload+1]; uint8_t b2 = data[payload+2];
                (void)b0;
                if ((b1 & 0xC0) == 0x80) {
                    /* MPEG-2 PES header */
                    uint8_t hdr_len = data[payload+2];
                    payload += 3 + hdr_len;
                } else {
                    /* MPEG-1 stuffing */
                    while (payload < pes_end && data[payload] == 0xFF) payload++;
                    if (payload + 1 < pes_end && (data[payload] & 0xC0) == 0x40) payload += 2;
                    if (payload < pes_end && (data[payload] & 0xF0) == 0x20) { payload += 5; }
                    else if (payload < pes_end && (data[payload] & 0xF0) == 0x30) { payload += 10; }
                    else if (payload < pes_end) { payload += 1; }
                }
            }
        }
        if (payload > pes_end) payload = pes_end;
        if (sid == 0xE0) {
            out.video.insert(out.video.end(), data + payload, data + pes_end);
        } else if (sid == 0xBD) {
            /* private stream 1: substream header FF A1 00 cc */
            if (payload + 4 <= pes_end && data[payload] == 0xFF) {
                uint8_t sub = data[payload+1];
                uint8_t ch = data[payload+3];
                size_t ap = payload + 4;
                /* skip some header bytes depending on substream? common PSS uses A1..AF */
                if ((sub & 0xF0) == 0xA0) {
                    /* audio */
                    std::vector<uint8_t>& v = audio_map[ch];
                    v.insert(v.end(), data + ap, data + pes_end);
                }
            }
        }
        i = pes_end;
        if (pes_len == 0) i = pes_start; /* avoid infinite loop */
    }

    if (audio_map.empty()) {
        out.has_audio = false;
    } else {
        uint8_t chosen = 0;
        if (audio_map.count(want_channel)) chosen = want_channel;
        else if (audio_map.count(0)) chosen = 0;
        else chosen = audio_map.begin()->first;
        out.audio_channel = chosen;
        out.audio = audio_map[chosen];
        out.has_audio = !out.audio.empty();
        /* parse audio header for rate/channels */
        if (out.audio.size() >= 0x28) {
            uint32_t rate=48000; uint16_t ch=2, inter=0x20; size_t bo=0,bs=0;
            if (parse_audio_header(&out.audio[0], out.audio.size(), rate, ch, inter, bo, bs)) {
                out.audio_rate = rate; out.audio_channels = ch; out.interleave = inter;
            }
        }
    }
    return !out.video.empty();
}

} // namespace m360
