# Tour do lab no MM3D, igual ao do OoT3D (24/11)

## Pergunta

O Gustavo pediu um tour do MM3D no Switch "igual ao do oot3d": warp por área, um roteiro
`lab/script.jsonl` e o relatório de FPS e imagens perdidas por área (`tools/oot3d/lab_tour_report.py`).
O que do lab do OoT3D serve no MM3D, e o que falta?

## Fontes

- Lab do OoT3D: `tools/oot3d/native_game_runtime/oot3d_native_a32_window_frame.cpp` (`UpdateDevLab`),
  `oot3d_dev_warp.{h,cpp}`, roteiro `~/oot3d-work/bench/tour27/script.jsonl` (gameplay, depois por área warp,
  stick y=1, wait 600, stick 0).
- `oot3d_dev_warp.cpp:21-43`: o warp do OoT3D lê e grava o SaveContext do OoT3D (`0x00587958`, idade,
  respawn) e pede a transição por `FUN_003348E8`. No MM3D esses endereços são outra coisa.
- PhlexPlexico/mm3d-practice-tools (f012eef, 31/08/2026), `code/source/msys/entrances.cpp:18-24`
  (`EntranceWarp`): `gctx->next_entrance = i; cdata.sub13s[0].entrance_index = i;
  gctx->field_C529_one_to_clear_input = 0x14;`. Lista de entradas em `include/entrances.h` (só os índices
  foram usados: o repo não tem licença).
- Z3DR/mm3dr (4948192, 23/11/2026), `code/include/game/context.h` e `common_data.h`: offsets calculados
  compilando os headers para ARM com `clang++ --target=armv6k-none-eabi` e um `Show<offsetof(...)>`
  incompleto (o erro imprime o número): `GlobalContext::next_entrance` = 0xC52E,
  `CommonData::sub13s` = 0x13628 (RespawnData de 0x20, `entrance_index` em +0x10),
  `CommonData::sub1` = 0x3518 (bate com `titles/mm3d/restoration/layout.h`, `sub1__entrance`).
- O GlobalContext: practice tools, mm3dr e Restoration o pegam do mesmo jeito, num gancho no Calc do
  estado (`state->type == Play` → `gctx = state`). No nosso port é o sítio `Calc` 0x00106740
  (`titles/mm3d/restoration/sites.h:12`, `Engine::Calc` em `engine_state.inc`). Não existe ponteiro
  global para ele.

## Conclusão

- **Feito:** `titles/mm3d/adapter/mm3d_dev_warp.{h,cpp}` (`Mm3dDevWarp`): grava os três campos do
  practice tools no primeiro quadro em jogo, considera "chegou" quando o `frame_counter` do GlobalContext
  volta (cena nova) e a entrada do save (sem os 4 bits de camada) é a pedida, e desiste em 3600 quadros.
  45 áreas (cidade, campo, pântano, montanha, costa, Ikana e os 4 templos; sem cena de teste, cutscene,
  Lua nem sala de chefe). Teste `oot3d_mm3d_dev_warp_tests` 6/6 com memória sintética; duas mutações
  (chegada sem cena nova, gatilho ≠ 0x14) fazem ele falhar.
- **Janela:** no produto mm3d com `TRIAEVUM_DEVELOPER_TOOLS` o `DevWarpRuntime` do OoT3D não é criado
  (guarda nova em `test_bug_guards.py`, 259/259; tirar o `#elif` faz ela falhar) e o lab vai para
  `UpdateMm3dDevLab`: gameplay, warp (`"better":[i,0]` = área i, ou `"entrance"`), wait, stick, capture,
  status, quit. O GlobalContext vem de `Mm3dWindowSession::PlayState()` (o `Session::gctx` do Restoration).
  `-fsyntax-only` dos dois .cpp da janela e do warp com o toolchain do Switch no WSL do Ryzen: limpo
  (um `#error` plantado aparece, então a checagem compila de verdade).
- **Relatório:** `lab_tour_report.py` lê também o `kAreas[]` do MM3D e conta as áreas pelo catálogo;
  a saída do OoT3D no tour27 é idêntica byte a byte à de antes.

## Decisão e alternativas rejeitadas

- **Gravar o mesmo que o practice tools** em vez de chamar uma função do jogo: é o warp que a comunidade
  de speedrun usa no console, e só escreve memória (sem chamada de guest).
