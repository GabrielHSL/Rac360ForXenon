# ADR-006 · Endianness: modelo big-endian explícito

- **Status:** Aceito
- **Aprovado em:** 2026-12-15
- **Data:** 2026-12-15
- **Relacionado:** R01, ADR-004

## Contexto

O PS2 é little-endian e os dados do jogo (assets, tabelas do executável, structs,
saves) assumem essa ordem. O Xenon é big-endian. O bt3xbx (S14) documentou as
classes de problema e as ferramentas que funcionaram num port real.

## Decisão proposta

1. **Memória do guest com ordem explícita:** todo acesso à memória do jogo passa
   por helpers de load/store por largura (8/16/32/64 bits) que aplicam swap no
   host big-endian. Nada de ler struct do PS2 com `memcpy` direto.
2. **Conversão por formato na ingestão:** cada formato de asset (modelo,
   textura, animação, colisão, som, fonte) tem conversor próprio, tipado a partir
   das structs da decomp, aplicado na carga.
3. **Correções localizadas no código:** `#ifdef PORT_BIG_ENDIAN` (ou
   `PORT_X360`) com a linha original preservada no `#else`; permutações de campos
   dentro da mesma palavra registradas numa lista com motivo.
4. **Bitfields explícitos:** sem depender da ordem do compilador; no MSVC do XDK
   `#pragma bitfield_order(lsb_to_msb)`, no GCC PPC ordem manual/reversão.
5. **Visões de largura diferente:** macros do tipo `PS2_LOW`, `PS2_LD64`,
   `PS2_TAG32` para leituras parciais de palavras.
6. **Float do PS2:** camada de aritmética própria (`ps2float`) onde a fidelidade
   exigir, porque o 360 arredonda add/mul para zero e não trata denormais em
   hardware.
7. **Ferramentas de detecção:** rastreio da última gravação por byte, detector de
   visões conflitantes, comparação entre build x86 (referência) e build PPC, com
   regras para eliminar falsos positivos.

## Consequências

- Custo concentrado na camada de I/O e nas visões, não espalhado pelo jogo.
- Performance: helpers inline e otimizados (VMX onde valer a pena).
- Necessidade de testes diferenciais contínuos entre x86 e PPC.

## Alternativas consideradas

- Trocar a ordem na extração e reescrever o jogo para BE: mudança enorme e não
  fiel à decomp.
- Byte-swap só nos assets: não cobre tabelas do executável, bitfields e punning.
