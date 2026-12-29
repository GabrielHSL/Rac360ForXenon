#pragma once
#include <stdint.h>
#include <stddef.h>

namespace xdkmovie {

struct Frame {
    const uint8_t* rgba; /* RGBA8888 */
    int width;
    int height;
    double pts_seconds;
};

class Player {
public:
    Player();
    ~Player();
    bool open_pss(const char* path, int audio_channel);
    bool open_pss_memory(const uint8_t* data, size_t size, int audio_channel);
    void close();
    bool is_open() const;
    /* Decode next frame into internal RGBA buffer. Returns false at end. */
    bool next_frame(Frame& out);
    /* Audio PCM 16-bit stereo 48kHz (if available). */
    const int16_t* audio_samples() const;
    size_t audio_sample_count() const;
    double fps() const;
private:
    void* impl_;
};

} // namespace xdkmovie
