# Sonda do runtime no PPC 32-bit

Mede se o runtime do port (importado em `port/`) compila para o PowerPC 32-bit
do Xbox 360, e o que falta para isso. Faz parte do ADR-009: antes de um fork
grande, medir o tamanho dele.

## O que a sonda faz

Compila só a sintaxe (`-fsyntax-only`) de `runtime/memory.cpp` e
`runtime/guest.cpp` com o `powerpc-xsdk-elf-g++` do xsdk, usando:

- `shim/`: declarações mínimas das chamadas que o 360 não tem (`mmap`,
  `memfd_create`, `shm_open`, `MAP_NORESERVE`, `backtrace`...). São shims de
  compilação, não implementações.
- `guest-int128.patch`: um fallback para `__int128`, que o PPC 32-bit não tem
  (os typedefs `openrac_s128`/`openrac_u128` de `guest.h`). O fallback é um
  placeholder de struct: código que faça aritmética de 128 bits precisa de uma
  implementação de verdade.

## Rodar

```sh
tools/ppc-probe/probe.sh            # port/ e ~/xsdk-gcc
tools/ppc-probe/probe.sh <port> <prefixo>
```

## Resultado (2026-12-15)

Com os shims e o patch: **0 erros** em `memory.cpp` e `guest.cpp`.

Isso prova compilação, não comportamento. O que continua pendente é o modelo
de endereços de 32 bits (a reserva de 4 GB), descrito em
`docs/10-arquitetura/BACKEND-360-DO-PORT.md`, com o protótipo
`rac::guest::GuestWindow` em `platform/`.
