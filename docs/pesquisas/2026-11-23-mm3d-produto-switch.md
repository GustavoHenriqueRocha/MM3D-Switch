# MM3D: produto Switch (NRO próprio, pasta própria, perfil de título)

Data: 2026-11-23 · Título: MM3D EUR Rev 1 (0004000000125600) · Branch `mm3d-switch` (de `mm3d` 16c9df4c),
worktree `.claude/worktrees/mm3d-switch`.

## Pergunta

Deixar pronto o produto Switch do Majora's Mask 3D para que, quando o boot chegar à tela-título no PC, a
primeira NRO saia só com o build: pasta própria no SD, NACP e ícone próprios, romfs PT-BR e pack de shaders
previsto da pasta dele, fronteira de quadro pelos PCs do MM3D, sem mudar o OoT3D. Sem build agora (256
shards; notebook com disco e RAM no limite; Ryzen ocupado com o boot).

## Levantamento: o que um título do conversor precisa para virar NRO

O conversor (`tools/ctr/ctr_convert.py`) nunca gerou NRO: SM3DL e MK7 rodaram só na janela de PC
(`build_title_window.sh`, perfil genérico, Vulkan). Conferido: nenhum `docs/pesquisas/*sm3dl*`/`*mk7*` fala de
NRO; `stage-product.sh`/`build-product.sh` só conhecem o OoT3D. O que estava preso ao OoT3D no caminho do NRO:

| peça | onde | situação antes | agora |
|---|---|---|---|
| pasta do SD | 108 literais `sdmc:/switch/oot3dre` em 27 arquivos do runtime (deko3d, GL, áudio, janela, watchdog, import) | fixa | macro `TRIAEVUM_SWITCH_SD_ROOT` (`runtime/three_ds_recomp/include/fast/switch_sd_root.h`), padrão igual |
| argv padrão do NRO | `oot3d_native_game.cpp` | `--ui-profile topscreen` (lança erro em outro título), atlas/TopScreen do OoT3D, fps60 | bloco do MM3D sob `TRIAEVUM_SWITCH_PRODUCT_MM3D`; o do OoT3D intacto |
| importação do dump | `oot3d_switch_rom_import.cpp` + `oot3d_rom_import.cpp:577` (`IsOot3dTitleId`) | só aceita dump do OoT3D | desligada no produto MM3D; o `game/` vai pronto |
| NACP/ícone | `CMake/oot3d/game.cmake` | fixos do OoT3D | `CMake/oot3d/switch_product.cmake` |
| modo produto | `native_runtime.cmake:379-405` | audita o manifesto de produto do OoT3D e tira o runtime A32 decodificado | MM3D compila com o modo produto desligado (abaixo) |
| perfil de título | `ctr_title_profile.h` | MM3D cai no genérico (fronteira pelo GSP) | `CtrTitleKind::Mm3d` com os PCs dele |
| save | `ResolveCtrTitleSaveDataDirectory` | genérico vai a `triaevum/<id>/savedata` só se pedir a pasta do OoT3D | `mm3dre/savedata` fica onde está |

Os 108 literais e as 4 guardas que os citavam: `python3 tests/switch/test_bug_guards.py` (247/247 ok).

## O que entrou

