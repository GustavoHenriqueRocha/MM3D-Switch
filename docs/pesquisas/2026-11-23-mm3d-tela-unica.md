# MM3D: tela única no Switch (port do mm3d-dekui do upstream)

Data: 2026-11-23 · Título: MM3D EUR Rev 1 (0004000000125600) · Branch `mm3d-telaunica` (de `mm3d-switch` b4e8ebd5),
worktree `.claude/worktrees/mm3d-telaunica` · Upstream `origin/main` 672d13f1.

## Pergunta

O Gustavo quer o MM3D no Switch com TELA ÚNICA, como o OoT3D com o TopScreen 3.0: nada de tela de baixo em
picture-in-picture; inventário, máscaras, mapa, Caderno dos Bombers, ocarina e HUD na tela de cima. O upstream já tem
isso, portado do mm3d-dekui e do Project Restoration. Qual é o mínimo do upstream para funcionar no nosso
runtime/deko3d, precisa do TitleAdapter, quanto é host, guest e RomFS, e quanto custa? E funciona com o RomFS PT-BR?

## Fontes

- Commits do upstream conferidos com `git show --stat`: 837b0370 (sítios tipados), 487334ba (dificuldade, 1º sítio
  integrado), 5b0965a3 (mapa v1.0+Restoration → v1.1), 86c5d1e3 (substituição simples), 2994cf62 (chamadas ao guest
  por corrotina), 9e8f3271 (lado guest do dekui, 70 arquivos, +10 152 linhas), ec711140 (controles do Restoration),
  3e995ca7 (Calc UI e configurações), d37c62fb (interface em 16:9 fixo; mexe no `gfx_vulkan_pica_draw.cpp`),
  734b914c (Restoration completo), 8429af14 (overlay de RomFS, Hud2), c3177f97 e c909c7c8 (camada de RomFS e
  textos a partir dos arquivos do usuário), 6f478bcc (TopScreen do **OoT3D**: não é do MM3D, fica fora), 4d9432e2 (docs).
  Nenhum é ancestral do `mm3d-switch` (`git merge-base --is-ancestor`); base comum `23eac6b0`.
