# Visão do projeto

## Resumo

**Rac360ForXenon** é um projeto de pesquisa e engenharia para executar a trilogia
Ratchet & Clank de PlayStation 2 em Xbox 360. O produto é um repositório/aplicação
que, a partir de uma ISO de PS2, chega a uma pasta de jogo compilada em `.xex`,
executável em consoles com RGH/JTAG.

Não é um emulador de PS2 dentro do 360: o objetivo é a **recompilação estática**
do código do jogo para PowerPC (Xenon), com uma camada de port que substitui o
hardware do PS2 pelas APIs do Xbox 360.

## Escopo

- **Escopo inicial:** Ratchet & Clank 1 (PS2). A trilogia completa vem depois, reaproveitando o mesmo pipeline.
- Pipeline reproduzível: ISO → artefatos preparados → build PowerPC → XEX2.
- Documentação completa: arquitetura, referências, roadmap, status e devlog.
- Execução em console RGH/JTAG.

## Não-escopo

- Redistribuir ISO, assets, texturas, áudio ou qualquer conteúdo do jogo.
- Console retail sem RGH/JTAG (XEX não assinado).
- Emulação completa de PS2 no 360 (o caminho é recompilação + port).
- Outros jogos além da trilogia, na primeira fase.

## Terminologia do PS2

- **EE** (Emotion Engine): CPU MIPS R5900, little-endian, núcleo do jogo.
- **VU0 / VU1**: unidades vetoriais; VU1 costuma executar microprogramas de geometria.
- **GS** (Graphics Synthesizer): rasterizador fixo com grandes taxas de preenchimento.
- **SPU2**: síntese de áudio.
- **IOP**: coprocessador MIPS R3000A que roda módulos (IRX) e serviços.
- **IRX**: módulo executável do IOP.
- **BOOT2**: entrada do `SYSTEM.CNF` que aponta para o ELF principal do jogo.

## Terminologia do Xbox 360

- **Xenon**: CPU PowerPC big-endian, 3 núcleos com 2 threads cada.
- **Xenos**: GPU com shaders unificados e eDRAM.
- **XEX / XEX2**: formato do executável do 360.
- **XSS**: sistema/XAM do console.
- **RGH/JTAG**: modos de desbloqueio que permitem executar XEX não assinado.
- **xboxkrnl**: kernel exportado para os títulos; **XAM**: serviços de sistema.

## Princípio de engenharia

O pipeline é dividido em camadas com contratos explícitos, para que cada parte
possa ser validada separadamente: ingestão da ISO, análise/preparação, port do
jogo e build do 360. Ver `docs/10-arquitetura/PIPELINE.md`.
