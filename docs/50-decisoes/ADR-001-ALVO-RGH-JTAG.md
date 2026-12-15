# ADR-001 · Alvo de saída: XEX em console RGH/JTAG

- **Status:** Aceito
- **Data:** 2026-12-15

## Contexto

Executáveis do Xbox 360 (XEX) são assinados e, em títulos retail, normalmente
cifrados/comprimidos. O xsdk gera XEX2 não assinado, não comprimido; o loader retail
só o aceita em consoles com RGH/JTAG (ex.: dashboard Aurora). A pergunta era qual
alvo suportar.

## Decisão

O produto gera `.xex` executável em consoles **RGH/JTAG**. Não há suporte a console
retail sem modificação.

## Consequências

- Não é necessário obter/implementar assinatura ou cifragem do XEX.
- É necessário um dashboard que execute XEX não assinado.
- Limitações iniciais do empacotamento: sem compressão LZX e sem ícone.
- O caminho alternativo bare-metal (ELF via Xell, libxenon) permanece possível para
  experimentos, mas não é o produto.

## Alternativas consideradas

- Console retail: descartado (exigiria assinatura/chaves).
- Devkit: descartado (hardware e SDK não acessíveis).
- Emulador (Xenia): possível para testes, mas insuficiente como alvo principal.