- Estado atual de cada peça no `origin/main` (o upstream depois moveu tudo para `titles/mm3d/{adapter,dekui,restoration}`
  e pôs a cola atrás de `TitleSession`): `docs/MOONFALL_CURSE.md` (seções "Single-screen experience", "Guest patch
  sites", "dekui's guest side", "Project Restoration", "Interface at a fixed 16:9"), `titles/mm3d/adapter/mm3d_title_session.cpp`
  (onde a janela chama a tela única), `titles/mm3d/dekui/setup/README.md` (preparação da UI no Forge).
- `recomp/a32_runtime.h`/`.cpp`: `git diff HEAD origin/main` vazio, então os sítios rodam no nosso runtime sem adaptação.
- Tamanhos (`git ls-tree -l origin/main`): `titles/mm3d/dekui` 92 arquivos/983 KB, `restoration` 22/230 KB,
  `adapter` 55/732 KB (a tela única usa ~15 deles), `dekui/setup` 11/82 KB.
- Licenças: SPDX `GPL-2.0-or-later` nos arquivos do dekui e nos 20 do Restoration (`git grep SPDX`); o repo é GPL-3.0.
- Idioma do PT-BR: `docs/pesquisas/2026-11-23-mm3d-ptbr.md` (português no `message/eu/eus.gmsg`, máscara 0x80) e
  2c61cb73 (texturas: `layout/EU_Spanish/Joker.*.gar`, 10 GAR de menu).
- Testes no WSL do Ryzen: `rsync` da worktree para `/root/agentes/telaunica/src`, `g++ -std=c++20 -O1` direto (sem
  CMake), um por vez (o build do boot rodava com -j2); code.bin `/root/agentes/conv/mm3d/extract/code.bin`
  (sha256 `6eec27b1…`, o mesmo do manifesto do upstream). Scripts no scratchpad da sessão (`build_tests.sh`,
  `build_dekui.sh`, `rst.sh`, `bnd.sh`).

## Como o upstream faz (resumo verificado)

1. O dekui e o Restoration mudam o jogo trocando instruções em endereços fixos. O upstream expressa cada troca como
   um **sítio de patch de guest** (PC, palavras de guarda, handler) despachado pelo `NativeFunctionCallback` do runtime
   A32; a imagem nunca é alterada. O dekui foi escrito para um code.bin v1.0+Restoration; `v110_address.h` traduz
   para o v1.1 vanilla, que é o code.bin do nosso EUR Rev 1.
2. Um sítio só liga se o **registro A32 tiver bloco começando no PC dele**: o C++ do título precisa ser gerado com as
   fronteiras como entradas suplementares (`titles/mm3d/a32/guest_patch_supplemental.csv`, `--supplemental-entries`).
3. O dekui também depende de **layouts editados na RomFS** (inventário, mapa, `Joker.Main.New.gar` do Hud2 do
   Restoration) montados por cima da RomFS do usuário (overlay), e de **textos** trocados ("Tap..." → "Press SELECT...").
4. O HUD do dekui é desenhado para um quadro **16:9**: os grupos do Hud2 vão para as margens
   (`(240·16/9 − 400)/2` = 13,3 px de cada lado). O renderer do upstream alarga o frustum (0x00122FE8) e encaixa a UI
   num quadro 16:9 fixo (d37c62fb, Vulkan).
5. A janela só ganha a tela única pelo `TitleSession` do MM3D (`mm3d_title_session.cpp`).

## Conclusão

### Precisa do TitleAdapter? Não.

O `TitleAdapter` resolve o título pelo hash do code.bin e entrega uma `TitleSession`. Aqui isso já existe por outro
caminho: `ctr_title_profile.h` (`CtrTitleKind::Mm3d`, program id) + `CtrTitleGuestPcsMatch` (confere palavras do
code.bin). A tela única entra na janela por um bloco do perfil MM3D (um objeto "sessão MM3D" criado no setup da
janela quando `Kind == Mm3d`), sem a camada de título do upstream. As peças que trouxe (abaixo) só dependem de
`recomp/a32_runtime.h`.

### Mapa de dependências (mínimo para a tela única funcionar no nosso runtime/deko3d)

| # | peça | tipo | origem | tamanho | situação |
|---|---|---|---|---|---|
| 1 | sítios de patch, substituição, chamadas por corrotina | guest/runtime | 837b0370, 86c5d1e3, 2994cf62 | ~70 KB com testes | **feito** (f1b06387) |
| 2 | lado guest do dekui + mapa v1.0→v1.1 | guest | 5b0965a3, 9e8f3271… (atual de `titles/mm3d/dekui`) | 93 arq., ~980 KB | **feito** (db7cd0e8) |
| 3 | rótulos do dekui em PT-BR | guest (texto nosso) | nosso | 24 rótulos | **feito** (e132f11f) |
| 4 | Project Restoration no v1.1 (controles que substituem a tela de baixo, Calc UI) | guest | ec711140, 3e995ca7, 734b914c | 22 arq., ~240 KB | **feito** (3e335ee3) |
| 5 | fronteiras de bloco dos sítios | gerador | `guest_patch_supplemental.csv` (já na branch) | 571 fronteiras | **guarda feita** (9d79d11c); falta o gerador usar |
| 6 | cola `Mm3dSingleScreen` (overlay de botões/toque fica fora, ver decisões) | host | `mm3d_single_screen.cpp` | ~60 KB com testes | **feito** (3118f98a) |
| 7 | sessão MM3D na janela (Verify, data patches, callback nativo, configurações, savestate) | host | `mm3d_title_session.cpp` (parte da tela única) | ~480 linhas nossas | **feito** (00794493) |
| 8 | camada de RomFS (layouts do dekui + Hud2 do Restoration) e camada no host | RomFS + host | 8429af14/8971f8f6 (`romfs_layers`), `prepare_romfs_layer.py`, `dekui_gar.py`; sem receita/`.bps` | ~45 KB + preparador nosso | **feito** (leva 8) |
| 9 | textos da tela única em PT-BR | RomFS | `single-screen.json` (18 trocas em 12 mensagens) | 12 mensagens | feito (8086826b + montar) |
| 10 | quadro 16:9 da UI + frustum largo no deko3d | host/renderer | d37c62fb + `mm3d_pica_composition.cpp` (56 KB) | ~60 KB | falta |
| 11 | tela de baixo fora da apresentação no MM3D | host | nosso (`ShouldPresentNativeBottomFrontend`) | poucas linhas | falta (só junto com 6–10) |

Conta por tipo: guest ~1,29 MB (todo copiado do upstream, sem mudar uma linha, fora a coluna PT-BR), host ~150 KB a
portar e adaptar (cola, janela, overlay de RomFS, renderer), RomFS ~120 KB de ferramentas mais o trabalho de texto e
layout do PT-BR.

### Estimativa do que falta (refeita em 23/11, em horas de agente)

Base: as levas 1–8 couberam num dia de agente (cópia + teste sintético + checagem no Ryzen por leva, 1–2 h cada).

| item | horas de agente | o que pesa |
|---|---|---|
| 10 quadro 16:9 + frustum no deko3d | 8–12 h | d37c62fb é Vulkan (delta de clip Y por uniform de vértice, `PicaUiFrameContentCanvas`); no deko3d entra pelo nosso caminho de desenho. Pré-requisito que não temos: o rastreador de composição do MM3D (`titles/mm3d/adapter/mm3d_pica_composition.cpp`, 1015 linhas, puxa `mm3d_ui_subsystems`, `mm3d_scene_environment` e os sítios de iluminação) para marcar os desenhos de UI; é preciso separar só os escopos de UI. Teste de host da conta do quadro; a imagem só no jogo |
| 9 12 textos PT-BR na tradução | 1–2 h | achar as 12 mensagens no `eus.gmsg`, escrever, `checar_lote.py` + limite de bytes, `mm3d.py montar` |
| idioma do sistema `es` para o MM3D (achado abaixo) | 0,5 h | uma linha na janela + guarda |
| 5 gerador com o CSV | 0,5 h nossas | a regeneração dos 256 shards é do agente do boot (horas de Ryzen, não de agente) |
| ligar no produto (argv + stage) | 1 h | `--mm3d-single-screen --title-romfs-layer sdmc:/switch/mm3dre/romfs-layer`, teste do argv |
| validação com o jogo | depende do boot | tudo que está em "Em aberto" |

Total: **~12–16 h de agente** até ligar no produto; o resto é validação com o jogo passando da tela-título.

### Com o PT-BR

- **Rótulos do dekui** (desenhados por ele com a fonte do jogo): o dekui escolhe a língua pela máscara do arquivo de
  mensagens. O nosso português está no espanhol (0x80), então sem mudança apareceria "Cambiar pestaña". Resolvido na
  leva 3: coluna `portuguese` e `SpanishArchiveIsPortuguese()`, ligada pela macro do produto. A fonte `ltn16.gzf` já
  tem ã/õ/ç (pesquisa do PT-BR).
- **Textos da tela única** (c909c7c8 e o `reviewed-dialogue.json` atual): o upstream troca 18 trechos em 12 mensagens
  com linhas guardadas pelo texto original de cada língua; no nosso `eus.gmsg` o texto é PT-BR, a guarda não bate e a
  troca falha fechada (o README diz que não cai para o inglês). Decisão: escrever esses 12 textos em PT-BR direto na
  nossa tradução (o produto é só tela única), não pelas edições em tempo de execução.
- **Layouts**: o dekui edita os layouts da raiz (`layout/Joker.gar`, `Joker.Main.gar`, `Joker.Main.Play.gar`,
  `Joker.Main.Play.SubMenu.gar`, conferido na leva 8) e acrescenta `Joker.Main.New.gar`; o PT-BR também muda 10 GAR do `EU_Spanish`
  (texturas). Ordem: texturas PT-BR primeiro, transformações do dekui (`dekui_gar.py`) por cima, com impressões
  digitais nossas.

## O que entrou (commits locais em `mm3d-telaunica`, sem push)

- `f1b06387` leva 1: `mm3d_guest_patches`, `mm3d_a32_substitute`, `mm3d_guest_calls` (cópias do `origin/main`). O
  teste dos sítios tirou as duas checagens que usam `mm3d_lighting_hook_sites.h` (a iluminação do MM3D não entra);
  as outras 12 funções ficam iguais. Os três passam; com mutação (guarda ignorada, condição ignorada, `SkipOnce`
  removido) os três saem com 1.
- `db7cd0e8` leva 2: `titles/mm3d/dekui` (fora `setup/`) e `titles/mm3d/a32/v110_address_map.py`. No nosso code.bin:
  112 substituições, 42 sítios guardados pelo Restoration, 22 614 guardas corrompidas/ausentes recusadas, 17 entradas
  do código anexado excluídas; update 3012, hud 7053, dungeon_map 286 561, language 14 153 ("guard words match"),
  settings 1699 checagens.
- `e132f11f` leva 3: coluna PT-BR. `ptbr_prompt_tests.cpp` não compilava antes e passa depois; `test_produto_mm3d.py`
  confere a macro (falhou antes, 6/6 depois); `test_bug_guards.py` 247/247.
- `3e335ee3` leva 4: Restoration (`titles/mm3d/restoration` fora `package/`, `mm3d_restoration.*`). Teste ok com e
  sem code.bin; bateria inteira refeita do zero.
- `9d79d11c` leva 5: `mm3d_guest_patch_boundaries_tests`: as 571 fronteiras dos sítios portados estão no CSV
  (negativo: tirar 0x001CFA78 do CSV faz sair 1). Os 12 alvos que a cola declara (`AddTargets`) também estão no CSV
  (grep).
- `3118f98a` leva 6: `mm3d_single_screen.{h,cpp}` do upstream sem o overlay de botões, sem o sítio de glifo inline e
  sem a sonda de pilha; `--block-boundaries` dá 588 fronteiras, todas no CSV.
- `00794493` leva 7: `Mm3dWindowSession` (titles/mm3d/adapter) faz a sequência da TitleSession do upstream e a janela
  chama em três pontos (SitePcs como saídas observáveis do whole-AOT; ImageMounted depois de montar; StateRestored
  depois do savestate). `--mm3d-single-screen [--mm3d-single-screen-settings <json>]`, só MM3D, recusado no modo
  produto e em build sem `TRIAEVUM_MM3D_SINGLE_SCREEN` (ON só no produto mm3d). Com ela,
  `BottomScreenPictureInPicture = false`. Teste da sessão: 14 referências indefinidas antes, PASS depois;
  `-fsyntax-only` dos 3 .cpp da janela com e sem a opção; 251/251 guardas.
- leva 8: camada de RomFS.
  - Host: `oot3d_native_a32_romfs_layers.*` e `_overlay.*` copiados do `origin/main` (biblioteca própria, ligada só
    com a tela única); `NativeA32CtrHostConfig::RomFsLayers`; `OpenTitleRomFsFile`/OpenFileDirectly servem a camada
    do offset 0 e do tamanho dela; o savestate religa a camada. `TestRomFsLayersServeTheTitleRomFs` (ctr_fs_tests).
    `romfs_layers_tests` do upstream: ok.
  - Janela: `--title-romfs-layer <pasta>` (só MM3D, só com a opção), linha `TRIAEVUM_MM3D_ROMFS_LAYER trocados=…`.
  - Preparação: `prepare_romfs_layer.py`/`dekui_gar.py`/`setup-fingerprints.json` do upstream (um parâmetro
    `manifest` a mais) e `preparar_camada_ptbr.py` nosso: texturas PT-BR primeiro, dekui por cima (o dekui lê a
    visão RomFS + PT-BR), impressões em `impressoes-ptbr.json` (só hashes; `--gravar-impressoes` refaz). Teste
    sintético de 7 casos; mutações (ignorar as texturas, não pôr o dekui por cima) derrubam.
  - Real: sobre `romfs-ptbr.bin` os 3 layouts do jogo e o `Joker.Main.Play.gar` batem com as impressões do dekui
    (o PT-BR não mexe neles); com o HD HUD do Restoration (`mm3d_big_screen_layout_779512b.7z`, sha256 2c55e262…,
    baixado para `~/oot3d-work/conv/mm3d-ptbr/restoration-v1.5.9-hdhud/`, fora do git) saem 6 arquivos na camada
    (`Joker.Main.New.gar` e08af793…, o mesmo do upstream) e 5 fontes de reedição.
  - Texturas PT-BR: já estão dentro do `romfs-ptbr.bin` (as 111 do abdc056f na deko3d). Comparado com o
    `romfs.bin` original, 102 arquivos mudam (84 em `layout/map/genbamap/EU_Spanish`, 10 em `layout/EU_Spanish`, 7
    em `menu/daytelop/eu-es`, 1 em `message/eu`) e nenhum é layout da raiz que o dekui edita. `--gravar-impressoes`
    contra esse arquivo (23/11, mtime 13:59:42) deu `impressoes-ptbr.json` idêntico ao commitado e a mesma camada
    byte a byte. `--texturas-ptbr` fica para textura entregue como arquivo solto.
  - Hud2 no quadro nativo (decisão C do coordenador, 23/11): enquanto o renderer não desenha fora da tela (clip Y,
    leva separada), a camada leva o `Joker.Main.New.gar` sem o deslocamento 16:9 do dekui (`transform(...,
    widescreen=False)`; `--hud-16-9` volta ao dele). Conferido no arquivo real: os 7 X deslocados ficam nos valores
    do Restoration (0, 373, 20, 8, 8, 0, 0), 0x6ae8 = 15; ficam os outros 4 ajustes do dekui (0x149c 42→53,6,
    0x2f70 0→−23,4, 0x2f7c 1→2, 0x6aec 38→49,6), que não dependem da margem na fórmula, mas cujo efeito só se vê no
    jogo. Impressões refeitas: só o `Joker.Main.New.gar` difere das do dekui (bbc0f662…), `hud_16_9: false`; o
    preparador recusa impressões do outro quadro. As configurações do dekui já vêm com `widescreen=false`.
  - `stage-mm3d.sh --romfs-layer <pasta>` monta `sdmc:/switch/mm3dre/romfs-layer/` (troca inteira, recusa link
    simbólico e pasta vazia); 3 testes novos em `test_produto_mm3d.py` (2 falharam antes).
- CMake: alvos `oot3d_mm3d_*` todos `EXCLUDE_FROM_ALL`, nenhum ligado ao `oot3d_native_game`; o OoT3D não compila
  nada disso. `THIRD_PARTY_NOTICES.md`: seções do dekui e do Restoration.

- **Leva 10, itens 1 e 3 (16:9 sem esticar a UI, recorte C do coordenador; o clip Y fica para depois):**
  - `titles/mm3d/adapter/mm3d_ui_composition.{h,cpp}`: só a regra de identificação do `mm3d_pica_composition.cpp` do
    d37c62fb (8 escopos Ui por PC de entrada + LR de retorno, cursor da lista em 0x006A3A88, relógio na visita da
    lista opaca 0x005EF054/LR 0x0011EF3C, vida de 2 quadros de cena, troca do span que cobre os mesmos bytes). Sem
    iluminação e sem os escopos do mundo e do céu. É o `PicaCompositionProvider` da janela só com a tela única; os
    spans Ui viram o domínio Ui, que o deko3d já desenha sem esticar (`ResolveWidescreenPlacement`).
  - Diferença do upstream: entrega só os spans inteiros dentro da lista submetida. O nosso frontend recusa a lista
    inteira se um span sair dela; o upstream relaxou essa validação no 0bc54250 (spans em buffers alcançados por
    `GPUREG_CMDBUF_JUMP`). Não mexi no frontend para o OoT3D não mudar (em aberto abaixo).
  - Frustum (item 3, como o upstream 77e0dfe6): `oot3d_native_a32_frustum_hook.h` (código puro) aplica a política de
    apresentação a s0..s3; o OoT3D passa a usar o mesmo gancho (`ObservePerspectiveFrustumEntry`, mesma conta, mesma
    contagem e mesma publicação), com `PerspectiveFrustumEntry = kMtx4x4BuildFrustum` e `FrustumIsSceneView = true`
    de padrão. Na tela única: 0x00122FE8, sem publicar como vista da cena (o MM3D usa o construtor também para outras
    vistas); a janela recusa se a primeira palavra (0xED9F3A23) não bater (conferida no code.bin real).
  - Janela: os ganchos (UI + frustum) entram nos ganchos de entrada de bloco do título genérico; o despachante
    `ObserveMm3dSingleScreenBlock` chama a fronteira de quadro do perfil, a UI e o frustum, sem nenhum gancho do
    OoT3D. Os PCs já são início de bloco (`guest_patch_supplemental.csv`; 0x00122FE8 é entrada de função).
  - Testes (Ryzen, -j1 junto da NRO do boot): `oot3d_mm3d_ui_composition_tests`, `oot3d_native_a32_frustum_hook_tests`
    e `oot3d_mm3d_window_session_tests` passam; mutações (sem o filtro da lista, sem a conferência do LR, sem gravar
    s1) derrubam os testes; `-fsyntax-only` da janela (bootstrap, setup, savestate, projection_policy) com e sem a
    flag. A janela inteira não foi ligada (regra do Ryzen durante a NRO), então a validação em PNG fica para depois.
  - Conferido de novo na retomada (a sessão caiu antes do commit): fonte no Ryzen igual à worktree (`rsync -c
    --dry-run`), os 3 testes rc=0, mutação sem o filtro da lista → `ui_composition_tests` com 3 falhas, rc=1;
    `-fsyntax-only` de bootstrap, setup, savestate e projection_policy rc=0 sem e com
    `-DTRIAEVUM_MM3D_SINGLE_SCREEN=1`; `test_bug_guards.py` 258/258.

- **Textos da tela única (item 9):** são 12 ids, não 13 (o `single-screen.json` do c909c7c8 e do `origin/main` tem 18
  trocas em 12 ids: 003e, 0043, 0078, 00ff, 026b, 0270, 033f, 0e9b, 1bae, 1d18, 2056, 575b). A tela única troca o ícone
  de toque (`⟦25:002e⟧`) e o HOME (`⟦25:0008⟧`) pelos botões, e a regra do `mm3d.py` (códigos iguais aos do inglês ou
  do espanhol) recusava 9 dos 12. `8086826b` (worktree deko3d): lista explícita `TELA_UNICA` com esses 12 ids, onde o
  ícone (0x25) e a cor ficam fora da conferência e só o fluxo (caixas, esperas) segue o inglês ou o espanhol; os outros
  ids seguem a regra de antes. Teste `test_tela_unica_confere_so_o_fluxo`: falha sem a lista (`AttributeError`) e com a
  lista sem efeito no `aplicar` (`[] != [62]`), passa com a mudança.
  - `checar_lote.py lotes/lote-telaunica.pt.json`: 12 textos, 12 mensagens, saldo −736 B contra o espanhol, OK.
  - Lote juntado ao `traducao.json` (5888 chaves, 12 trocadas) e `mm3d.py montar` uma vez com `ionice -c3`
    (1 min 42 s): `eus.gmsg` PT-BR 754 500 de 808 028 B (antes 754 912, saldo −412 B), 6146 mensagens trocadas, 6
    intactas, 6146 voltam ao texto; 101 texturas PT-BR regravadas. `romfs-ptbr.bin` novo: md5
    `cad8a10cc76e28f79a97d85ca007008c` (antes `aa21fe0b…`). A camada do dekui (`romfs-layer`) só tem layouts, então
    não muda.

Armadilha que apareceu: a checagem de mutação restaurou a fonte mas não recompilou o `mm3d_guest_calls.o`; o teste do
Restoration falhou na primeira rodada por isso. Refiz todos os objetos e todos os números acima são da rodada limpa.

## Decisões e alternativas rejeitadas

- **Sem TitleAdapter/TitleSession** (63152316, fb5ab8ee, 10f00b83, 56747e4e, c2c07abf, 5bff0494): a seleção de
  título já é o perfil; trazer a camada de título é a rota B da pesquisa de integração (~104 arquivos em conflito).
- **Caminhos iguais aos do upstream** (`titles/mm3d/{adapter,dekui,restoration}`): os próximos cherry-picks caem limpos.
- **Arquivos copiados sem mudança**, fora a coluna PT-BR (`prompt_text.h`) e as checagens de iluminação do teste.
- **PT-BR dos rótulos por macro do produto** (`TRIAEVUM_MM3D_SPANISH_ARCHIVE_PTBR=1` só no produto mm3d), não por
  língua nova no enum (`PromptLanguage` é usado em `UsaTableCode` e nos consumidores; uma língua nova mexeria neles).
  Custo: no produto mm3d, o `language_tests` do upstream (que confere a coluna espanhola) falharia se fosse compilado
  lá; os testes de host não são compilados no produto Switch.
- **Não ligar nada no produto ainda.** Ligar a tela única só faz sentido junto: sem a cola (6) e a sessão (7) nenhum
  sítio roda; sem as fronteiras no C++ gerado (5) o `Verify` com o registro desliga os sítios (MissingBlock); sem a
  camada de RomFS (8) os menus do dekui não têm os layouts dele; sem o 16:9 (10) o Hud2 sai das margens. Esconder a
  tela de baixo antes disso tira o inventário e o mapa do jogo. O argv do produto segue com `--ui-profile oot3d` (PiP).
- **Overlay de botões/toque do upstream fica fora** (item 6): depende do `tools/oot3d/ui_menu` novo (glifos de
  controle, `NativePromptSet`, âncoras de toque), que a nossa linha não tem. Os botões do Switch têm os nomes do 3DS
  e o dekui desenha os rótulos com a fonte do jogo (`ButtonEmission` repete a carga nativa sem `layout_draw`).
- **Camada sem receita/`.bps`** (item 8): a receita de ec3a6ea8 existe para o upstream não distribuir os layouts do
  Restoration; aqui o usuário baixa o HD HUD (GPL-2.0-or-later quanto ao código; os layouts têm material da
  Nintendo) e a preparação lê a pasta dele. Nada do Restoration, do jogo nem das texturas no git.
- **Biblioteca `oot3d_native_a32_romfs_layers` separada** em vez de entrar no `oot3d_native_a32_ctr_host`: o OoT3D
  não compila nem liga.
- **Fica fora**: iluminação, câmera de foto, gameplay e dev tools do adaptador do upstream; 6f478bcc (é do OoT3D).
- **Restoration por fonte** (GPL-2.0-or-later, compatível) e nenhum `.bps`/layout/texto deles no git: o `package/`
  do Restoration (7 `.bps` pequenos e a receita) vai com a leva 8, depois de conferir se o `.bps` carrega material
  da Nintendo (o upstream os versiona; é patch sobre layout do jogo).

## Em aberto / o que só se valida com o jogo rodando

- 16:9: se o MM3D escreve parte da UI em buffers alcançados por `GPUREG_CMDBUF_JUMP` (o motivo do 0bc54250), esses
  draws ficam sem span e esticam; ver na janela/console. PNG da janela headless ainda não tirado (janela não ligada).

- **Achado (não corrigido):** para título que não é o OoT3D a janela entrega ao jogo só o idioma do sistema
  `{"en","English",1}` (`oot3d_native_a32_window_setup.cpp`, `DetectGameLanguages` só no OoT3D). O MM3D carregaria o
  arquivo inglês e o PT-BR (no espanhol) não apareceria. Correção provável: no produto MM3D, `es` (id 5). Decisão
  do coordenador.
- Texturas PT-BR: quando existirem como arquivos nos caminhos da RomFS, se alguma for um dos 4 layouts que o dekui
  edita por offset (`Joker.gar`, `Joker.Main.gar`, `Joker.Main.Play.SubMenu.gar`, `Joker.Main.Play.gar`), as edições
  do dekui só valem se o tamanho e a estrutura do GAR não mudarem; o `--gravar-impressoes` recusa se a guarda do
  `dekui_gar` não bater, mas o resultado visual só se confere no jogo.

- Quantos dos 122 sítios do dekui e dos sítios do Restoration ligam no `Verify` real (o teste de host diz 112
  substituições no code.bin; o upstream diz 122 com o Restoration).
- Inventário, mapa, caderno, canções e seleção de arquivo de fato na tela de cima; rótulos em PT-BR; controles do
  Restoration (ZR+A, ZR+X/Y, ZL) no Joy-Con.
- Custo por quadro dos sítios (o upstream mediu saída por acerto no modo produto, F07) e se o modo produto do MM3D
  (hoje desligado) precisa de `ProductPcs`.
- Para o agente do boot (branch `mm3d`, não mexi): o `ctr_convert.py` não passa `--supplemental-entries`; quando
  regenerar o C++ do MM3D, passar `titles/mm3d/a32/guest_patch_supplemental.csv` evita uma segunda regeneração dos
  256 shards só por causa da tela única.
- Decisões do Gustavo: (a) aprovar os 24 rótulos PT-BR (provisórios, do glossário); (b) textos da tela única direto
  na tradução (proposto) ou edições em tempo de execução; (c) camada de RomFS por overlay no SD
  (`sdmc:/switch/mm3dre/romfs-layer/`, port do 8429af14) ou embutida no `romfs-ptbr.bin` (exige reconstruir a RomFS,
  porque o `Joker.Main.New.gar` é arquivo novo); (d) configurações do dekui (`presentation.json`) em
  `config/` do SD com os padrões dele.