- **Rejeitado: tour manual** (o Gustavo joga uma rota e o `perf.txt` é lido): ele pediu igual ao do OoT3D.
- **Rejeitado: banco de entrada gravada** (`oot3d_input_bench.h`): também depende do estado do warp do
  OoT3D (`devWarp->Status()`).
- **Rejeitado: achar o GlobalContext varrendo o heap** (assinatura tipo 4, status 2, `calc_fn` no código):
  heurística, custa uma varredura de dezenas de MB e não precisa existir quando o sítio Calc já existe.

## Em aberto

- **Resolvido no mesmo dia:** a NRO de 24/11 cedo (`336fe9a9…`, branch `mm3d`) não tinha a tela única. A branch
  `mm3d-tour` junta `mm3d` + `mm3d-telaunica` (bfd9ea7f, 1 conflito em `ctr_host_state.cpp`, ficaram os dois lados).
  O C++ gerado no Ryzen já tinha o bloco do sítio Calc (`Execute_pc_relative_00106740_00106740`), então os 256
  shards não precisaram ser regerados, só recompilados (1055 etapas: a cópia nova do fonte e a flag nova).
  E o argv padrão do NRO não ligava a tela única (6d92a3da): sem isso o Restoration não roda e o tour não acha o
  GlobalContext. NRO do tour: `d572b72d…`, com `config/dev_lab`, `lab/script.jsonl` (45 áreas, 183 comandos,
  como o tour27 do OoT3D) e o pack v2.
- **Pack v2 dos shaders** (`~/oot3d-work/conv/mm3d-shaders-v2/deko3d.mm3d-previsto.v2.pack`, md5 14675545…): os 20
  fragment que faltaram na primeira abertura (`logs/deko3d_shaders/`, GPU a 84 ms/quadro) trouxeram 5 partes de
  cena novas (luz + sombra, com e sem fog/wbuf: 213–238 linhas) e 6 materiais novos. `deko3d_shader_predict.py`
  com eles: 13 cenas × 1618 materiais, podado pela luz → 12676; pack com 12691 (7089 compilados agora, 0 falhas,
  62 MiB, era 28). 19 dos 20 saem do previsor; o outro não divide em cena/material e entrou direto.
- **NRO d572b72d com a camada caiu no boot** (09:10, antes do 1º quadro do jogo): `kind=4` (MemoryFault) em
  0x0015127C, `ldr r0,[r0,#0x150]` com r0=0 (função 0x00151270, chamada de 0x001598C8), r1 = a string `"main"`
  (0x0059A394, vizinha de `carrot_push_anim` e `transition`): um layout/animação "main" voltou nulo. Com
  `romfs-layer` renomeada para `romfs-layer.off` (o argv só passa a camada se a pasta existir) o jogo abriu e chegou
  na seleção de arquivos (print 09:15:37), com o "Select File" e o fundo roxo mas sem a lista de arquivos. A
  camada (6 GAR do dekui) nunca tinha rodado no jogo real; repro na janela de PC do Ryzen ainda não feita.
- **Sítios desligados (f0c84352):** a janela de PC reproduziu o crash (mesmo PC) e mostrou `sitios=268 ligados=6
  sem_bloco=262`: o Verify conferia contra o registro A32, vazio no MM3D (whole-AOT), embora os 736 PCs do CSV sejam
  início de bloco nos shards (conferido no C++ gerado). Corrigido (registro vazio = sem registro): `ligados=268`.
  O crash continuou: não era essa a causa, mas sem ela o sítio Calc (GlobalContext do tour) não roda.
- **Causa do crash: o `Joker.Main.Play.gar` da camada.** Bissecção na janela de PC (Xvfb, 120 s cada; camada com os 5
  layouts originais e um arquivo do dekui por vez): só os originais, `Joker.Main.New.gar`, `Joker.gar`,
  `Joker.Main.gar`, `Joker.Main.Play.SubMenu.gar`, `Joker.mfpj` → passa (6 prints); `Joker.Main.Play.gar` → crash em
  0x0015127C. Ele vem do HD HUD do Restoration v1.5.9 (67968 B, depois do `restore_actions` 72048 B) e não tem o
  nome `main`, que o original (88152 B) tem duas vezes; o código procura `"main"` (r1 = 0x0059A394) e recebe nulo.
  No 3DS o código do Restoration não deve procurar esse `main`: falta achar qual patch dele faz isso e se está nos
  nossos sítios. Enquanto isso, a camada vai sem o Play.gar.
