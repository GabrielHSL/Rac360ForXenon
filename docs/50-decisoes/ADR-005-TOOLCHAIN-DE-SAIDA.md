# ADR-005 · Toolchain de saída: xsdk + XEX2 não assinado

- **Status:** Aceito
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** ADR-001 (alvo RGH/JTAG)

## Contexto

O alvo é `.xex` em console RGH/JTAG. Existem o xsdk/x360-sdk (abertos, MIT), o
XDK oficial (proprietário, usado pelo bt3xbx via Wine), o OXDK (cross-compilação
do XDK), a libxenon (bare-metal via Xell) e o OpenXeChain/SynthXEX (LLVM + XEX2).

## Decisão proposta

- **Compilador:** `powerpc-xsdk-elf-gcc` (GCC 15 do xsdk), big-endian, C++23,
  newlib/libstdc++.
- **Runtime do console:** kernel retail + XAM pelo xsdk.
- **GPU:** camada `xsdk/gpu.h` (comando direto ao Xenos); avaliar `vulkan4xenon`
  se o renderer vier de Vulkan.
- **Empacotamento:** `tools/elf2xex.py` → XEX2 não assinado, não comprimido.
- **Execução:** dashboard RGH/JTAG (ex.: Aurora) via FTP/xbdm.
- **Não usados no produto:** XDK e OXDK (proprietários/não redistribuíveis).
  libxenon fica para experimentos bare-metal (ELF via Xell).

## Consequências

- Sem compressão LZX e sem ícone no XEX inicial.
- Dependência da maturidade do xsdk (GPU, áudio, threading), validada no console.
- O XDK segue como referência de comparação e de comportamento.

## Alternativas consideradas

- XDK + OXDK: mais maduro (bt3xbx usou), porém proprietário e não distribuível.
- libxenon: simples, mas sem XEX e sem kernel/XAM.
