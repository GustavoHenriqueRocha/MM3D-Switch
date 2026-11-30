# Menu L3+R3 novo: a interface do menu do upstream com as nossas opções (MM3D)

## Pergunta

Dá para trazer a interface do menu de jogo novo do upstream (coccofresco/TriAevum
`origin/main` 672d13f1, o menu do Moonfall Curse / Echoes of Time beta.2) para o
L3+R3 do port do Switch? O pedido é trazer a interface (abas no topo, linhas com
o nome em maiúsculas e o valor à direita, painel de descrição com a lista de
escolhas, rodapé com dicas de botões e Continuar, navegação por botões e toque),
mas com **só as opções que o nosso L3+R3 já tem**: nada de Modo foto, presets
ou opção que o port não tem. Aba sem opção nossa não aparece.

## Fontes

- Upstream `origin/main` 672d13f1: `tools/oot3d/ui_menu/oot3d_menu_model.{h,cpp}`
  (modelo: abas, linhas Heading/Toggle/Choice/Number/Action/Info, modal, linha de
  estado, alvos do ponteiro, repetição de tecla, `ReplaceTab` que guarda o foco
  pela chave), `oot3d_menu_presentation.cpp` (layout em dp, cores, camadas),
  `oot3d_in_game_menu.cpp` (abas, releitura a cada 0,5 s), `font/` (Fira Sans
  Condensed, OFL). Referência visual: `mc-alpha1-menu.jpg` (o print do menu).
- Nosso L3+R3: `Fast3dGui.cpp` (`Oot3dDebugMenuWindow::Draw` desenha
  `DrawApplicationSettingsTabs()`), abas instaladas em
  `oot3d_native_a32_window_setup.cpp` (`InstallGraphicsSettingsPanelTabs`), a flag
  `Fast::Oot3d::DebugMenuOpenFlag` alternada pelo L3+R3 em
  `oot3d_native_a32_window_input.cpp`.
- deko3d: `gfx_deko3d_ui.cpp` sobe o atlas de fontes do ImGui uma vez e o
  renderizador só aceita essa textura; `FeedDeko3dGamepad` alimenta as teclas
  Gamepad* do ImGui. O contador de FPS já desenha em `GetForegroundDrawList()`.

## Dependências (o que o upstream usa e nós não temos no MM3D)

- O upstream desenha o menu pelo próprio renderizador de UI (`UiPrimitive`) com
  atlas de glifos assados. No nosso Switch o MM3D não tem esse renderizador e o
  deko3d só aceita o atlas do ImGui: **rejeitado**; a apresentação foi portada
  para uma interface `Canvas` e desenhada com o ImGui (retângulos e texto) na
  lista de primeiro plano, com as Fira carregadas no atlas do ImGui no `Gui::Init`.
- O MM3D roda com `--ui-profile oot3d` (sem TopScreen), sem `RequestExitGame`,
  sem painel de atualizações, de jogabilidade nem mira por toque, e o toque não é
  passado ao ImGui (só a linha do John do OoT3D tem `FeedHostMenuTouch`).

## Plano (o que foi feito)

1. `tools/oot3d/ui_menu/`: o modelo do upstream literal, só com os textos em
   pt-BR; a apresentação portada a `Canvas` (mesmo layout, cores e camadas);
   `oot3d_menu_sections` monta o documento a partir de seções por aba, com as
   abas na ordem do upstream (Vídeo, Gráficos, Controles, Jogo, Atualizações,
   Ajuda) e **sem aba vazia**.
