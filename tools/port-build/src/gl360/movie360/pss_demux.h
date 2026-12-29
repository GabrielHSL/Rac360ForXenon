#pragma once
/* Minimal PSS demux for XDK (C++03, no assets deps). */
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace m360 {

struct PssStreams {
    std::vector<uint8_t> video; /* 0xE0 payloads */
    std::vector<uint8_t> audio; /* selected channel payloads (concatenated) */
    uint8_t audio_channel;
    uint32_t audio_rate;
    uint16_t audio_channels;
    uint16_t interleave;
    bool has_audio;
    PssStreams(): audio_channel(0), audio_rate(48000), audio_channels(2), interleave(0x20), has_audio(false) {}
};

/* Demux PSS bytes. Picks requested channel, else 0, else first. */
bool demux_pss(const uint8_t* data, size_t size, uint8_t want_channel, PssStreams& out);

/* Decode SPU ADPCM payload (after 0x28-byte SShd/SSbd header) to stereo int16 PCM. */
bool decode_pss_audio(const uint8_t* payload, size_t size, uint32_t& rate_out, uint16_t& channels_out,
                      std::vector<int16_t>& pcm_out);

} // namespace m360
