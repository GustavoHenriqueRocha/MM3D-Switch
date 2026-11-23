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
| 6 | cola `Mm3dSingleScreen` + overlay de botões + HUD de toque | host | `mm3d_single_screen.cpp`, `mm3d_button_overlay.h`, `mm3d_touch_hud.h`, `native_button_overlay.h`, `three_ds_touch_anchors.h` | ~90 KB com testes | falta |
| 7 | sessão MM3D na janela (Verify, data patches, callback nativo, configurações, savestate) | host | `mm3d_title_session.cpp` (parte da tela única) | ~300 linhas nossas | falta |
| 8 | camada de RomFS (layouts do dekui + Hud2 do Restoration) e overlay no host | RomFS + host | 8429af14, c3177f97, `restoration_layout.py` (ec3a6ea8), `layout.recipe.json`, 7 `.bps` | ~120 KB | falta |
| 9 | textos da tela única em PT-BR | RomFS | `single-screen.json` (18 trocas em 13 mensagens) | 13 mensagens | falta |
| 10 | quadro 16:9 da UI + frustum largo no deko3d | host/renderer | d37c62fb + `mm3d_pica_composition.cpp` (56 KB) | ~60 KB | falta |
| 11 | tela de baixo fora da apresentação no MM3D | host | nosso (`ShouldPresentNativeBottomFrontend`) | poucas linhas | falta (só junto com 6–10) |

Conta por tipo: guest ~1,29 MB (todo copiado do upstream, sem mudar uma linha, fora a coluna PT-BR), host ~150 KB a
portar e adaptar (cola, janela, overlay de RomFS, renderer), RomFS ~120 KB de ferramentas mais o trabalho de texto e
layout do PT-BR.

### Estimativa honesta do que falta

- 6 cola + overlay de botões: 2–3 dias. O overlay depende do sistema de âncoras de toque do TopScreen novo do
  upstream, que a nossa linha não tem; entra como cópia só do MM3D (o OoT3D não pode mudar).
- 7 sessão na janela: 2 dias + validação com o jogo rodando.
- 5 gerador: meio dia (o `ctr_convert.py` passar o CSV ao `generate_aot.py`/`generate_whole_aot.py`), mais
  regenerar e recompilar os 256 shards (é a branch do boot).
- 8 RomFS: 3–4 dias. A preparação do upstream confere cada layout por sha256 do jogo original
  (`setup-fingerprints.json`, USA) ou só aceita o EUR sem modificação (Forge); o nosso PT-BR muda os GAR do
  `EU_Spanish`, então precisa de preparação própria sobre os nossos GAR.
- 9 textos: 1 dia.
- 10 renderer: 4–6 dias (deko3d, sem equivalente pronto).
- Total: **~2,5 a 3,5 semanas de agente**, e a maior parte só se valida com o jogo passando da tela-título.

### Com o PT-BR

- **Rótulos do dekui** (desenhados por ele com a fonte do jogo): o dekui escolhe a língua pela máscara do arquivo de
  mensagens. O nosso português está no espanhol (0x80), então sem mudança apareceria "Cambiar pestaña". Resolvido na
  leva 3: coluna `portuguese` e `SpanishArchiveIsPortuguese()`, ligada pela macro do produto. A fonte `ltn16.gzf` já
  tem ã/õ/ç (pesquisa do PT-BR).
- **Textos da tela única** (c909c7c8 e o `reviewed-dialogue.json` atual): o upstream troca 18 trechos em 13 mensagens
  com linhas guardadas pelo texto original de cada língua; no nosso `eus.gmsg` o texto é PT-BR, a guarda não bate e a
  troca falha fechada (o README diz que não cai para o inglês). Decisão: escrever esses 13 textos em PT-BR direto na
  nossa tradução (o produto é só tela única), não pelas edições em tempo de execução.
- **Layouts**: o dekui edita `layout/<EU_Language>/Joker.Main*.gar`; o PT-BR também muda 10 GAR do `EU_Spanish`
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
- CMake: alvos `oot3d_mm3d_*` todos `EXCLUDE_FROM_ALL`, nenhum ligado ao `oot3d_native_game`; o OoT3D não compila
  nada disso. `THIRD_PARTY_NOTICES.md`: seções do dekui e do Restoration.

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
- **Fica fora**: iluminação, câmera de foto, gameplay e dev tools do adaptador do upstream; 6f478bcc (é do OoT3D).
- **Restoration por fonte** (GPL-2.0-or-later, compatível) e nenhum `.bps`/layout/texto deles no git: o `package/`
  do Restoration (7 `.bps` pequenos e a receita) vai com a leva 8, depois de conferir se o `.bps` carrega material
  da Nintendo (o upstream os versiona; é patch sobre layout do jogo).

## Em aberto / o que só se valida com o jogo rodando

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
