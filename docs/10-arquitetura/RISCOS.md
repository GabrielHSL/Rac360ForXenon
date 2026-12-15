# Registro de riscos

| ID | Risco | Impacto | Mitigação | Estado |
|---|---|---|---|---|
| R01 | **Endianness** PS2 little-endian → Xenon big-endian | Alto: assets, estruturas de memória e leituras/escritas do código precisam de conversão | Camada de I/O com byte-swap explícito; tipos com endian definido; testes no PC e no console | Aberto |
| R02 | **GS → Xenos**: rasterizador fixo do PS2 para GPU com shaders | Alto: é o núcleo do port gráfico | Estudar GS (registradores, contextos, VU1) e o modelo do xsdk/vulkan4xenon; começar por um interpretador de comandos GS sobre a camada de GPU | Aberto |
| R03 | **VU0/VU1 → VMX128/shader** | Alto: microcódigo vetorial do jogo | Mapear operações VU para vetores VMX e/ou shaders; validar com microprogramas conhecidos | Aberto |
| R04 | **Modelo de memória** EE (32 MB, endereçamento segmentado) | Médio | Mapa virtual no host; alocador sobre 512 MB do 360; sem assumir ponteiros de 32 bits do PS2 | Aberto |
| R05 | **Threading**: EE (1 núcleo + VU1) → Xenon (3 núcleos/6 threads) | Médio | Manter semântica do jogo; colocar threads de sistema (VIF/VU1, GS) em threads próprias do 360 | Aberto |
| R06 | **Desempenho**: emulação do GS e do VU no PPE | Alto | Perfil desde o início; usar VMX; simplificar o pipeline; decidir o que roda na GPU | Aberto |
| R07 | **Completude da decompilação do R&C** | Alto | Tratar funções ausentes com stubs explícitos e recusa estrita; não inventar comportamento | Aguardando repositórios |
| R08 | **Matching ISO ↔ versão decompilada** | Médio | Identificar serial/região/versão da ISO e casar com a versão do decomp | Aberto |
| R09 | **Legal**: conteúdo do jogo | Médio | Nenhum asset no repositório; ISO do usuário; código próprio e referências com licença | Regra permanente |
| R10 | **Limites do XEX2 não assinado** | Baixo | Aceitável no alvo RGH/JTAG; sem LZX/ícone inicialmente | Aceito |
| R11 | **Dependência de RGH/JTAG** | Baixo | Alvo declarado; console precisa de dashboard que rode XEX não assinado | Aceito |
| R12 | **Divergências de precisão** (FPU/VU do PS2) | Médio | Referência escalar, testes diferenciais contra emulador/PS2 real | Aberto |

## Riscos estruturais (top 3)

1. **R01 Endianness** — afeta todos os dados e o código. Precisa de decisão
   arquitetural cedo.
2. **R02 GS → Xenos** — define a viabilidade gráfica do projeto.
3. **R06 Desempenho** — define se o jogo fica jogável no 360.
