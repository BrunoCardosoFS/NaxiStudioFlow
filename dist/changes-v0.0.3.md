# Release v0.0.3

Comparação com `v0.0.2-dev`: **80 commits** (**132 arquivos alterados**, `+23.744` / `-3.809` linhas).

## Resumo das alterações

### Arquitetura e Interface
- **Reestruturação do projeto**: reorganização de diretórios, padronização de nomes de arquivos em `PascalCase` e limpeza de componentes legados (`FileWidget`, `CartWallArea` e antigos controladores).
- **Migração para Model/View**: catálogo, playlist e CartWall passaram a usar modelos e delegates dedicados (`FolderListModel`, `PlaylistListModel`, `CartWallModel`, `PlaylistView`, `CartWallView`), com drag-and-drop integrado.

### Reprodução, Mixagem e Mix Editor
- **Orquestração de áudio**: novo `PlayerManager` com rotação circular de três players, envelopes de volume, proteção contra saltos de volume em retrigger de *fade-out* e sondagem dinâmica de duração.
- **Mix Editor**: extração de forma de onda (com fallback de decodificação e streaming em chunks), marcadores de *cue*/*fade*/*mix point*, menus de contexto e controles de transporte.
- **Comandos e sobreposições**: suporte a itens de comando no catálogo e na playlist, badges de estado de mixagem e sincronização de sobreposição tripla (*triple overlap*).

### Armazenamento, Portabilidade e Espelhos
- **Blocos e templates em SQLite**: repositório SQLite para blocos e agendamentos, carregamento dinâmico na playlist, sincronização com *debounce* e suporte a templates.
- **Portabilidade e caminhos espelho**: bootstrap seguro de dados em runtime, URIs portáteis de catálogo e resolução em cascata de mídias com suporte a *mirror paths*, priorização de espelho ativo e verificação assíncrona de pastas (com *short-circuit* para raízes de rede offline).

### Performance
- Cache de duração (*dual-key*) e cache TTL LRU no resolvedor de caminhos de mídia com *longest-prefix match* de URI.
- Otimização de queries e índices no SQLite, cache de consultas de pastas, emissões direcionadas de *roles* nos modelos e otimização de renderização de waveform e delegates.

### Build, Testes, CI/CD e Traduções
- **Testes automatizados (`Qt6::Test` / `CTest`)**: cobertura para *fade-out*, comandos, sobreposições, espelhos, armazenamento de blocos, resolução assíncrona e caches.
- **CI/CD e empacotamento**: workflows de build e testes headless, deduplicação de compilação de testes e pacotes portáteis para Windows e Linux (com driver `libqsqlite` e diretório `data` empacotado).
- **Internacionalização e docs**: atualização de traduções (PT-BR e EN) para novos recursos e atualização da documentação de arquitetura e milestones.
