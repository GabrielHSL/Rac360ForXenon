# D2.3 — Inventário POSIX do runtime (bloqueio para build XDK do port)

Fonte: `port/runtime/memory.cpp`, `guest.cpp`, `ee.cpp`, `elf.cpp`.

## memory.cpp (mais crítico)
- Inclui POSIX quando não `_WIN32`: `<csignal>`, `<fcntl.h>`, `<sys/mman.h>`, `<unistd.h>`, `<sys/syscall.h>` (Android), Mach (iOS).
- Usa: `mmap/munmap/mprotect`, `memfd_create`/`shm_open`/`open`/`close`/`ftruncate`, `sysconf`, `syscall`.
- Já tem caminhos `_WIN32` e `__XSDK__` parciais (`page_size`), e caminho `OPENRAC_32BIT` via `openrac_guest_translate`.
- Para XDK: precisa guarda `#if defined(_XBOX) || defined(__XSDK__)` com backend baseado em `xdk_guest_mem`/`VirtualAlloc`/malloc (sem mmap), e desativar memfd/shm/mach.

## guest.cpp
- `<execinfo.h>` + `backtrace/backtrace_symbols*` (debug/crash).
- `fopen/fclose`/stdio ok.
- Para XDK: guardar backtrace sob `#if !defined(_XBOX)`.

## ee.cpp / elf.cpp
- Sem POSIX pesado identificado no scan inicial (I/O C++/stdio).

## Próximo passo
- Aplicar guardas mínimas no `port/` (somente onde necessário) e regenerar `tools/port-build/patches/0003-xsdk-host-gaps.patch`.
- Não compilar runtime completo no VS2010 ainda (C++20); objetivo é reduzir bloqueios POSIX.
