# Runtime do xsdk

Como um título roda no Xbox 360 pelo xsdk: o que o runtime faz antes de `main`,
o que dá para usar, e o que cabe ao jogo. Fatos tirados do código do xsdk
(`src/start.c`, `src/exit.c`, `src/path.c`, `docs/GUIDE.md`) no clone de
referência (S06).

## Inicialização

`xsdk_start` (`src/start.c`) é o ponto de entrada do runtime, antes de `main`:

1. inicializa locks, microcódigo, pthreads e o estado de `reent` (errno/stdio por thread);
2. abre o log (`xsdk_log_open`) e ajusta o fuso horário do console;
3. registra o `eh_frame` no unwinder do libgcc;
4. roda `__preinit_array` e `__init_array` (construtores estáticos);
5. registra `atexit(run_fini_array)` (destrutores estáticos);
6. separa a linha de comando do kernel (`ExLoadedCommandLine`) em `argc/argv`;
7. chama `main(argc, argv)`.

Não há inicialização automática de GPU, display, áudio ou input: o título os abre
quando precisa (e deve abri-los na ordem que cada header manda).

## Encerramento

`main` retorna (ou `exit()`), os handlers `atexit` e destrutores estáticos rodam, e
`_exit` (`src/exit.c`):

1. desarma o handler de término;
2. devolve o present, o display e a GPU (`xsdk_present_close`, `xsdk_display_close`,
   `xsdk_gpu_close`);
3. abre espaço para relançar um título (`XamLoaderLaunchTitle`) ou volta à
   dashboard (`XamLoaderTerminateTitle`), e fecha o log.

Um sinal (ex.: `abort`) passa por `kill`, que registra os endereços de retorno e o
sinal antes de encerrar com `128 + sinal`.

## Threads

- pthreads (newlib) sobre o kernel do 360; o C++ (`std::thread`, mutexes,
  condições, atomics) funciona sobre elas (xsdk compila o libstdc++ com
  `--enable-threads=posix`).
- O console tem **6 threads de hardware** (2 por núcleo). `xsdk/thread.h` dá o
  posicionamento (`xsdk_thread_place`), prioridade (`-16..16`) e o sono.
- A thread que chama `main` já roda numa delas; o restante é escalonado pelo kernel.

## Memória

- 512 MB unificados (CPU e GPU). A memória só da CPU vem de `malloc`/`new`: o heap
  cresce até o que o título tem livre.
- Memória que a GPU lê (comandos, texturas, constantes) vem de `xsdk_gpu_alloc`
  (páginas de 64 KiB) e é devolvida com `xsdk_gpu_free` (`docs/GUIDE.md`,
  "Memory the GPU reads").
- O jogo do PS2 assume 32 MB de EE; o port mantém esse orçamento no contrato
  (`rac::platform::kGameMemoryBytes`).

## Arquivos e caminhos

- `game:\` é a pasta de onde o título foi lançado e o diretório atual no start.
- Drives: `hdd:` (partição de dados do disco), `usb:`/`usb0:`/`usb1:`/`usb2:`,
  `mu:`/`mu0:`/`mu1:` (memory units) e `dvd:`.
- Caminhos aceitam `/` ou `\`; caminho relativo é do diretório atual; caminho
  absoluto vai ao kernel como está (`src/path.c`).
- `open`, `read`, `write`, `lseek`, `stat`, `statvfs`, `opendir`, `mkdir`,
  `rename`, `unlink`, stdio e `std::filesystem` funcionam nessas drives
  (`docs/GUIDE.md`, "Files and paths").

## Log

- `xsdk_log_write` grava em `<título>.log` em `game:\`; `stdout` e `stderr` vão
  para o mesmo lugar. Qualquer thread pode escrever.
- Com `net_log.txt` ao lado do `.xex`, cada linha também vai por rede para
  `tools/net_log.py` no PC; com `dbgprint.txt` (ou `xsdk_log_set_dbgprint(true)`)
  vai para o `DbgPrint` (visível no log do Xenia).
- O log é vinculado ao `.xex` pela pasta: rodar cada título numa pasta própria, e
  carimbar o build dentro do título (`rac_build_stamp`) identifica o binário.

## Tempo

`clock_gettime(CLOCK_MONOTONIC)` e `nanosleep` existem via newlib + runtime. O
pacing ao campo do PS2 (50/59,94 Hz) é do contrato do port
(`rac::platform::FramePacer`), não do runtime.

## Vídeo, áudio e input

- **GPU/display:** tomar a GPU primeiro (`xsdk_gpu_open`), depois o present
  (`xsdk_present_open`, 720p, 2–4 buffers) ou o display simples
  (`xsdk_display_open`). Um frame é resolvido no front buffer e mostrado no
  vblank (`xsdk_present_begin/end`). Em Xenia não há display.
- **Áudio:** `xsdk_audio_open/frames/queue/close`, frames de 256 amostras em 6
  canais float a 48 kHz.
- **Input:** `XamInputGetState(port, 0, &state)` (`xsdk/kernel.h`), com botões,
  sticks e gatilhos.

## Relação com o contrato do port

`platform/` do projeto embrulha estes serviços em `rac::platform` (tempo,
threads, memória, arquivos, log, vídeo, input, áudio), com implementação PC para
os testes e 360 sobre o runtime acima. O jogo continua vendo as APIs do PS2; a
camada que as substitui é o port (ADR-004).
