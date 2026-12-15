# Template de fim de sessão

Checklist para encerrar uma sessão de forma que outro agente retome o trabalho
sem contexto perdido.

## Checklist

- [ ] `STATUS.md`: atualizar marcos e o bloco **Handoff** (última sessão, estado,
      próximo passo, bloqueios, ambiente, como retomar).
- [ ] `DEVLOG.md`: nova entrada com data, objetivo, o que foi feito, descobertas,
      decisões e pendências.
- [ ] `PENDENCIAS.md`: abrir itens novos e fechar os resolvidos com evidência.
- [ ] `SOURCES.md`: registrar fontes novas (URL, commit, data, licença, abrangência).
- [ ] `50-decisoes/`: novo ADR se houve decisão arquitetural.
- [ ] `ROADMAP.md`: ajustar se um marco mudou de escopo ou critério.
- [ ] Commit com mensagem clara e `git push`.

## Modelo de entrada no DEVLOG

```md
## AAAA-MM-DD · Sessão N — <título>

### Objetivo
<o que a sessão se propôs a fazer>

### O que foi feito
- <mudanças, arquivos, commits>

### Descobertas
- <fatos novos, com fonte>

### Decisões
- <ADR ou decisão registrada>

### Pendências
- <o que ficou aberto, com ID de PENDENCIAS.md>
```

## Modelo do bloco Handoff (STATUS.md)

```md
## Handoff (retomar daqui)

- **Última sessão:** AAAA-MM-DD · Sessão N (<título>).
- **Estado:** <uma frase do estado real>.
- **Próximo passo:** <o comando ou tarefa exata>.
- **Bloqueio:** <nenhum ou o que impede>.
- **Ambiente:** <host, o que está instalado>.
- **Referências:** <onde estão e como restaurar>.
- **Como retomar:** ler este bloco, PENDENCIAS.md e a última entrada do DEVLOG.md.
```
