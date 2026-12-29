#include "xdk_audio.h"
#include <string.h>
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
static CRITICAL_SECTION g_lock;
static bool g_lock_init = false;
#endif

bool init() {
    if (g_inited) return true;
#ifdef _XBOX
    if (!g_lock_init) { InitializeCriticalSection(&g_lock); g_lock_init = true; }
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
    if (g_voice) { g_voice->Stop(0); g_voice->DestroyVoice(); g_voice=NULL; }
    if (g_master) { g_master->DestroyVoice(); g_master=NULL; }
    if (g_xaudio) { g_xaudio->Release(); g_xaudio=NULL; }
    if (g_lock_init) { DeleteCriticalSection(&g_lock); g_lock_init=false; }
#endif
    g_inited = false;
}

void pump() {
    /* XAudio2 runs on its own engine thread; nothing needed here for now. */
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
    XAUDIO2_BUFFER buf;
    memset(&buf, 0, sizeof(buf));
    buf.AudioBytes = (UINT32)(frame_count * 2 * sizeof(int16_t));
    buf.pAudioData = (const BYTE*)samples;
    /* Submit a copy? XAudio2 reads the buffer until played. We must keep it alive.
       For now, copy into a static ring is needed; this stub only supports fire-and-forget
       when caller keeps memory alive. */
    HRESULT hr = g_voice->SubmitSourceBuffer(&buf);
    if (FAILED(hr)) return 0;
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
