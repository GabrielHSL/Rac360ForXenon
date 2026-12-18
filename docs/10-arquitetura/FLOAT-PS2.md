# Float do PS2: EE, VU e os modelos do port

- **Status:** análise das fontes feita; comportamento do hardware é TBD (P14)
- **Data:** 2026-12-18
- **Relacionado:** ADR-006 (ponto 6), P14, M9, `platform/include/rac/platform/ps2float.h`,
  `port/common/ps2_float.h`

## O problema

O port roda o código do jogo em floats nativos do host. Quem arredonda, então,
é a unidade do host: no PC, o IEEE 754 (par mais próximo); no Xenon do 360, uma
FPU que **arredonda soma e multiplicação para zero e não trata denormais em
hardware** (S15 via `DIFERENCAS-PS2-XBOX360.md`). O PS2 não é nenhum dos dois:
ele tem a FPU do EE (COP1) e os VU0/VU1, que fazem contas de float diferentes
entre si. Este documento separa os modelos e registra o que está provado.

## Os modelos, um a um

### 1. FPU do EE (COP1)

O MIPS R5900 tem uma FPU de precisão simples com registradores FPR,
acumulador e o registro de controle FCR31. Como o projeto não tem um PS2 para
medir, a referência disponível é a implementação do PCSX2 (S19,
`pcsx2/FPU.cpp`), que modela:

- **entrada:** denormal (expoente 0) é lido como zero do sinal
  (`fpuDouble`: `f &= 0x80000000`); infinito ou NaN (expoente 0x7f8) é lido
  como o maior float finito do sinal (`|0x7f7fffff`);
- **operações:** soma, subtração, multiplicação, divisão e raiz em `float` do
  host (um arredondamento, o do host: par mais próximo no x86);
- **saída:** estouro vira ±`0x7f7fffff` (saturação); denormal vira zero do
  sinal (`checkUnderflow`); divisão por zero dá ±`0x7f7fffff` com as flags
  `D`/`I` do FCR31;
- `SQRT.S` de negativo usa `|x|` e liga a flag `I`; `RSQRT.S` é
  `fs / sqrt(|ft|)`;
- os bits de modo de arredondamento do FCR31 **não** são modelados nesse
  caminho do PCSX2 (ele usa o arredondamento do host).

Isso é o modelo de um emulador de referência, não uma medida: o PCSX2 é
evidência forte, mas não prova. O que ele diz sobre denormais e infinito/NaN
coincide com o modelo do port (abaixo) na direção: o EE não tem denormais nem
infinito/NaN "de verdade" no modelo adotado.

### 2. VU0/VU1 em macro-modo

Os vetores têm float próprio, não-IEEE. O modelo do port
(`port/common/ps2_float.h`, do ReRAC, validado casando os bytes do jogo no
lighting pré-cozido e no `ftoi` da animação):

- expoente 0 é zero, expoente 255 é valor ordinário: sem denormal, NaN ou
  infinito;
- todo resultado trunca (arredonda para zero); estouro satura em `0x7fffffff`;
- o somador descarta bits do menor operando mais de um bit abaixo do maior e
  devolve o maior intacto quando os expoentes distam 25 ou mais;
- o multiplicador raramente desvia do produto exato truncado (não modelado).

### 3. O nosso `rac::ps2float` (camada de plataforma)

IEEE 754 binário32 de verdade: par mais próximo, empate no par, denormais
mantidos por padrão (ou zerados por modo), NaN/infinito reais. Serve de
referência para os testes da própria plataforma; **não é uma alegação sobre o
EE**. Soma, subtração e multiplicação são exatas (o resultado em double cabe em
53 bits e é arredondado uma vez); `sqrt` também é corretamente arredondada
(53 >= 2·24 + 2 garante que o arredondamento duplo não muda o resultado);
`div` pode diferir no último bit por arredondar duas vezes (TBD).

### 4. O Xenon do 360 (hardware de destino)

Arredonda soma e multiplicação para zero e não trata denormais em hardware
(S15). É a unidade que executa o float do jogo no console: mais perto do VU no
arredondamento do que do EE, mas com denormais que o VU não tem.

## O que o jogo usa hoje

- Dados pré-cozidos (lighting, animação avaliada): o modelo do port
  (`openrac::ps2`), correto para o VU que os gerou.
- Código C do jogo que rodava no EE: float nativo do host. No PC é IEEE; no
  360 é o Xenon. Se o jogo depender do arredondamento do EE, o 360 pode
  divergir do PC em silêncio.

## TBD (P14)

- Confirmar em hardware (um PS2) o modo de denormais e NaN do EE, o sinal do
  NaN de operação inválida e o arredondamento de `div`/`sqrt`.
- Os modos de arredondamento do FCR31 (bits 0–1) e o default do jogo.
- Se o jogo depende do arredondamento do EE a ponto de valer um modelo
  explícito no 360 (custaria cobrir as operações de float do código gerado).

Fontes: S19 (PCSX2, `pcsx2/FPU.cpp`), S15 (guia PS2 → 360, sobre o Xenon),
ReRAC/OpenRAC para o modelo do VU (`port/common/ps2_float.h`).
