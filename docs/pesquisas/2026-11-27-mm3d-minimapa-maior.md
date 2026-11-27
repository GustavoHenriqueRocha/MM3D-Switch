# MM3D: minimapa do HUD maior, e por que o HUD do Moonfall Curse parece maior

Data: 2026-11-27 · Título(s): MM3D (tela única, mm3d-dekui) · Branch: `mm3d-minimapa` (de `mm3d-tour`)

## Pergunta

1. No console, o minimapa da tela única do MM3D parecia pequeno ou nem aparecia; no OoT3D o minimapa
   do canto de baixo à direita é bem maior (`integra-john-2:docs/images/switch-campo-de-hyrule.jpg`:
   ≈ 205 x 200 px em 1280 x 720, ou 68 x 67 unidades da tela de 240 de altura). Pedido inicial: mapa e
   seta do jogador por volta de 2x, sem sair da tela nem cobrir o relógio dos 3 dias e os botões.
2. Pedido seguinte (mesmo dia): HUD do tamanho do Moonfall Curse do upstream (coccofresco/TriAevum,
   `origin/main` 672d13f1), cujos prints (1080p, PC) mostram minimapa grande, botões X/Y/I/II com
   ícones e o direcional com máscaras. Por que o dele é maior?

## Fontes

- `git diff HEAD origin/main -- titles/mm3d/dekui/{native_minimap.h,minimap.h,hud_adjustments.h,player_hud.h,hud_buttons.h,core.cpp,core.h,settings.cpp} titles/mm3d/dekui/defaults`: vazio.
- `origin/main:titles/mm3d/adapter/mm3d_presentation_settings.h` (só câmera, widescreen e distância de
  desenho), `mm3d_button_overlay.h` (rótulos de teclado/controle por cima dos botões e o HUD de toque),
  `mm3d_touch_hud.h` (só com os controles de toque): nenhuma escala de HUD ou de minimapa.
- Prints do upstream: `mc-alpha1-clock-town-plaza.jpg`, `mc-alpha1-owl-statue.jpg` (1920 x 1080, save
  100 %, recebidos do Gustavo); nossos: `docs/images/switch-mm3d-praca.jpg`,
  `switch-mm3d-cidade-do-relogio.jpg` (1280 x 720, console, save novo).
- tgacquin/mm3d-dekui `main` (c81cba14, 24/11): `src/mm3d/overlay.cpp:1540` ("Minimap size", 0,2–0,6),
  `resources/mm3d/defaults/presentation.json` (mesmos valores dos nossos `defaults/`).
- leoetlino/project-restoration: busca de código por "minimap" sem resultado.

## Conclusão

**O HUD do Moonfall Curse tem o mesmo tamanho do nosso.** O código do dekui que desenha o HUD e o
minimapa é idêntico ao do `origin/main`, com os mesmos padrões, e as medidas nos prints batem
(convertendo os nossos de 720p para 1080p, x 1,5):

| elemento | upstream (1080p) | nosso (720p → 1080p) |
|---|---|---|
| barra do relógio | 600–1325 px (37,8 % da largura) | 400–885 px (37,9 %) |
| círculo de botão | ≈ 92 px (X) | ≈ 60 → 90 px (B) |
| coração | ≈ 40 px | ≈ 27 → 40 px |

A diferença é o save: o do upstream é 100 % (mapa da Cidade do Relógio comprado, itens nos botões,
máscaras no direcional, 20 corações, magia). No nosso, os botões estão vazios (só o círculo) e não há
mapa da área, então o minimapa não aparece. Nada falta na camada de RomFS: o arranjo do HD HUD
(corações em cima à esquerda, botões em cima à direita, relógio embaixo) é o mesmo nos dois, e o
dekui escala por cima do layout que estiver lá.

O minimapa do upstream na Cidade do Relógio ocupa ≈ 1550–1880 x 735–1045 px (73 x 69 unidades,
≈ 29 % da altura). Pela fórmula do `End` (abaixo), isso é a escala de hoje, 0,4356, com o mapa nativo
de ≈ 168 x 158 (extremos x ≈ 80–248, y ≈ 41–199 no espaço 320 x 240 do 3DS). Em 2x ele teria
146 x 138 unidades (61 % da altura) e a borda esquerda em x ≈ 258, em cima do relógio (que vai até
x ≈ 282).

### O que já existia no dekui

- `minimap_scale` (presentation.json, padrão 0,36, faixa 0,2–0,6; `settings.cpp:591`).
- A escala do HUD do F2 (`HudAdjustments::Scale(Minimap)` = `Factor(base_scale)` x `Factor(overall)` x
  `Factor(player_hud_minimap_scale)`, passos de 5 %, presos em ±10).
- Padrões que valem no Switch (o argv do NRO não passa `--mm3d-single-screen-settings`, valem os
  embutidos): 0,36 x 1,10 x 1,00 x 1,10 = **0,4356**. Margens: direita −17, de baixo −7.
- A seta do jogador e os outros ícones são os quads do objeto do radar (`0x727970+0x828`), na mesma
  chamada do mapa; o `End` escala todos pelo mesmo fator. Não há escala separada da seta.
- No Switch não há como mudar isso: o overlay ImGui do dekui não foi portado e nenhum
  presentation.json é lido do SD.

## Decisão

Fator próprio do TriAevum, `NativeMinimap::size_multiplier` (`titles/mm3d/dekui/native_minimap.h`),
multiplicado na escala do HUD do dekui no `End`. Ele pivota no mesmo ponto que o dekui usa para a escala
do HUD: o canto de baixo à direita do próprio mapa. O canto fica parado; mapa, seta e ícones crescem
para cima e para a esquerda, a seta no mesmo ponto do mapa.

