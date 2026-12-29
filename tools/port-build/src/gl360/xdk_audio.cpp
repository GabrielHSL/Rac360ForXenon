#include "xdk_audio.h"
#include <string.h>
#include <vector>
#include <list>
#ifdef _XBOX
#include <xtl.h>
#include <xaudio2.h>
#endif

namespace xdkaudio {

static bool g_inited = false;
#ifdef _XBOX
static IXAudio2* g_xaudio = NULL;
static IXAudio2MasteringVoice* g_master = NULL;
static IXAudio2SourceVoice* g_voice = NULL;
static std::list<std::vector<int16_t> > g_pending;
#endif

static void purge_played() {
#ifdef _XBOX
    if (!g_voice) { g_pending.clear(); return; }
    XAUDIO2_VOICE_STATE st;
    memset(&st,0,sizeof(st));
    g_voice->GetState(&st);
    size_t queued = (size_t)st.BuffersQueued;
    while (g_pending.size() > queued) {
        g_pending.pop_front();
    }
#endif
}

bool init() {
    if (g_inited) return true;
#ifdef _XBOX
    HRESULT hr = XAudio2Create(&g_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || !g_xaudio) return false;
    hr = g_xaudio->CreateMasteringVoice(&g_master);
    if (FAILED(hr) || !g_master) { g_xaudio->Release(); g_xaudio=NULL; return false; }

    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 48000;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = (wf.nChannels * wf.wBitsPerSample) / 8;
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;
    hr = g_xaudio->CreateSourceVoice(&g_voice, &wf, 0, XAUDIO2_DEFAULT_FREQ_RATIO, NULL, NULL, NULL);
    if (FAILED(hr) || !g_voice) {
        g_master->DestroyVoice(); g_master=NULL;
        g_xaudio->Release(); g_xaudio=NULL;
        return false;
    }
    g_voice->Start(0);
#endif
    g_inited = true;
    return true;
}

void shutdown() {
#ifdef _XBOX
    if (g_voice) { g_voice->Stop(0); g_voice->FlushSourceBuffers(); g_voice->DestroyVoice(); g_voice=NULL; }
    if (g_master) { g_master->DestroyVoice(); g_master=NULL; }
    if (g_xaudio) { g_xaudio->Release(); g_xaudio=NULL; }
    g_pending.clear();
#endif
    g_inited = false;
}

void pump() {
    purge_played();
}

void set_master_volume(float v) {
#ifdef _XBOX
    if (g_master) g_master->SetVolume(v);
#else
    (void)v;
#endif
}

int push_pcm16(const int16_t* samples, int frame_count) {
#ifdef _XBOX
    if (!g_inited || !g_voice || !samples || frame_count <= 0) return 0;
    purge_played();
    std::vector<int16_t> copy;
    copy.resize((size_t)frame_count * 2);
    memcpy(&copy[0], samples, (size_t)frame_count * 2 * sizeof(int16_t));
    g_pending.push_back(copy);
    const std::vector<int16_t>& held = g_pending.back();
    XAUDIO2_BUFFER buf;
    memset(&buf, 0, sizeof(buf));
    buf.AudioBytes = (UINT32)(held.size() * sizeof(int16_t));
    buf.pAudioData = (const BYTE*)&held[0];
    HRESULT hr = g_voice->SubmitSourceBuffer(&buf);
    if (FAILED(hr)) { g_pending.pop_back(); return 0; }
    return frame_count;
#else
    (void)samples; (void)frame_count; return 0;
#endif
}

int queued_frames() {
#ifdef _XBOX
    if (!g_voice) return 0;
    XAUDIO2_VOICE_STATE st;
    memset(&st,0,sizeof(st));
    g_voice->GetState(&st);
    return (int)st.BuffersQueued;
#else
    return 0;
#endif
}

} // namespace xdkaudio
