# Diferenças de arquitetura PS2 → Xbox 360 (reconciliado)

Documento de origem: `references/diferencas_arquitetura_ps2_xbox360.txt` (cópia local
não versionada; fornecido pelo mantenedor, S15). Aqui ele é cruzado com as fontes
S01–S22; o que foi verificado, o que é nuance e o que foi corrigido está marcado.

## 1. Comparativo de hardware

| Componente | PlayStation 2 | Xbox 360 | Impacto no port |
|---|---|---|---|
| CPU | EE R5900, MIPS III + MMI, 294,912 MHz, 1 núcleo | Xenon, PowerPC, 3 núcleos × 2 threads, 3,2 GHz, in-order | Troca de ISA e de modelo de concorrência |
| Endianness | Little-endian | **Big-endian** | Conversão obrigatória de dados, structs e ponteiros |
| SIMD | MMI (128 bits) + VU0/VU1 (VLIW 128 bits) | VMX128 (AltiVec estendido, **128 registradores**) | Reescrever intrínsecos e traduzir microprogramas VU |
| Memória | 32 MB RDRAM + 4 MB VRAM + 16 KB scratchpad | 512 MB GDDR3 unificados + 10 MB eDRAM | Emular mapa do PS2; otimizar banda e cache |
| GPU | GS, rasterizador fixo | Xenos, shaders unificados (SM3) | Traduzir GS para shaders/estado de GPU |
| Ponto flutuante | Regras próprias, não IEEE estrito | IEEE com peculiaridades (ver §4) | Software float do PS2 onde a fidelidade exigir |
| Áudio | SPU2, 48 vozes ADPCM/VAG, 2 MB | XMA por hardware + XAudio2 por software | Decodificar VAG para PCM na CPU |
| I/O | IOP + SIF/RPC | Kernel/XAM direto, sem IOP | Portar chamadas e serviços |

## 2. Os sete pontos críticos

### A. Endianness (LE → BE)
- Dados vindos de arquivos do PS2 (modelos, texturas, scripts, ELF/IRX) chegam invertidos.
- Bitfields e unions com visões de largura diferente mudam de ordem.
- Solução em camadas: macros de swap na I/O, `__builtin_bswap32`/intrínsecos PPC,
  e nas visões o método documentado pelo bt3xbx (S14): `PS2_LOW`, `PS2_LD64`,
  `PS2_TAG32`, `#ifdef PORT_BIG_ENDIAN` para permutar campos, e
  `#pragma bitfield_order(lsb_to_msb)` no MSVC do XDK.
- Detecção: rastreio da última gravação por byte + detector de visões +
  comparação entre build x86 e build PPC (S14, seção 5).

### B. Pipeline gráfico: GS → Xenos
- No PS2 a VU1 transforma vértices e manda pacotes GIF ao GS; no 360 a Xenos exige
  vertex/pixel shaders.
- O GS escreve direto nos 4 MB de VRAM; a Xenos desenha em eDRAM e exige
  **resolve** explícito para virar textura.
- Alpha do GS vai até 0x80; no destino a escala é 0–255 (multiplicar por 2).
- Três estratégias possíveis para nós: emular o GS (fiel, pesado), reimplementar
  os efeitos num renderer de alto nível (rápido, menos fiel) ou gravar e
  redesenhar lotes do GS (meio-termo usado pelo bt3xbx).

### C. SIMD e matemática vetorial
- Alinhamento de 16 bytes é obrigatório nos dois lados.
- VU0 (vadd, vmul, vmadd) mapeia para `XMVECTOR`/`XMMATRIX` ou intrínsecos `__vmx*`.
- Armadilha de float: divisão por zero ou raiz de negativo pode gerar NaN no 360
  e quebrar física; no PS2 o comportamento é outro.

### D. Modelo de memória
- PS2 segregado vs. UMA no 360.
- Xenon é in-order: cache miss dói; usar `__dcbt` e estruturas contíguas.

### E. Concorrência
- 1 núcleo com troca cooperativa no PS2 vs. 6 threads de hardware e modelo de
  memória fracamente ordenado no 360.
- Usar `__lwsync()`/`MemoryBarrier()` ao compartilhar buffers entre threads de CPU
  e GPU.

### F. Áudio
- SPU2 decodifica ADPCM em hardware; o 360 só decodifica XMA em hardware.
- VAG/ADPCM precisa ser decodificado para PCM na CPU e enviado ao XAudio2 (ou ao
  áudio do xsdk).

### G. Armazenamento e I/O
- Sem IOP no 360: arquivos via kernel/XAM (`CreateFile`/`ReadFile`/`fopen`),
  controles por XInput, saves por perfil.

## 3. SDKs e bibliotecas

| Opção | Estado | Uso no projeto |
|---|---|---|
| **xsdk** (S08) | Aberto (MIT), gera XEX2 não assinado para RGH/JTAG, kernel retail, GPU Xenos, áudio, threads | **Caminho principal** |
| x360-sdk (S07) | Fork do xsdk pela OpenPak | Referência secundária |
| XDK oficial | Proprietário, usado pelo bt3xbx (S14) | Não redistribuível; evitar |
| **OXDK** (S16) | Cross-compila XDK em Linux/macOS com clang + LLVM Xenon; exige o XDK do usuário | Alternativa só se o mantenedor tiver XDK |
| libxenon (S01) | Bare-metal via Xell, gera ELF | Experimentos de baixo nível |
| SDLx360 / SDL-xenon (S02/S03) | SDL sobre XDK ou xsdk | Camada de plataforma |
| OpenXeChain / SynthXEX (S20) | LLVM para 360 + construtor XEX2 | Referência de formato XEX |
| xenon-forge / openxbdm (S21/S22) | Toolchain e debug monitor abertos | Referência de tooling |

## 4. Nuances e correções ao documento original

1. **FPU do 360 não é "IEEE padrão com flush-to-zero".** O bt3xbx (S14) documenta
   que o 360 arredonda add/mul para zero e divide no mais próximo, e que não há
   suporte a denormais em hardware. O PS2 tem regras próprias (VU com modos de
   saturação/maxfloat). Conclusão: usar uma camada de float do PS2 (software)
   onde a fidelidade importa, e não assumir equivalência IEEE.
2. **"PS2 não gera NaN/Infinito"** é um aviso útil, não regra absoluta: depende do
   modo e da unidade (EE FPU × VU). Tratar como divergência a testar.
3. **Alpha 0x80** é específico do GS; a conversão ×2 é para o destino.
4. **OXDK não é um XDK**: é um wrapper de cross-compilação (clang + LLVM patchado
   para ABI Xenon) que precisa das bibliotecas do XDK do usuário.
5. **VMX128 do Xenon tem 128 registradores vetoriais**, diferente do AltiVec
   padrão de 32.
6. **Xenon é in-order com SMT de 2 threads por núcleo**, não um OoO como os
   consoles seguintes.

## 5. Implicações para a arquitetura do Rac360ForXenon

- Endianness é decisão de fundação (R01): o modelo de memória do port precisa ser
  desenhado para BE desde o início, não corrigido depois.
- Renderização (R02) é a maior incógnita: escolher entre emular o GS ou
  reimplementar os efeitos.
- A camada de plataforma deve ser isolável (como no OpenRAC) para trocar SDL3 por
  SDL-xenon, Vulkan por vulkan4xenon ou a GPU do xsdk.
- A toolchain de saída é o xsdk (S08), com o XDK/OXDK apenas como referência.
