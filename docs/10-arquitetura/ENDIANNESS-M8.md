# Endianness do port no 360 (M8.2)

- **Status:** modelo A decidido (ADR-011) e implementado; falta a validação de um nível no console
- **Data:** 2026-12-16 (atualizado em 2026-12-18)
- **Relacionado:** ADR-006, P13, P25

## O problema, medido

O port roda no PPC **big-endian** e a memória do jogo guarda os dados como o
PS2 os gravou, **little-endian**. Boot de 2026-12-16 no console
(`out/work/console-logs/default.log`):

- executável carregado, display headless, modo de vídeo lido;
- laço de 14.373 leituras de disco falhas:
  `disc read of 2717908992 sectors at 490209280 failed`;
- os parâmetros estão trocados de byte: `0xA2000000` é `162` setores e
  `0x1D380000` é o setor `14365` na ordem little-endian.

Ou seja: o jogo pede **162 setores no setor 14365** e o host big-endian lê os
campos com bytes invertidos.

## Os dois modelos possíveis

### A. Memória do guest fiel ao PS2 (LE), swap em cada acesso

O conteúdo da memória do jogo fica exatamente como o PS2 o tinha; todo acesso
tipado do código traduzido (e do runtime) passa por helpers de load/store por
largura que invertem os bytes no host BE.

- Prós: é o modelo semanticamente exato (visões byte/word/struct do mesmo dado
  continuam certas); sem conversor por formato; a memória carregada do disco é
  copiada crua; o build x86 continua correto (helpers viram no-op).
- Contras: todo acesso precisa passar por helper, inclusive acesso a campo de
  struct e lvalue (precisa do hostgen no `lv()`/deref); custo por acesso;
  o runtime C++ que lê memória do jogo direto também precisa dos helpers.

### B. Memória do guest convertida para BE na entrada, código roda nativo

Os dados são convertidos quando entram (executável, setores do disco, assets) e
o PPC lê nativamente; as fronteiras de byte (texturas, strings) são tratadas
caso a caso.

- Prós: zero custo em acessos; o código gerado e o runtime ficam como estão.
- Contras: exige conversor por formato; o mesmo dado lido como byte e como word
  fica ambíguo (a razão do critério do M8 ser "carrega um nível sem corrupção");
  bitfields e punning precisam de regra; qualquer formato novo é trabalho novo.

O ADR-006 descreve as duas coisas juntas (helpers de acesso **e** conversão na
ingestão); falta escolher qual é a fronteira principal.

## O que decide: o inventário de acessos

Medir, no código gerado do rac1-pal e no runtime:

1. quantos acessos passam por `GREF(T, ...)` e quais tipos/larguras;
2. quantos acessos a campo de struct existem por `G(...)` (o que o helper
   central cobriria no modelo A);
3. quantos `memcpy`/`memset` ligam disco/ELF a memória do guest;
4. quantos pontos leem `openrac_guest_base + endereço` direto (runtime e host C);
5. onde o mesmo dado é lido com larguras diferentes.

## Plano para evitar retrabalho

1. **Inventário** (este documento recebe os números).
2. **Protótipo na trilha de boot**: o oráculo é a leitura atual - deve pedir
   162 setores no setor 14365 - exercitando executável e tabela do disco antes
   de qualquer asset.
3. **Fechar o modelo** (A ou B) e registrá-lo num ADR.
4. **Conversores/testes diferenciais** por formato, com o build x86 de
   referência e um nível carregado como critério de saída do M8.

Nenhuma conversão é feita offline no `out/extract`: a conversão acontece na
carga, para haver uma fonte de verdade.

## Inventário (2026-12-16, rac1-pal gerado: 398 arquivos)

| Medida | Número |
|---|---|
| `GREF(T, ...)` | **81.425** |
| acesso a campo depois de `G(...)` (`->`) | **98.806** |
| cast `((T *)G(...))` | 65.379 |
| `memcpy`/`memset`/`memmove` (com `G(`) | 115 (112) |
| tipos distintos com cast via `G` | **2.009** |
| usos diretos de `openrac_guest_base` fora de testes | 15 |

Os `GREF` por tipo: `float` 31.987, `int` 15.540, `f32` 8.911, `gaddr` 7.915,
`unsigned char` 4.002, `s32` 2.730, `short` 1.722, `unsigned short` 1.215,
`char` 1.129, `unsigned int` 824, `long long` 767, `u128` 451, `u32` 372,
`unsigned long long` 304. Os tipos mais acessados por ponteiro: `Hero` 17.771,
`Moby` 8.631, `Vec4f` 5.241, `PadState` 1.248, `McState` 618.

### Leitura dos números

- São ~180 mil pontos de acesso tipado, mas **todos são gerados pelo
  hostgen**: no modelo A a troca entra uma vez no emissor de load/store, não
  em 180 mil lugares à mão.
- Há **mistura de larguras sobre os mesmos dados** (bytes e quadwords: `u8`
  4.002 contra `u128` 451, `long long` 767, `float` 31.987): no modelo B cada
  um desses seria uma decisão de formato, e uma errada corrompe o nível em
  silêncio.
