## Resumo das alterações

### Janela de Configurações e Interface
- **Janela de configurações (`SettingsDialog`)**: nova janela não-modal acionada por `btnSettings`, com navegação lateral em 7 seções, páginas roláveis, controle de alterações não salvas (*dirty state*) e ações de Aplicar, Salvar, Cancelar e Restaurar padrões.
- **Páginas funcionais**: implementação de `GeneralSettingsPage` (idioma da interface, modo de inicialização da janela, confirmação ao fechar com playlist no ar e exibição/abertura do diretório `data/`), `AudioSettingsPage` (roteamento de saída para Playlist, Cartucheira e CUE com preservação de dispositivos desconectados, além dos tempos de fade de *Next* e *Stop*) e `CatalogSettingsPage` (criação, edição, remoção e ordenação de pastas de mídia e caminhos espelho).
- **Seções planejadas**: páginas de referência (`TodoSettingsPages`) para **Playlist**, **Servidor**, **Atalhos** e **Integrações**.

### Persistência, Áudio e Integração no Flow
- **Configuração em JSON (`AppConfig` / `ConfigRepository`)**: carregamento, validação com *clamping* de limites, fallback para JSON inválido e gravação atômica em `data/config/settings.json` (com helpers `settingsFilePath` e `displayDataDir` em `AppPaths`).
- **Inicialização e ciclo de vida**: leitura antecipada da configuração em `main.cpp` para resolver o idioma (`auto`, `pt_BR`, `en_US` com fallback legado via `QSettings`) e aplicar o modo de janela (`Maximized`, `FullScreen`, `Normal`), além de confirmação ao fechar o `Flow` durante reprodução ativa e formatação de data localizada no cabeçalho.
- **Roteamento de áudio e atualização ao vivo**: novo `PlaylistManager::setAudioOutputDevice` aplicado aos três slots de player, configuração do dispositivo de CUE no `MixEditor` e aplicação imediata de tempos de fade e atualização de pastas/cache do catálogo ao salvar configurações.
- **Persistência do catálogo (`CatalogRepository`)**: novos métodos `saveFolders` e `generateUniqueFolderId`, protegendo IDs existentes, preservando pastas virtuais de comandos e deduplicando caminhos espelho (*mirror paths*).

### Testes, CI/CD, Traduções e Documentação
- **Testes automatizados (`Qt6::Test` / `CTest`)**: nova suíte `test_settings_and_config` (`SettingsAndConfigTests`) cobrindo `ConfigRepository`, `CatalogRepository::saveFolders` e fluxos de UI do `SettingsDialog` (navegação, cancelamento, salvamento e preservação de dispositivos desconectados).
- **Internacionalização (i18n)**: atualização das traduções em `pt_BR.ts` e `en_US.ts` para o `SettingsDialog`, páginas de configuração e confirmação de fechamento com playlist ativa.
- **CI/CD e documentação**: adição de `paths-ignore` (`docs/**`, `dist/**`, `*.md`) em `.github/workflows/ci.yml`, marcação da milestone **M15** como concluída em `docs/ROADMAP.md` e documentação da janela de configurações e `settings.json` em `docs/modules/settings-and-profiles.md`.
