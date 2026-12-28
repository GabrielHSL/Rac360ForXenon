# ADR-014 · Lane opt-in oficial XDK + Wine para D3D9/APIs XDK

- **Status:** Aceito
- **Data:** 2026-12-22
- **Relacionado:** ADR-005 (toolchain de saída xsdk), ADR-007 (renderização), ADR-013 (GPU vulkan4xenon)

## Contexto

O lane padrão (ADR-005) usa `xsdk`/libxenon (GCC, livre, redistribuível), com GPU via
`vulkan4xenon`/GL replay (`__XSDK__`). Esse lane não expõe a D3D9 real do Xbox 360:
o ambiente livre limita o acesso a APIs XDK proprietárias (D3D9, XAudio2, XInput,
xgraphics).

O Omni360 (`/home/gabriel/Documentos/Omni360/`, referência local) e o bt3xbx (S14 da
análise) comprovam o caminho no Linux: rodar os binários do **XDK oficial** (21256)
`cl.exe`/`link.exe`/`lib.exe`/`imagexex.exe`/`Bundler.exe` sob **Wine**, linkando as
libs reais (`d3d9.lib`, `d3dx9.lib`, `xgraphics.lib`, `xboxkrnl.lib`, ...). O Omni360
não usa Docker; ele usa Wine + `winbind` (`ntlm_auth`) e um shim que aplica patch no
`mspdbXX.dll` (quirk de RPC/PDB no Wine).

## Decisão

- Adotar um **lane opt-in** `tools/xdk-wine/` que compila alvos 360 com o XDK oficial
  sob Wine (modelo do `Omni360/tools/build_linux.py`), empacotado de forma
  reprodutível por Docker (wine + winbind + python3). O Docker é invólucro; a peça
  chave é o XDK oficial.
- O **XDK/VS2010/Windows SDK são fornecidos pelo desenvolvedor**, montados read-only;
  nada proprietário é versionado nem redistribuído.
- O lane xsdk/libxenon **permanece o padrão** aberto/redistribuível do produto. O lane
  XDK é usado para bring-up e para backends que exijam APIs XDK reais (primeiro alvo:
  renderer Direct3D9).
- Primeiro artefato do lane: `tools/xdk-wine/samples/d3d9_probe/` (probe D3D9 mínimo),
  que valida `Direct3DCreate9`/`CreateDevice`/clear/present no hardware real.

## Consequências

- Desbloqueia renderer DirectX (D3D9 real) e outras APIs XDK, contornando a limitação
  do ambiente livre no Linux.
- Introduz dependência de SDK proprietário para quem usar este lane (aceitável por ser
  opt-in e não redistribuído). O produto continua buildável pelo lane xsdk.
- Evolui o ADR-005: xsdk segue padrão; XDK oficial passa de "só referência" a
  "referência + lane opt-in de build" para casos que exigem API real.

## Alternativas consideradas

- Ficar só no xsdk/vulkan4xenon: mantém abertura, mas não entrega D3D9 real.
- Migrar tudo para XDK oficial: dá D3D9, mas torna o build dependente de SDK
  proprietário (rejeitado como padrão; aceito como opt-in).
- Usar apenas Wine sem Docker: funciona (é o que o Omni360 faz), mas menos
  reprodutível; o lane suporta os dois modos.
