# Sonda do runtime no PPC 32-bit

Mede se o runtime do port (importado em `port/`) compila para o PowerPC 32-bit
do Xbox 360, e o que falta para isso. Faz parte do ADR-009: antes de um fork
grande, medir o tamanho dele.

## O que a sonda faz

Compila só a sintaxe (`-fsyntax-only`) de `runtime/memory.cpp`,
`runtime/guest.cpp` e `guest_windows.c` com o `powerpc-xsdk-elf` do xsdk, com
`OPENRAC_32BIT` definido, aplicando os patches numa cópia temporária (o `port/`
do repositório fica intacto):

| Patch | O que muda |
|---|---|
| `0001-guest-int128.patch` | Fallback para `__int128`, que o PPC 32-bit não tem (`openrac_s128`/`openrac_u128`). Placeholder de struct: aritmética de 128 bits precisa de implementação de verdade. |
| `0002-guest-windows.patch` | Com `OPENRAC_32BIT`, `G()`/`GADDR()` traduzem pelas janelas (`guest_windows.c`) em vez de `base + endereço`. |
| `0003-memory-32bit.patch` | Com `OPENRAC_32BIT`, `Memory::map_all` mapeia as regiões em janelas (RAM e seus aliases sobre a mesma memória do host) em vez de reservar 4 GB; os acessos do `Memory` passam por `guest_at()`. |

`guest_windows.c` é a tabela de janelas em C (a mesma do
`rac::guest::GuestWindow` em `platform/`, que é C++).

## Rodar

```sh
tools/ppc-probe/probe.sh            # port/ e ~/xsdk-gcc
tools/ppc-probe/probe.sh <port> <prefixo>
```

## Título de teste

`build_title.sh` monta `out/work/ppc-probe/title/probe_title.xex`: o runtime
patchado, `guest_windows.c`, o `probe_main.cpp` e o `libxsdk.a` já construído
(`out/work/xsdk`). O título roda no console e escreve `PASS`/`FAIL` no log:
mapa em janelas, aliases da RAM compartilhando memória, endereço fora das janelas
recusado, views do `Memory`, `contains`, snapshot tirado e restaurado, e `clear`.

```sh
tools/ppc-probe/build_title.sh
```

Copie o `.xex` ao console (pasta própria) e devolva o `probe_title.log`.

## Resultado (2026-12-15)

Com os shims e os três patches: **0 erros** em `memory.cpp`, `guest.cpp` e
`guest_windows.c`. O `memory.cpp` patchado também compila no host 64-bit sem
`OPENRAC_32BIT` (0 erros), ou seja, o patch não muda a semântica de 64 bits.

O título de teste linka e é empacotado em XEX2 (`probe_title.xex`). Isso prova
compilação e link, não comportamento: falta rodá-lo no console, medir o custo do
`G()` checado e validar os snapshots no caminho de 32 bits
(`docs/10-arquitetura/BACKEND-360-DO-PORT.md`, P19).
