# Plataforma XDK/D3D9 (D1)

Mapeamento do lane XDK+Wine+D3D9 (C++03, VS2010/XDK 21256) para as necessidades do port.

## Módulos (`tools/port-build/src/gl360/`)

| Necessidade do port | Módulo XDK | Estado |
|---|---|---|
| Filesystem (read/list/exists) | `xdk_fs.{h,cpp}` | D1.1 ok (CreateFileA/FindFirstFileA; fallback stdio no host) |
| Log | `xdk_log.{h,cpp}` | D1.1 ok (OutputDebugStringA + arquivo) |
| Tempo/ticks | `xdk_time.{h,cpp}` | D1.2 base (QueryPerformanceCounter) |
| Input (gamepad) | `xdk_input.{h,cpp}` | D1.2 base (XInput) |
| Áudio PCM16 48k stereo | `xdk_audio.{h,cpp}` + `xdk_audio_bridge.cpp` | D1.2 base (XAudio2, cópia interna de buffers) |
| Vídeo/present | `xdk_video.{h,cpp}` sobre `d3d9_gl` | D1.2 base |
| File IO por offset (disc/ISO) | `xdk_file_io.cpp` (`openrac_file_*`) | D1.3 base (CreateFileA/SetFilePointer/ReadFile) |
| Fachada | `xdk_platform.{h,cpp}` | D1.3 base |

## Símbolos/contratos relevantes do port

- `openrac::platform` (clock/pump/window/pad/input/audio/display) — C++17/SDL no port; no XDK será substituído por adaptação C++03 (`xdk_*`) ou shims específicos na fase D6.
- `openrac_xsdk_audio_start/push/queued` — ponte C usada pelo port no xsdk; fornecida no XDK por `xdk_audio_bridge.cpp`.
- `openrac_file_open/read_at/close` — ponte C usada pelo port no xsdk; fornecida no XDK por `xdk_file_io.cpp`.
- `openrac::gl` — implementado por `d3d9_gl.cpp` (D3).

## Limitações conhecidas
- Sem SDL; sem xsdk headers/libs no alvo XDK.
- Port principal é C++20: integração completa fica para D6 (compat C++03/slices).
- Áudio: sem mixer próprio do port ainda; bridge aceita PCM push.
- FS: paths normalizados para `game:\`/`hdd:\`.