1. **Perfil MM3D** (`ctr_title_profile.h`): `Mm3dTitleProfile` = genérico (sem ganchos/núcleos/overrides/MQ/
   TopScreen/giroscópio do OoT3D, serviços stub, timeouts) + `FrameBoundary = TitleGuestPcs` com
   GameState_Update `0x00106750` (fecha o quadro) e limitador `0x00124EC0/0x00124F6C/0x00124F7C`, cada PC com as
   quatro primeiras palavras do upstream (`origin/main:titles/mm3d/adapter/mm3d_timing_observer.h:12-18`, "EUR
   v1.1, MAP_4 G5.01/.02/.04"). Só o EUR 0x125600 (o USA 0x125500 fica genérico até conferir os PCs).
2. **Provedor `TitleGuestPcFrameBoundaryProvider`** (`ctr_frame_boundary.h`): gancho só no FrameStart; perfil
   sem PCs cai no GSP, nunca no do OoT3D.
3. **Conferência no code.bin** (`ctr_code_bin_words.h`, `CtrTitleGuestPcsMatch`): a janela lê as 16 palavras
   pelos segmentos do manifesto; se uma não bate (a Rev 0 tem o mesmo program id), `FallBackToGspFrameBoundary`
   e a linha `TRIAEVUM_FRAME_BOUNDARY ... recusados`.
4. **Gancho leve na janela**: título genérico cujos únicos ganchos são os da fronteira usa
   `ObserveTitleFrameBoundaryBlock` (só o provedor), nunca `ApplyNativeWidescreenProjectionPolicy`, que em todo
   gancho roda código preso ao code.bin do OoT3D (visibilidade de atores, `PicaCompositionTracker`, ponte
   temporal). O OoT3D, o genérico sem ganchos e o modo trace/perfil seguem na política de sempre.
5. **Pasta do produto**: `switch_sd_root.h` + `CMake/oot3d/switch_product.cmake`
   (`TRIAEVUM_SWITCH_PRODUCT=oot3d|mm3d`). oot3d: nenhuma definição nova (objetos iguais; os shards não incluem
   nenhum cabeçalho tocado). mm3d: `TRIAEVUM_SWITCH_SD_DIR="/switch/mm3dre"` e `TRIAEVUM_SWITCH_PRODUCT_MM3D=1`
   em todos os alvos, NACP "The Legend of Zelda: Majora's Mask 3D Recompiled" / "TriAevum contributors" /
   0.1.0, ícone `res/switch/mm3d/icon.jpg`.
6. **Ícone**: 256x256 JPEG do `titles/mm3d/branding/masters/game_icon.png` do upstream (máscara num anel
   turquesa; o README de branding do upstream diz que a arte foi cedida pelo dono do projeto para o produto MM3D
   e é distribuída com ele), fundo preto, `magick -resize 256x256 -quality 92`.
7. **Scripts**: `scripts/switch/build-mm3d.sh` (configura e compila `oot3d_native_game_nro` do MM3D; `--dry-run`
   conta as etapas) e `scripts/switch/stage-mm3d.sh` (monta `sdmc:/switch/mm3dre` local, sem enviar).

### O que vai para o SD (stage-mm3d.sh)

```
switch/mm3dre/
  mm3d_native_game.nro            NRO do produto mm3d (o script recusa NRO sem "Majora's Mask 3D" no NACP)
  resources.o2r                   shader GLSL padrão (igual ao do OoT3D)
  game/code.bin, exheader.bin     ~/oot3d-work/conv/mm3d/extract (exheader conferido: 0004000000125600)
  game/romfs.bin                  ~/oot3d-work/conv/mm3d-ptbr/romfs-ptbr.bin (664 428 544 B, mesmo tamanho da original)
  game/exefs/{icon,banner}        archive SelfNCCH
  game/oot3d_native_process_manifest.json   caminhos relativos (code.bin, romfs.bin...), title_id conferido
  shadercache/deko3d.pack         ~/oot3d-work/conv/mm3d-shaders/deko3d.mm3d-previsto.pack
  config/renderer=deko3d, oot3d_controls.json, resolution_scale 3.00 / docked 2.50,
         deko3d_swapchain_images 4, early_frame_slot 1, deko3d_present_mailbox, deko3d_present_thread,
         pacer_vsync, parallel_presentation, dynamic_resolution, frame_spikes
  savedata/, logs/
```

Os valores de config são os do SD do OoT3D (backup `~/Documentos/backup-switch-2026-11-17/switch/oot3dre/config`).
Ficam de fora os que só valem no OoT3D: grass, lighting, fps60, unlock_master_quest, TopScreen/atlas,
texture_pack (aponta para `sdmc:/switch/oot3dre/textures`) e skip_bottom_screen. Cópia por `cp --reflink=auto`.

## Testes

- `tools/oot3d/native_game_runtime/ctr_title_profile_tests.cpp` (alvo `ctr_title_profile_tests`, só
  cabeçalhos): seleção (MM3D EUR → Mm3d; sem id/OoT3D → OoT3D; Mario → genérico; MM3D USA → genérico),
  provedor (só 0x106750 fecha, 3 quadros em 6 VBlanks = 30 nativo, sem PCs → GSP), palavras de guarda num
  code.bin sintético (confere; uma palavra trocada recusa; palavra além do arquivo do segmento recusa) e
  `ReadCodeBinWord`. Antes: não compila (`CtrGuestPcSite` não existe). Depois:
  `g++ -std=c++20 -Wall -Wextra -Werror` → `ctr_title_profile_tests: ok`.
- `tests/switch/test_produto_mm3d.py`: `switch_product.cmake` num projeto CMake mínimo (oot3d sem definição
  nenhuma; mm3d com a pasta, o define, o NACP e o ícone; produto desconhecido para) e `stage-mm3d.sh` com
  exheader/code.bin/RomFS/NRO sintéticos (layout, manifesto relativo com o title id, nada em `oot3dre`, recusa
  exheader do OoT3D e NRO do OoT3D). Antes (árvore de 16c9df4c, `TRIAEVUM_REPO=`): 6/6 falham. Depois: 6/6 ok.
- `tests/switch/test_bug_guards.py`: 247/247. Seis guardas novas (padrão da pasta = oot3dre; produto oot3d sem
  definição; argv/import do MM3D; ordem do `SelectCtrTitleProfile`; conferência das palavras; gancho leve) e
  `check_sd_root_literals` (literal da pasta fora da macro; vista falhar com um arquivo de teste). As 4 guardas
  que citavam o literal passaram a citar a macro (mesmo trecho); a `forbid` do boot-status aceita as duas formas.

## Decisões e alternativas rejeitadas

- **Pasta por macro de compilação**, não em tempo de execução: a pasta é do produto (um NRO por jogo) e é lida
  antes do manifesto (argv, importação). Rejeitado: (a) trocar o prefixo num devoptab "sdmc" próprio (um arquivo
  só, mas mágico e frágil com std::filesystem); (b) string em tempo de execução (`std::string(root) + ...` em 108
  lugares, mudaria constexpr e o OoT3D). Custo aceito: diff de uma linha em 27 arquivos que deko3d/integra-john-2
  também mexem (conflitos locais na mescla).
- **Definição só no produto mm3d**: o OoT3D não ganha `-D`, então nenhum comando de compilação do OoT3D muda.
- **Modo produto desligado no MM3D**: o modo produto audita o `whole_aot_product_manifest.json` do OoT3D e tira o
  runtime A32 decodificado, onde roda o Thumb do MM3D (o nosso discover não traduz Thumb). Mesmo caminho da janela
  de PC, que é onde a tela-título vai ser vista primeiro. Rejeitado agora: manifesto de produto do MM3D
  (`prepare_whole_aot_product.py`), depois que a tradução Thumb entrar.
- **Fronteira pelos PCs do MM3D com só o GameState_Update no gancho**: os PCs do limitador ficam no perfil e
  entram na conferência do code.bin, mas sem gancho enquanto nenhuma política de ritmo os usar (gancho sem uso é
  uma chamada por quadro à toa). No boot probe o provedor do perfil soma-se à sombra do GSP de sempre: o relatório
  mostra as duas contagens.
- **30 nativo sem interpolação, sem config/fps60**: a interpolação do OoT3D é presa aos PCs dele; o upstream roda
  o MM3D igual (`mm3d_frame_pacing.h:33`, `Native30NoInterpolation`).
- **Nome do perfil `mm3d`**: o probe passa a gravar save em `mm3d_native_savedata` (antes `ctr_title_native_savedata`).
- **Widescreen (frustum 0x00122FE8) e overrides de guest**: não entram. O hook precisa do `PerspectiveFrustumEntry`
  no `projection_policy` (hoje fixo no OoT3D) e de teste; overrides do MM3D não existem (`GuestOverrides=false`).

## Em aberto / falta para a primeira NRO

- **Sem build do NRO** (notebook com disco/RAM no limite, Ryzen com o boot). Feito: checagem de sintaxe no
  Ryzen com o devkitA64, `-fsyntax-only` de cada um dos 20 `.cpp` alterados com o comando exato do build Switch
  do deko3d (`/root/agentes/deko3d/build`, `ninja -t compdb`, fonte trocada pela desta branch), em todas as
  entradas de cada arquivo, e de novo com `-DTRIAEVUM_SWITCH_SD_DIR="/switch/mm3dre"
  -DTRIAEVUM_SWITCH_PRODUCT_MM3D=1` em `oot3d_native_game.cpp`, `window_setup.cpp`, `gfx_deko3d_shaders.cpp` e
  `oot3d_switch_rom_import.cpp`: 0 falhas. Ela achou que `oot3d_hang_watchdog_tests` e
  `oot3d_switch_guard_alloc_tests` (compilados com `__SWITCH__`) não tinham o include do runtime: corrigido no
  CMake. Limite: os comandos são do build em modo produto; os ramos `#if !OOT3D_WHOLE_AOT_PRODUCT_MODE` da janela
  no Switch só o build do MM3D vai exercitar.
- O configure do `build-mm3d.sh` nunca rodou: o `oot3d_native_game` do Switch com o modo produto desligado nunca foi
  montado (o NRO do OoT3D sempre foi produto). Primeiro passo: `build-mm3d.sh --work ... --dry-run` no Ryzen.
- Os 256 shards do MM3D para AArch64 Release dominam o tempo (598 MB de C++); compilar só quando o C++ estabilizar
  (o boot ainda regera o discover). Medir com `--dry-run` (etapas) antes de prometer prazo.
- O build de agora usa `OOT3D_WHOLE_AOT_MAX_PARALLEL_COMPILES` e `-j` = `--jobs`; ccache se existir.
- Pack de shaders: 5602 DKSH previstos; falta a captura de cenas (`logs/deko3d_shaders/` do próprio MM3D no
  console vira o pack v2).
- Tela de baixo: o perfil genérico faz picture-in-picture; `skip_bottom_screen` fica para o Gustavo decidir.
- Decisões do Gustavo: nome da pasta (`mm3dre`), nome/autor do NACP, ícone do upstream, nome do arquivo NRO
  (`mm3d_native_game.nro`).
- `enviar-switch.sh` segue só para o OoT3D (pasta e nome fixos, 10 MB/s); o envio do MM3D não existe de propósito.
