# Lane oficial XDK + Wine (Direct3D / APIs XDK reais)

Este diretório implementa um lane de build **opcional** que usa o **XDK oficial do
Xbox 360** (Microsoft) rodando sob **Wine** no Linux — o mesmo mecanismo usado pelo
Omni360 (`/home/gabriel/Documentos/Omni360/tools/build_linux.py`) e pelo bt3xbx.

Por que isso existe: o lane padrão do projeto usa `xsdk`/libxenon (livre, ADR-005),
que não expõe D3D9 real. Para um renderer Direct3D (e outras APIs XDK reais: XAudio2,
XInput, xgraphics) o caminho comprovado é compilar com `cl.exe`/`link.exe`/`imagexex.exe`
do XDK oficial sob Wine.

## O que NÃO é

- Não é Docker no sentido do Omni360: o Omni360 não usa Docker; ele usa Wine + XDK.
  Aqui o Docker é só um invólucro reprodutível (wine + winbind/`ntlm_auth` + python3).
- Não redistribui o XDK/VS/Windows SDK (proprietários). Eles são montados pelo dev,
  read-only, nunca versionados.

## Requisitos

- Docker (para o caminho reprodutível) **ou** Wine + `winbind` (`ntlm_auth`) + Python 3 no host.
- Uma instalação do XDK oficial (ex.: 21256) com `bin/win32/{cl,link,lib,imagexex}.exe`.
- Headers do VS2010 (`VC/include`) e do Windows SDK 7.0A (`Include`) — normalmente ao
  lado do XDK numa instalação Windows, como no Omni360.

## Uso

```bash
# 1) construir a imagem (uma vez)
docker build -t rac360-xdk-wine tools/xdk-wine

# 2) compilar o probe D3D9 (prova o lane)
export XDK="/media/$USER/<win>/Program Files (x86)/Microsoft Xbox 360 SDK"
./tools/xdk-wine/run.sh --sample d3d9_probe

# saída: build-xdk-wine/d3d9_probe/d3d9_probe.xex
```

Sem Docker (host com wine+winbind):

```bash
python3 tools/xdk-wine/build.py --xdk "/caminho/para/XDK" --sample d3d9_probe
```

## Probe D3D9 (`samples/d3d9_probe`)

Programa mínimo que faz `Direct3DCreate9` → `CreateDevice` (1280x720) → clear/present
(azul). Confirma que headers/libs D3D9 reais do XDK funcionam no console. Sai ao
pressionar qualquer botão (ou volta ao app padrão). Log: `game:\d3d9_probe.log`.

## Smoke GL→D3D9 (`d3d9_gl_smoke`)

Smoke do backend `tools/port-build/src/gl360/d3d9_gl.{h,cpp}` (GL do renderer sobre D3D9 real):
`glClear` vermelho + `glReadPixels` + log `game:\d3d9_gl_smoke.log`. Primeiro passo do P34b
(renderer DirectX).

## Como estender para o renderer DirectX do port

1. Confirmar o probe no hardware (este lane).
2. Implementar um backend D3D9 real (ex.: `port/renderer/d3d9_xdk/`) usando a API D3D9
   do XDK (device, RT, shaders HLSL compilados, buffers/texturas) — equivalente em
   função ao `renderer/gl`/`vk_gl`, mas pela D3D9 oficial.
3. Compilar/linkar esse backend pelo `build.py` (ou um alvo dedicado) contra
   `d3d9.lib d3dx9.lib xgraphics.lib ...` e empacotar com `imagexex.exe`.

O lane xsdk/libxenon existente permanece o padrão aberto; este lane é opt-in para
acesso a APIs XDK reais (ver ADR-014).