- `FitSize`: se o mapa crescido passaria da borda de cima (y < 0) ou da esquerda visível
  (`400 − right_edge`, −13,33 em 16:9), o fator para no maior valor que cabe, nunca abaixo de 1 e nunca
  acima do pedido. Com fator 1 nada muda em relação ao dekui (o teste confere a posição exata).
- **Padrão 1,5** (decisão do Gustavo, 27/11, depois de saber que o HUD do Moonfall Curse tem o nosso tamanho:
  "deixa 1.5 de padrão"). Na Cidade do Relógio fica abaixo do ≈ 1,6 que encosta no relógio. `1` volta ao
  tamanho do dekui e do Moonfall Curse. O 2x do primeiro pedido cobriria o relógio (conta acima).
- Switch: `config/minimap_scale` no SD (`sdmc:/switch/mm3dre/config/minimap_scale`) com o fator, por
  exemplo `1` ou `1.25` (vírgula também vale). Sem o arquivo, ou com texto ilegível, vale 1,5; fora de 0,5–3 é
  preso na faixa. Na janela: `TRIAEVUM_MM3D_MINIMAP_SCALE`. Lido uma vez, ao abrir o jogo.
- O OoT3D não passa por nada disso: o dekui só compila com `TRIAEVUM_MM3D_SINGLE_SCREEN`, e a leitura
  do arquivo fica no bloco da sessão do MM3D, depois da trava "MM3D-only" (guardas em
  `tests/switch/test_bug_guards.py`).

### Onde o mapa fica

Com os padrões do Switch (16:9 com o widescreen do dekui ativo, `widescreen: true` por padrão:
`right_edge` = 413,33; margens −17 e −7), em unidades da tela do 3DS (240 de altura; a faixa visível em
16:9 vai de x = −13,33 a 413,33; 1 unidade = 3 px em 720p):

- canto de baixo à direita (não muda com o fator): x = 430,33 − (320 − mapa_dir) x 0,36,
  y = 247 − (240 − mapa_baixo) x 0,36;
- tamanho: largura e altura nativas do mapa x 0,4356 x fator.

Relógio dos 3 dias (prints): x ≈ 120–282, y ≈ 218 para baixo. Botões X/Y/I/II: terminam em y ≈ 68.
No mapa da Cidade do Relógio (canto em x ≈ 404, y ≈ 232), o fator que ainda não encosta no relógio é
≈ (404 − 282) / 73 ≈ 1,6; acima disso a borda esquerda de baixo do mapa entra na ponta direita do relógio.
O `FitSize` só protege as bordas da tela, não o relógio.

## Testes

- `oot3d_mm3d_dekui_hud_tests` (`MinimapSizeChecks`, objetos sintéticos de mapa e radar com um quad cada):
  fator 1 = tamanho e posição exatos do dekui; fator 2 dobra mapa e seta, canto parado, seta no mesmo
  ponto do mapa; fator inválido (0, −1, NaN, inf) = 1; mapa grande para na borda de cima e na esquerda
  visível de 16:9 sem mover o canto; fator 1 nunca é ajustado. Visto falhar antes da implementação
  ("multiplier 2 doubles the map"); a mutação sem o `FitSize` falha em "oversized map fits the screen".
  7218 checagens, Ryzen (Debug) e notebook (g++ direto).
- `oot3d_mm3d_window_session_tests` (`TestMinimapSize`): leitura do arquivo (sem arquivo/ilegível = 1,
  "2", " 1.5 \r\n", "1,5", presos em 0,5–3) e a sessão entrega o fator ao dekui. Com o padrão
  trocado (mutação feita na versão de padrão 2, trocando para 1) o teste falha nas checagens do padrão.
- `python3 tests/switch/test_bug_guards.py`: 3 guardas novas, 308/308.

## Alternativas rejeitadas

- Padrão 2x (primeiro pedido): o alvo mudou para o tamanho do upstream, que é o de hoje; em 2x o mapa
  da Cidade do Relógio cobre o relógio.
- Subir `minimap_scale` no presentation.json embutido: preso em 0,6, cresce a partir do canto do quadro
  320 x 240 (o mapa anda para a esquerda) e muda o arquivo que o README de `defaults/` diz idêntico ao
  dekui 4f2692ed.
- Mudar `player_hud_minimap_scale`/`base_scale` padrão: passos de 5 % presos em ±10, mudaria o editor
  F2 e o layout de quem importar um perfil do dekui.
- Mexer no pane do radar no layout (GAR/BCLYT da camada de RomFS) ou em `titles/mm3d/dekui/setup/`: a
  causa não está lá, e o desenho é nativo por quads.
- Fator separado para a seta: o código não separa a seta dos outros ícones do radar.
- Desviar automaticamente do relógio: depende do layout do Restoration e dos ajustes do Clock, sem
  medida no console não dá para validar.

## Em aberto

- Antes/depois em PNG: a janela headless não chega a uma área com mapa (roteiro só até o Skull Kid, sem
  savestate), e nenhum print atual do console mostra o minimapa.
- No console, com um save que tenha o mapa da área (Cidade do Relógio com o mapa do Tingle): conferir que
  o minimapa aparece do tamanho do upstream sem o arquivo, e com `config/minimap_scale` = `1.5` cresce
  com o canto parado, sem passar da borda.
- `oot3d_native_a32_window_setup.cpp` (leitura do arquivo) não foi compilado aqui: o alvo da janela
  precisa do código gerado do título; a NRO é a primeira compilação dele.
