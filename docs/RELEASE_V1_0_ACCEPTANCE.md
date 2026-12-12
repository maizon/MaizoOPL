# MAIZO SUPREME v1.0.0 — preparação da release

## Estado

Este documento prepara a primeira linha de publicação MAIZO v1.0.0. Não declara
certificação de estabilidade em hardware. A versão só deve ser marcada como
release estável depois de cumprir o gate abaixo.

## Conteúdo desta linha

- Interface MAIZO SUPREME integrada ao Open PS2 Loader.
- Dashboard e navegação de biblioteca MAIZO.
- Configurações e backends OPL preservados.
- Tela Sobre com créditos OPL, MAIZON e ecossistema de bibliotecas.
- Setup Dash com MAIZO In-Game PRO desligado por padrão e ativação mediante
  consentimento explícito.
- Documentação de recursos, limitações, rastreabilidade e licenças.

## Critérios obrigatórios

1. CI de compilação, variantes e testes do SHA final concluídos.
2. CI-format-check aprovado.
3. ELF e artefatos publicados vinculados ao SHA final.
4. Boot e navegação verificados no PS2 real.
5. Testes de jogos por USB e SMB, incluindo transições e carregamentos.
6. Controles físicos testados em navegação, jogos e reconexão.
7. VMC, GSM, cheats, PadEmu e configurações existentes verificados.
8. In-Game PRO testado separadamente e mantido opt-in; qualquer falha deve
   deixar a opção global desativada por padrão.
9. Créditos, avisos de licença e arquivos de terceiros revisados.

## Limite de publicação

O script scripts/maizo_release_gate.py exige evidências físicas para o SHA
exato. Não inventar relatórios. Enquanto os critérios de hardware estiverem
pendentes, publicar somente como pre-release / experimental, nunca como
release estável certificada.

## Artefatos e rastreabilidade

Anotar no anúncio final:
- tag e SHA completo;
- variante do ELF;
- link do workflow e artefato;
- configuração do console usada nos testes;
- limitações conhecidas e regressões ainda abertas.