- Os 2.009 tipos distintos confirmam que a conversão por formato do modelo B é
  trabalho aberto e arriscado; o modelo A troca isso por helpers por largura
  (8/16/32/64/128), que o PPC já tem em instrução (`lwbrx`/`stwbrx`).
- O modelo A também toca o C escrito à mão: 1.388 usos de `GREF` em
  rac1+common+runtime (3.173 com rac2/rac3), mecanizáveis por um script de AST
  (clang), mas trabalho real. No modelo B esse C fica intocado.
- O custo do modelo A é por acesso: precisa ser medido no console antes de
  fechar (mesmo método do P19).

**Decisão:** modelo A, no ADR-011 (aceito em 2026-12-16).

## Execução (2026-12-16)

- **Código gerado:** o `hostgen` emite `openrac_ld_*`/`openrac_st_*` em leitura,
  atribuição, composta e `++`/`--` (323 testes OK).
- **C escrito à mão:** 1.254 dos 1.388 `GREF` de rac1+common+runtime reescritos
  para os helpers (os restantes são de 1 byte, que não troca). Casos especiais
  tratados à mão: `&GREF` (2), macros lvalue `U32/S32/F32/...` e `CARD_WORD`,
  macros de tela (`SCREEN_LEFT/TOP`) e referências C++ (`options_menu`,
  `mod_ui`).
- **Camada de assets:** `ByteView::read/read_array` e `ByteWriter::put/put_at`
  convertem escalares com `from_le`/`to_le`; o `static_assert` de host
  little-endian saiu.
- **Builds:** 360 e PC linkam; testes do runtime no PC 5/5.

### Resta (M8.2 aberto)

- Records lidos como bloco por `ByteView::read`: em 2026-12-18, os conversores
  que faltavam foram escritos (`CamRecord`, `ChunkHeader`, `DirLightSet`,
  `FxEntry`, os dois `FxTextureEntry`, `GadgetEntry`, `LevelCoreHeader` com o
  `ArrayRange`, `MobyClassHeader`, `MobyFrameHeader`, `MobyPacketEntry`,
  `MobyScaleRecord`, `MobyTrans`, `MobyTransRecord`, `Shape`, `ShrubInstance`,
  `ShrubPacketEntry`, `SkyClusterHeader`, `SkyTextureDef`, `SkyVertex`,
  `TfragLight`, `TieAdGifs`, `TieDinkyVertex`, `TieFatVertex`, `TieInstance`,
  `TiePacketHeader`), além dos que já existiam. A varredura de todos os
  `read<T>`/`read_array<T>` do port agora só deixa sem conversor escalares
  (`from_le` genérico), `Vec4`/arrays (a sobrecarga de `std::array` converte
  elemento a elemento) e records só de bytes (`MobyMatrixTransfer`,
  `OcclusionMask`, `SkyFace`, `SkyVertexAttr`, `TfragRgba`, `TieStrip`,
  `TieUnpackHeader`). O que falta é a validação real: carregar um nível no
  console sem corrupção (depende do renderer).
- C host que recebe `openrac_guest_base` direto: `front_end.c` (hero
  attachments) passou a ir por `G()` na sessão 70. `mods.cpp` e `asm_part.h`
  são não-boot e não têm o que corrigir no 360: não há carregamento dinâmico de
  mods no console (o shim de `dlfcn.h` é stub) e o `asm_part.h` só existe para
  as partes em Android.
- **`memcpy` entre memória do guest e variáveis do host**: 166 sítios no
  rac1+common+runtime; 76 revistos e convertidos (lotes 1–8: kernel, guest.cpp,
  world, render/vector/strips, collision, graph/vu0/pad/mc/frame, menus,
  partículas/efeito). Restam 90 cópias que são de bytes, quadwords ou buffers
  opacos (imagens salvas de região, blocos de câmera, strings), corretas como
  estão; nenhum `memcpy(&escalar, G(...))` sobrou.

### Palavras de código e slots de frame (2026-12-19, console)

Dois bugs só no big-endian, achados no primeiro carregamento de nível no
console, confirmam a regra: **toda palavra lida de dados do jogo passa pelo
`from_le`, mesmo quando o leitor parece "só copiar bytes"**.

- **Código do jogo lido como palavra:** o pareamento de funções/globais lê as
  instruções MIPS do executável (`exe_code`) e dos programas de nível (do
  disco) por palavra. Com `memcpy` cru, o PPC via as instruções trocadas e
  nenhum endereço global era pareado (`level program 0: ... 0 global addresses
  relocated` no console; 1523 no PC) - e o carregador de nível lia ponteiros
  não relocados. Agora `exe_word`, `exe_code_word`, `chunk_word`,
  `matches_at`, a imagem do código estrangeiro e o cabeçalho de seções do
  programa de nível usam `openrac_ld_u32`. Regra: as palavras vêm das mesmas
  fontes LE do resto dos dados, então valem os mesmos helpers.
- **Slots de frame do `hostgen`:** o prólogo de parâmetros mantidos no frame e
  a inicialização de locais/estáticos com inicializador gravavam com `GREF`
  nativo enquanto todas as leituras do mesmo slot usam `openrac_ld_*`. Agora
  os dois caminhos usam `self.store` (`openrac_st_*`), com testes no
  `test_hostgen`. Restam `GREF` de agregados (128 bits e records), que são
  cópia de bytes.