2. `oot3d_in_game_menu`: o menu (abre na borda do L3+R3, B/Continuar fecham e
   soltam a flag, releitura a cada 0,5 s, aba Jogo > Sessão com "Opções
   avançadas" e, onde existir, "Sair do jogo" com confirmação).
3. `oot3d_menu_rows`: as opções atuais viram linhas sem ImGui, sobre o mesmo
   estado do painel antigo (vídeo divide `VideoMenuState` com o painel; idioma e
   controles usam os mesmos donos), gravando os mesmos arquivos.
4. Os painéis Vídeo, Idioma e Controles implementam `MenuRowSource`; o setup
   (`#if __SWITCH__`) junta as abas que dão linhas e instala o menu antes do
   `InitContextForDemo` (o carregador de fontes tem que existir no `Gui::Init`).
5. `Fast3dGui`: se o menu novo estiver instalado e devolver true, ele desenha e o
   painel antigo fica escondido; com "Opções avançadas" ele devolve false e o
   painel antigo aparece como antes, até o próximo L3+R3.
6. Testes: `oot3d_menu_tests` (navegação, modal, ponteiro, quadro com alvos,
   maiúsculas com acento, montagem), `oot3d_in_game_menu_tests` (abrir/fechar,
   Sair do jogo, painel avançado, releitura), `oot3d_menu_rows_tests` (as linhas
   gravam `config/` de vídeo, o idioma e o arquivo de controles numa pasta
   temporária). Cada um visto falhar contra um stub. Guardas novas em
   `test_bug_guards.py` (vistas falhar no código do `mm3d-tour`).

## Onde ficaram as opções do L3+R3 do MM3D

| Antes (painel) | Agora |
|---|---|
| Video: resolução dock/portátil, FPS, ampliação, filtro anisotrópico | VÍDEO > Resolução / Imagem |
| Controls: fonte da mira, velocidade do analógico direito, sensibilidade do giroscópio e do acelerômetro, inverter X/Y, zonas mortas, calibrar/redefinir sensores | CONTROLES > Mira / Analógicos e gatilhos / Sensores de movimento |
| Language | JOGO > Idioma |
| Lighting (luzes da cena), Save states, Controls (remapear botões, dispositivos, teclado/mouse), Dev Tools | JOGO > Sessão > Opções avançadas (o painel antigo, inteiro) |

## Ficou de fora e por quê

- Modo foto, presets, aba Ajuda e as opções do upstream que o port não tem
  (pedido do Gustavo: só as nossas).
- "Sair do jogo" no MM3D: o MM3D não tem `RequestExitGame`; a linha só aparece
  quando o dono existe (no OoT3D sim). HOME > Fechar continua valendo.
- Toque no MM3D: o host não passa o toque ao ImGui (no OoT3D a linha do John
  passa); o menu lê o ponteiro do ImGui, então no MM3D é só por botões.
- Luzes da cena, estados salvos, remapear botões e Dev Tools: têm editor
  próprio (listas, captura de botão, sliders por luz) que não cabe em
  Toggle/Choice/Number; ficaram no painel antigo pela "Opções avançadas".
- Não mexi em `titles/mm3d/dekui/` (minimapa, importação do dump): o menu não
  precisou deles.

## Em aberto

- Nada foi visto no console ainda: tamanho do texto (1,5x no portátil, 1,25x na
  TV), legibilidade, se o atlas com as duas Fira a 30 px cabe sem estourar a
  textura do ImGui no deko3d, e o tempo de desenho com o menu aberto.
- A navegação do painel antigo depois de "Opções avançadas" (o foco do gamepad
  do ImGui é religado pelo próprio `Draw` antigo).

## Onde parou (27/11, pausa pedida pelo Gustavo)

- Feito no `mm3d-menu`: biblioteca do menu (d31eb1c3) e a integração no MM3D
  (65ef5562), com os três testes passando no notebook (g++ direto, sem o
  build do CMake) e 313/313 guardas. O `Fast3dGui.cpp` e o setup **não foram
  compilados** ainda: só checagem de sintaxe dos painéis e do `oot3d_menu_imgui`.
- Nenhum build no Ryzen foi começado (sem linha no QUADRO).
- `oot3d-menu` (OoT3D) ainda não começou: branch no 9b0daafb, sem mudança.

## Próximo passo

1. Build da NRO do MM3D no Ryzen: pasta própria `/root/agentes/conv/mm3d-menu/`
   (fonte por rsync; cópia de `build-switch-mm3d` com `.ninja_log`/`.ninja_deps`,
   reconfigurada para a fonte nova; os shards em `/root/agentes/conv/mm3d/cpp`
   e o extract só lidos), trava + QUADRO, -j 4. C: tinha 38 GB livres às 17h.
   Rodar também `oot3d_in_game_menu_tests`, `oot3d_menu_rows_tests` e
   `oot3d_menu_tests` pelo CMake.
2. Trazer a NRO para `~/oot3d-work/conv/mm3d-menu/` com md5; teste no console
   (tamanho do texto, atlas das Fira no deko3d, B solto, Opções avançadas).
3. OoT3D: copiar a biblioteca, o InGameMenu e os ganchos para o `oot3d-menu` e
   ligar as abas a mais (HUD/TopScreen, câmera e D-pad, desempenho/clocks,
   distância de desenho, texturas HD, sombra, grama, iluminação, jogabilidade,
   atualizações com a versão, toque, Sair do jogo por `RequestExitGame`).

## 30/11: juntado na mm3d-tour

- `mm3d-minimapa`, `mm3d-import` e `mm3d-menu` entraram na `mm3d-tour` (merges 2cd61e89, ae165e23,
  ea724985). Conflito só na lista de `test_bug_guards.py` (os dois blocos ficaram).
- Falta: NRO (Ryzen offline em 30/11; build lançado quando ele voltar) e o teste no console
  (importação do zero, minimapa 1,5x, menu novo).