- **Shaders, sessão 3 (09:1x):** 4,4 fps (present 209 ms/quadro), 78 fragment fora do pack (59 novos, 19 já no v2).
  Previsor completo: 41 902 (≈210 MB, o pack é lido inteiro na RAM, o jogo já usa 3185 MB de proc_used). Escolhido:
  v2 + os 78 reais + as 8 cenas novas com 3 ou mais usos no MM3D × materiais = 21 053 (`v3rank.py` no rascunho).
- **Tela azul na abertura do arquivo novo (Switch, deko3d; o PC sai certo):** v3 a 30 fps cravados (present 16 ms;
  era 4,4 fps com 209 ms). A janela de PC (900 s) passa pelo texto, pela Floresta Perdida com neblina, pelas fadas e
  pelo diálogo do Skull Kid. No Switch o fundo borrado é idêntico nos prints das 10:00 e das 10:22 (imagem parada),
  e só pedaços próximos (um tronco cortado em serrilhado) aparecem por cima.
  - Rejeitado: shader fora do pack (uber). O pack v3b com os 2 fragment da cena (luz+sombra+névoa) não mudou nada.
  - Rejeitado: transferência "repetida" pulada (só pula com a mesma versão da origem, `gfx_deko3d_pica_draw.cpp:696`).
  - Rejeitado como causa: a cópia crua da GPU amostrada como textura (CopyReferences → captura da GPU no Vulkan;
    o deko3d não tem, `TextureHandle` decodifica só `NativeBytes`). No PC a abertura inteira registrou
    `TRIAEVUM_GPU_COPY_SAMPLER producer=0 gpu_bound=0` e `RAW_COPY copies=0`: o PC acerta sem esse caminho.
  - Visto: vários alvos dividem a profundidade 18537fc0 (o de 512x400 e os de 64x128/32x64/16x32 da cadeia do
    borrão), e o deko3d dá a cada alvo uma profundidade própria que nasce limpa (`gfx_deko3d_pica_targets.cpp:155-165`).
  - Censo do deko3d (deaa047c, `config/deko3d_census` "<intervalo> <máximo>" → `logs/deko3d_census.jsonl`).
  - **Causa 1, o brilho (93627fa4):** um draw aditivo (ONE+ONE) de tela cheia amostra 183c9280/183cb300, alvos da
    cadeia de borrão que começa na cópia da cena para 18381180. O deko3d decodificava essas texturas da memória do
    guest, que a GPU nunca atualiza: um borrão azul-claro parado somado à cena. Hoje lê preto transparente (o
    brilho some; ligar a textura à imagem da GPU fica em aberto).
  - Névoa rejeitada (0d31b0b6): a cor do fundo é a da névoa (0,157/0,549/0,863), mas a tabela estava normal
    (0,997 perto, 0,491 longe) e com `config/deko3d_nofog` (fator 1) nada mudou. O azul é o fundo pintado antes
    da cena; nenhum draw com teste de profundidade aparecia.
  - **Causa 2, a profundidade (174c9a76, confirmada no Switch pelo Gustavo, NRO fa9523a2):** o preenchimento que
    limpa a profundidade (18537fc0-185fffc0, 00ffffff) vale para o primeiro alvo que o cobre e sai da fila. A cena
    e os alvos do borrão dividem esse endereço, cada um com a sua imagem; o `ForEach` percorria um unordered_map e
    um alvo do borrão podia levar a limpeza. A cena nunca era limpa e só passava o que estava mais perto que tudo
    já desenhado (os personagens "atravessavam a camada"). O GL percorre um std::map (cor menor primeiro): o
    deko3d agora usa a mesma ordem (`PicaTargetKeyOrder`).
- **Tela roxa depois do A da abertura** (print 08:39:42 da NRO 336fe9a9): imagem 4:3 (960×720), proporção da tela
  de baixo. Não investigado: a NRO nova troca a apresentação pela tela única; conferir nela primeiro.
- Não visto no console: se a troca de cena chega em todas as 45 áreas (algumas podem abrir cutscene de
  primeira visita) e se o `frame_counter` zera mesmo a cada cena no MM3D (o teste usa dado sintético).
- Duplicação: a op `stick` está copiada do `UpdateDevLab` do OoT3D (proposta de extração depois do teste).
