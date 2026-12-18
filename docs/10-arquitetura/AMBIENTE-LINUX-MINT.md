# Ambiente de desenvolvimento: Linux Mint

Host oficial de trabalho: **Linux Mint 22.2 "Zara"** (base Ubuntu 24.04 LTS), máquina
`remux-server`. Confirmado pelo mantenedor em 2026-12-15 com `lsb_release -a`.
Nada aqui substitui a verificação na máquina.

## Papel de cada componente no host

| Componente | Para quê | Observação |
|---|---|---|
| GCC/G++ do sistema | build da toolchain xsdk (GCC 15 cross) | a toolchain é construída do zero |
| `powerpc-xsdk-elf-gcc` | compilar o jogo e o port para o 360 | instalada em `~/xsdk-gcc` |
| Clang + Ninja + CMake | build do port (OpenRAC) | Mint traz clang nos repositórios |
| SDL3 | camada `platform/` do port | se o Mint não tiver SDL3, o CMake do OpenRAC baixa |
| Vulkan (loader/dev/tools) | renderer de desenvolvimento no PC | o 360 usa Xenos, não Vulkan |
| Docker ou Podman | contêiner de build da decomp (Wine) | usado só na validação PS2 |
| QEMU PPC | rodar a build big-endian no PC antes do console | teste de ordem de bytes |
| Python 3 | ferramentas (extractor, hostgen, scripts) | 3.11+ |
| xbdm / FTP | deploy e log no console RGH | Aurora serve FTP |

## Pacotes base (apt)

```sh
sudo apt update
sudo apt install -y \
  build-essential git curl wget xz-utils unzip \
  cmake ninja-build pkg-config python3 python3-pip python3-venv \
  clang lld mold ccache \
  gcc g++ flex bison texinfo \
  libgmp-dev libmpfr-dev libmpc-dev libz-dev \
  libvulkan-dev vulkan-tools glslang-tools \
  libgl1-mesa-dev libx11-dev libxext-dev libxi-dev \
  qemu-system-ppc
```

Opcionais:

```sh
# Launcher desktop (Qt) do OpenRAC
sudo apt install -y qt6-base-dev qt6-declarative-dev
# Contêiner para a decomp
sudo apt install -y docker.io     # ou podman
# Inspeção de imagens/discos
sudo apt install -y p7zip-full
```

## Versões esperadas no Mint 22.2 (base Ubuntu 24.04)

Confirmar na máquina; valores esperados da base:

- GCC/G++ do sistema: 13.x
- Clang/LLVM: 18.x
- Qt 6: 6.4.x (só para o launcher)
- Python: 3.12
- SDL3: provavelmente ausente dos repositórios (o CMake do OpenRAC baixa)
- CMake: 3.28.x, Ninja disponível

A toolchain do xsdk não depende do GCC do sistema: ela constrói o GCC 15 cross do zero.

## Espaço e tempo

- Toolchain xsdk: ~1,5 GB instalada, ~7 GB durante o build (docs do xsdk).
- Decomps e referências: alguns GB (as três decomps somam dezenas de milhares de arquivos).
- Builds do port e do jogo: reservar folga; usar `ccache` e `mold`.

## MCPs do OpenCode

Configuração versionada em `.opencode/opencode.json`; a memória local fica em
`.opencode/memory.json` (ignorada pelo git). Requer `node`/`npx`.

O servidor de filesystem roda por um proxy (`.opencode/mcp-filesystem-roots.mjs`)
que responde `roots/list` com as pastas do projeto e das referências: o cliente
OpenCode expõe só a pasta do workspace como root, e o servidor substituiria por
ela os diretórios passados na linha de comando (negaria `/tmp/opencode/refs` e o
symlink `games/rac1/decomp`).

| MCP | Para quê |
|---|---|
| `memory` | Fatos estáveis do projeto entre sessões |
| `filesystem` | Acesso restrito ao projeto e às referências em `/tmp/opencode/refs` |
| `sequential-thinking` | Planejamento em etapas |

O `github` MCP pode ser adicionado depois (precisa de token). As configurações
passam a valer na próxima sessão do OpenCode.

## Pontos de atenção no Mint

1. `libsdl3-dev` pode não existir no repositório: o CMake do OpenRAC baixa o SDL3 quando não encontra.
2. Vulkan no PC é só para desenvolvimento; no console a API é Xenos.
3. O build da decomp usa a toolchain original SN ProDG dentro de contêiner Wine; não instalar o XDK no host.
4. Não usar o XDK/OXDK no produto: a saída é xsdk.
