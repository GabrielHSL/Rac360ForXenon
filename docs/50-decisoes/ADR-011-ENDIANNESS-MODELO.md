# ADR-011 · Modelo de endianness: memória fiel ao PS2 com swap por acesso

- **Status:** Proposto (núcleo implementado; prova de boot pendente)
- **Data:** 2026-12-16
- **Relacionado:** ADR-006, P13, P25; `docs/10-arquitetura/ENDIANNESS-M8.md`

## Contexto

O port roda no PowerPC big-endian do 360 e a memória do jogo guarda os dados
como o PS2 os gravou (little-endian). O primeiro boot com o runtime de 32 bits
mostrou o efeito: o jogo pede 162 setores no setor 14365 e o host lê
`0xA2000000`/`0x1D380000` (bytes trocados), em laço.

O inventário de 2026-12-16 contou, no rac1-pal gerado: 81.425 acessos por
`GREF`, 98.806 acessos a campo por `G(...)`, 2.009 tipos distintos e mistura de
larguras sobre os mesmos dados (bytes, words, quadwords).

## Decisão

A memória do guest continua **fiel ao PS2 (little-endian)**, e todo acesso
tipado a ela no código traduzido passa por helpers de load/store por largura
que invertem os bytes no host big-endian (no-op no host little-endian).

- Os helpers entram no `openrac/guest.h` (`openrac_ld16/32/64/128`,
  `openrac_st16/32/64/128` e as versões de 8 bits triviais).
- O `hostgen` emite os helpers nos pontos onde ele já gera o acesso: leitura
  de valor escalar de memória do guest e atribuição a ela. Cópias de struct e
  de quadword (128 bits) **não** trocam: são bytes, e a memória já está na
  ordem do PS2.
- `float`/`double`/ponteiros também trocam: são valores de 32/64 bits na
  memória little-endian.
- O runtime C++ que lê memória do jogo direto usa os mesmos helpers.
- O build x86 de referência continua com os helpers valendo no-op, e é o
  oráculo diferencial.

## Consequências

- Não há conversor por formato: um nível carrega com os dados como vieram do
  disco.
- Custo por acesso, a medir no console (instruções `lwbrx`/`stwbrx` do PPC já
  fazem a troca em uma instrução); se pesar, otimiza-se dentro do helper.
- O hostgen vira o único lugar da troca; revisar os contextos de lvalue
  (atribuição, composta, `++`/`--`) e de endereço (`&`) é o trabalho central.
- Os testes diferenciais x86 × PPC (M8) passam a ter sentido direto: o mesmo
  nível tem que carregar nos dois.

## Estado em 2026-12-16

- O `hostgen` já emite os helpers nos acessos escalares (leitura, atribuição,
  composta e `++`/`--`): 323 testes do hostgen passam, o build 360 linka e o
  build PC linka com os 5 testes do runtime passando (helpers no-op no x86).
- Falta o C escrito à mão (1.388 `GREF` no rac1), que ainda acessa a memória
  nativamente, e o teste no console.

## Alternativas consideradas

- **B: converter a memória para BE na ingestão.** Mais rápida em acessos, mas
  exige conversor por formato para 2.009 tipos com visões conflitantes; um
  conversor errado corrompe o nível em silêncio.
- **Rodar o jogo inteiro num "mundo little-endian" por IR (precedente
  Daytona).** Semântica igual à A, mas exige um passe de compilador que não
  temos no GCC do xsdk.
