// Minimal D3D9 bring-up probe for the official Xbox 360 XDK lane.
// Built with the MS XDK toolchain under Wine (see tools/xdk-wine/).
// Purpose: prove the official D3D9 headers/libs/device work on real hardware,
// as the first step toward a Direct3D renderer backend for the port.

#include <xtl.h>
#include <d3d9.h>
#include <stdio.h>
#include <string.h>

namespace {
void log_line(const char* msg) {
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
    HANDLE f = CreateFileA("game:\\d3d9_probe.log", GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        SetFilePointer(f, 0, NULL, FILE_END);
        DWORD written = 0;
        WriteFile(f, msg, (DWORD)strlen(msg), &written, NULL);
        WriteFile(f, "\r\n", 2, &written, NULL);
        CloseHandle(f);
    }
}
} // namespace

void __cdecl main() {
    log_line("d3d9_probe: start");

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) {
        log_line("d3d9_probe: Direct3DCreate9 failed");
        return;
    }
    log_line("d3d9_probe: Direct3DCreate9 ok");

    D3DPRESENT_PARAMETERS pp;
    ZeroMemory(&pp, sizeof(pp));
    pp.BackBufferWidth = 1280;
    pp.BackBufferHeight = 720;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;

    D3DDevice* dev = NULL;
    HRESULT hr = d3d->CreateDevice(0, D3DDEVTYPE_HAL, NULL,
                                   D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    if (FAILED(hr) || !dev) {
        char buf[128];
        sprintf(buf, "d3d9_probe: CreateDevice failed hr=0x%08lX", (unsigned long)hr);
        log_line(buf);
        d3d->Release();
        return;
    }
    log_line("d3d9_probe: CreateDevice ok (1280x720)");

    const DWORD clear_color = D3DCOLOR_XRGB(24, 96, 160); // visible blue = D3D9 path alive
    for (;;) {
        dev->Clear(0, NULL, D3DCLEAR_TARGET, clear_color, 1.0f, 0);
        dev->Present(NULL, NULL, NULL, NULL);

        // Exit on any controller button so it can be tested hands-off with a reboot otherwise.
        for (DWORD port = 0; port < XUSER_MAX_COUNT; ++port) {
            XINPUT_STATE state;
            ZeroMemory(&state, sizeof(state));
            if (XInputGetState(port, &state) == ERROR_SUCCESS && state.Gamepad.wButtons != 0) {
                log_line("d3d9_probe: input received, exiting");
                dev->BlockUntilIdle();
                dev->Release();
                d3d->Release();
                XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
                return;
            }
        }
    }
}
