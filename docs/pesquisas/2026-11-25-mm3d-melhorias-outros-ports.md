# MM3D: melhorias de desempenho vindas de outros ports, revistas com os números de hoje (25/11)

Data: 2026-11-25 · Título: MM3D (EUR v1.1) no Switch Lite, portátil, CPU 1785 MHz · Base: worktree mm3d-tour
3ed9ce0e · Só leitura: nada compilado, nada rodado no console, nada commitado.

## Pergunta

Refazer o levantamento de ontem (`2026-11-24-mm3d-o-que-aproveitar-de-outros-ports.md`) com o cenário de hoje.
O jogo é travado a 30 fps. A NRO 4ef3d0e4 fez 29,1 fps de média (p10 27,6) e 28,6 ms/quadro de guest (sessão 20,
`~/oot3d-work/bench/mm3d-tour-2/perf.txt`). Nas áreas pesadas o guest fica entre 44 e 52 ms/quadro, medido com a
NRO instrumentada de PGO, que é mais lenta. O que dos outros ports, e do nosso OoT3D, faz sentido agora nesse
cenário, em que o limite é o guest acima de 33,3 ms?

Selos: **CONFIRMADO** quando o commit ou o arquivo foi lido (SHA ou caminho:linha) e o `git grep` no HEAD do worktree
(`git grep -n '<x>' HEAD -- ':!docs'`) volta vazio. **PARCIAL** quando parte foi conferida e parte é inferência.
**SEM SUPORTE** quando não se achou fonte. Os números vêm da fonte citada; sem número, está escrito "sem número".

## Fontes

- **Upstream** coccofresco/TriAevum:
  - `git fetch origin` mostrou o `origin/main` ainda em 672d13f1, de 12/11; nenhum commit novo em nenhuma branch;
    `gh api repos/coccofresco/TriAevum` deu `pushed_at` 2026-11-12;
  - issues e PRs desde 20/11 (`gh api .../issues?since=2026-11-20`): o PR #168, aberto, de lipehard2, head 3ba9219e,
    traz clamp-to-border e cor de borda; ele fecha as issues #151 e #163.
- **JohnUzoka/TriAevum-Switch** (remoto `john`):
  - desde 20/11 só entrou 61003091 (toque e instalador);
  - add90bdb (0.2.8-test.3, 18/11): read-back de cópia com fence.
- **Nossa linha do OoT3D**: `gustavo/integra-john-2` 06331814 tem 352 commits que o HEAD do MM3D não tem
  (`git rev-list --count HEAD..0633181`).
  - A base comum é 80ca0c24, de 12/11. A mescla do `english` do John (60900e50) **não** é ancestral do HEAD
    (`git merge-base --is-ancestor`).
  - Commits lidos, todos fora do HEAD e dentro da integra-john-2: 07c27f8d, e0427212, f063c4f0, 25b448b2,
    baf7f8aa, 4430da1d, ea73f322, 1ff04ef2, 5901e96b, 9eb475dd, 5ee45f23, 7fcbbef6, 3c819d5e.
  - Números em `0633181:SWITCH_PORT.md`: linhas 1953-2070 (fastmem), 6191, 6472, 6484, 6571-6662 e 6751 (lista e captura).
  - Nossa medida no console: `0633181:docs/pesquisas/2026-11-13-queda-guest-span-vfp.md:19-40`.
- **Volpe34/MM3D-PC**: clone raso em `~/projetos/externos/MM3D-PC`. O `main` é fc4d8f6 (24/10), sem commit depois.
  Lidos: GuestStepWorker e HostSnapshot (`oot3d_native_a32_window.cpp`, `oot3d_native_a32_memory.{h,cpp}`),
  `oot3d_native_pica_program_descriptor.cpp:511-537` e `a32_vfp_scalar.cpp`. PRs #22 (aberto) e #27 (fechado).
- **OTPR26/Ocarina-ReTuned**: clone em `~/projetos/externos/Ocarina-ReTuned`. A v0.8.0 é ca9c826.
  - `tools/native/switch/deko_backend/` foi lido por inteiro, cerca de 1274 linhas;
  - o backend não muda desde 06/11 (`git log -- tools/native/switch`).
- **tgacquin/mm3d-dekui e Z3DR/mm3dr**: desde 20/11 o dekui só mexeu no README (c81cba14, 1d9bbf6c, 179ed392)
  e o mm3dr só em opções do randomizer (49481927, 2382aa0f, 692f019f).
- **Ports de Switch do guia** (`~/projetos/guia-port-switch/docs`, capítulos 03 a 05): clones rasos em
  `~/projetos/externos/`, todos lidos:

  | Port | Commit | Arquivos lidos |
  |---|---|---|
  | SwitchWakerHD | 136f8d1 | `docs/core3-plan.md:15-30`, `docs/guest-core3-plan.md:38`, `docs/frame-pacing-plan.md:39-60` |
  | SwitchWaker | 1080514 | `docs/FPS60_PLAN.md:930-933` |
  | DS2_switch | 82fa716 | — |
  | nfsmw-nx | 20f8dc1 | `app/CMakeLists.txt:206-280`, `docs/performance-history.md:20` |
  | ds2scholar-nx | — | — |
  | mesa-switch | 1a8c1a6 | — |
- **Dusk by aleks** (Alexgg1014/The-Legend-of-Zelda-Twilight-Princess-Alek-s-Ultimate-NX-Edition), clone em
  `~/projetos/externos/dusk-aleks`:
  - HEAD 1ad02c3, v1.1.3; licença CC0. Desenha pelo Aurora (deko3d, com DKSH offline).
  - Lidos: `docs/investigaciones/v1.1-cpu-plan.md:10-58`, `switch_libc_fast.cpp:1-60`, aurora `lib/gx/fifo.cpp:52-58`,
    aurora `lib/deko/dk_encode.cpp:1141-1175`, `src/dusk/frame_telemetry.cpp:268-300`, `CMakeLists.txt:1034-1041`,
    `cmake/SwitchOptions.cmake`, `docs/history/switch-h31-pipeline-memo.md`.
  - O HayatoG/dusklight não foi aberto: o aleks só o credita pela camada NVK original (`README.md:214`).
- **Nosso código e os nossos dados**:
  - `tools/ctr/ctr_convert.py:105-115`: o generate do MM3D;
  - `scripts/switch/build-mm3d.sh:84-104`;
  - manifests `~/oot3d-work/conv/mm3d/cpp/whole_aot_cpp_manifest.json` (MM3D, 23/11) e
    `~/oot3d-work/gen/cpp-john/whole_aot_cpp_manifest.json` (OoT3D, 12/11);
  - `tools/oot3d/native_game_runtime/oot3d_native_a32_window_setup.cpp:581-582`;
  - `runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_device.cpp:284,859`;
  - `SWITCH_PORT.md:425-470`, `docs/GUIA_PORT_3DS_SWITCH.md:355-372,466-476`;
  - perf.txt e deko3d.txt de `bench/mm3d-tour-2` (MM3D) e de `bench/p7e` (OoT3D).
- Três agentes de pesquisa fizeram a leitura dos repos externos. Conferi as alegações que entram no topo:
  - os SHAs do John e a relação de ancestralidade (comando acima);
  - os números de `0633181:SWITCH_PORT.md`;
  - `switch_libc_fast.cpp:1-40` e `v1.1-cpu-plan.md:10-26` do Dusk;
  - `Oot3dPicaDiagnosticDrawIdsEnabled` no MM3D-PC (`program_descriptor.cpp:511-537`) e o nosso
    `program_descriptor.cpp:576-584`;
  - as chaves dos manifests.

## Conclusão

**O achado de hoje vem da nossa própria casa, não dos ports de fora.** O MM3D nasceu de uma base de 12/11 e
ficou sem três coisas que o OoT3D já usa no Switch:

- **Opções do gerador.** O C++ do MM3D sai do `ctr_convert.py` só com `--shards 256 --shard-strategy
  address-append` (`ctr_convert.py:107-115`).
  - O manifest do MM3D não tem `native_vfp_aarch64`, `vfp_zero_aware`, `lean_stack`, `giant_cold_*` nem
    `guest_overrides`; o do OoT3D tem todos.
  - No C++ local do MM3D, `Oot3dVfpNative` aparece 0 vezes e `Oot3dVfpMultiply` (software) 27924.
- **Trabalho do John na thread do jogo**: janela fastmem e caminhos rápidos de lista e de captura, todos na
  `integra-john-2`.
- **Perfilador do guest para o tamanho do MM3D**: ele está fixo na faixa de texto do OoT3D.

Os ports de fora trazem pouca coisa nova, e quase toda é de pacing ou de CPU do host, não do guest. O upstream
não tem commit desde 12/11.

### Lista ordenada (ganho esperado ÷ custo, cenário com o guest acima de 33,3 ms)

Custo: P = um arquivo e um teste. M = vários arquivos, ou cherry-pick com conflito, e uma rodada no console.
G = vários testes e várias rodadas. "Invalida PGO" quer dizer que exige nova coleta, porque muda o corpo dos shards
ou um header que eles inlinam (`GUIA_PORT_3DS_SWITCH.md:472-476`).

| # | Item | Fonte | Já temos? | Gargalo | Custo | Número da fonte | Quando | Selo |
|---|---|---|---|---|---|---|---|---|
| 1 | Caminhos rápidos da thread do jogo, do John: `list_walk_fast` (tabela de despacho da lista PICA), `vertex_snapshot_fast`, `texture_snapshot_fast`, `capture_delta`, despejo LRU em O(1) do cache de geometria, `plan_*` (sem a identidade canônica não lida; cobre também o "IDs de diagnóstico só com flag" do MM3D-PC, que fez o mesmo) | 1ff04ef2, 5901e96b, 9eb475dd, 5ee45f23, 7fcbbef6, 3c819d5e (integra-john-2); MM3D-PC fc4d8f6 `program_descriptor.cpp:511-537` | não: grep `list_walk_fast\|vertex_snapshot_fast\|capture_delta\|GeometryEvictions\|Oot3dPicaDiagnosticDrawIdsEnabled` vazio; nosso `program_descriptor.cpp:582-583` calcula os dois IDs sempre | thread do jogo, dentro do guest: `pica_capture_ms` 2,22 ms com 129,7 draws na última janela da s20, contra 1,16/49,3 no OoT3D p7e | M (6 cherry-picks sobre a base de 12/11); **não invalida PGO** (código do host) | nossa A/B no OoT3D: com essas chaves desligadas ficou pior (Market guest máx 19,36 contra 14,9 ms; `queda-guest-span-vfp.md:21`). Fonte John: lista 2,3–3,9× mais rápida, Kokiri 2,6 → 0,8–1,3 ms por passo (SP:6647-6651); captura 19–25 µs/draw no console (SP:6484); LRU 53,7 → 5,2 µs/draw na bancada (SP:6191); plano 12,3 → 5,4 µs/draw na bancada (SP:6472); MM3D-PC "~2.5% of the main thread" no PC | **agora**: próximo build depois de medir o PGO (vai junto do perfil atual) | CONFIRMADO |
| 2 | Opções do gerador que o OoT3D usa e o MM3D não: `--native-vfp-aarch64 --vfp-zero-aware --lean-stack` (e `--giant-function-instructions 1000`, que só encurta o build) | `ctr_convert.py:107-115`; manifests; `SWITCH_PORT.md:384,433-470`; `GUIA:360-370` | não: o manifest do MM3D não tem as chaves; 0 `Oot3dVfpNative` no C++ local (o C++ do Ryzen, com sítios, não foi conferido) | CPU do guest (o MM3D é cheio de VFP: 27924 multiplicações de software) | P no código, mais regerar, build completo e nova coleta de PGO; **invalida PGO** | `--lean-stack` no qemu: instruções −0,58%, stores −4,3%, stores de pilha −20,8% (`SWITCH_PORT.md:455`); VFP nativo: só o análogo x86 no Windows, 0,924 do tempo (`GUIA:360`); zero exato: o núcleo Mtx3x4 com ~4,7× menos instruções (`SWITCH_PORT.md:462`); no Switch: sem número | **depois do PGO medido**, num pacote só com o 3 e uma coleta nova | CONFIRMADO |
| 3 | Janela fastmem: reserva plana do espaço do guest; os acessos inline leem uma tabela de flags de página e vão direto à janela, sem percorrer a tabela de páginas | 07c27f8d, e0427212 (integra-john-2); `0633181:SWITCH_PORT.md:1953-2070` | não: grep `fastmem` só acha a linha de plano `SWITCH_PORT.md:1502` | CPU do guest, nos shards (o Thumb do MM3D roda no runtime decodificado e não ganha) | M; muda `oot3d_native_a32_memory.h`, que os shards inlinam: **invalida PGO** | estimativa da fonte, não medida: o percurso de página é ~19% das instruções; ganho ~7–10%, "about 2–3 ms of the 25–30 ms of guest logic per 30 Hz step" (SP:2068-2070) | depois do PGO medido, junto com o 2 | CONFIRMADO (o ganho é estimativa) |
| 4 | Perfilador do guest com a faixa de texto do título: hoje é fixo em 0x00100000 + 0x003CA000 (OoT3D); o texto do MM3D vai até 0x0061CFB4 (0x51CFB4 de tamanho), e os sítios do dekui ficam nessa sobra (0x5EDC48) | `window_setup.cpp:581-582`; `GUIA:1783` já anotava | não: o grep `0x003CA000` acha só essa chamada e o teste | ferramenta: é pré-requisito do 6 e da caça a picos | P; não invalida PGO | sem número | **agora** (barato, vai em qualquer build) | CONFIRMADO |
| 5 | `-fprofile-correction` e `-fno-profile-values` no PGO. O primeiro aceita contadores inconsistentes de várias threads. O segundo evita o perfil de chamada indireta, que lê `tpidr_el0` (0 no Horizon) | nfsmw-nx `app/CMakeLists.txt:236-253`; Dusk `CMakeLists.txt:1034-1041` | não (grep vazio; temos `-fprofile-update=single` e `-fprofile-partial-training`, `native_runtime.cmake:514,533-540`) | robustez do PGO (a coleta do MM3D já fechou 183/183, então o crash de boot não nos pegou) | P | sem número | quando a coleta for refeita (itens 2 e 3) | PARCIAL |
| 6 | Substituições nativas do MM3D: as rotinas do motor (memcpy, matrizes, curvas, uniforms do PICA) em C++ nativo com teste diferencial, como as 24 do OoT3D | `guest_overrides.json`; `2026-11-23-mm3d-mapa-especifico.md:80` (8 pares achados) | não (o manifest do MM3D não tem `guest_overrides`) | CPU do guest | G; invalida PGO | OoT3D: primeiro lote estimado em ~4% da lógica (`GUIA:305`); no Switch: sem número | depois do 4 (achar as quentes do MM3D) e do 2 | CONFIRMADO (que falta); ganho PARCIAL |
| 7 | Gerador N4 `--sparse-block-entries` com censo de hook gates | f063c4f0, 25b448b2 (integra-john-2) | não (grep `sparse_block_entries` vazio) | CPU do guest | M–G: o censo de 330 PCs é do OoT3D e precisa ser refeito no MM3D, com 2566 blocos de sítio; invalida PGO | estático, nos 4 shards mais quentes: instruções −14,3%, loads −14,5%, stores −22,2%; no console: sem número | depois do 2 e do 3 | CONFIRMADO |
| 8 | malloc direto: o newlib do devkitPro manda todo malloc acima de 31 B para `memalign(32)`, com até 2 frees extras sob o lock; embrulhar e chamar `_malloc_r` | Dusk `switch_libc_fast.cpp:5-9,33-38` (ideia de KartPadNX) | não: grep `wrap=malloc` vazio; já embrulhamos `_malloc_r`/`_memalign_r` para a guarda (`CMake/oot3d/game.cmake:559`): tem de compor com ela | CPU do host (plano, contêineres), um pouco da thread do jogo | P | "+2 to +9 FPS per zone together with fifo_quiet" e rwlock_quiet, no TP com mod; isolado: sem número | depois do 1 (A/B barato) | PARCIAL |
| 9 | Segundo núcleo do guest: threads que pedem o processor 1 rodam numa host thread fixa no núcleo 1 (mais `kernel_wake` e `kernel_retake`) | baf7f8aa, 2706cf21, 7c06aed8, 4430da1d, ea73f322 (integra-john-2) | não (grep `second_core\|kernel_wake\|kernel_retake` vazio) | thread do jogo, se o MM3D tiver thread no processor 1 | G (lock do kernel) | OoT3D: a thread de som custava 3,4–4,5 ms por quadro de 60 Hz, ~25% do guest; ida e volta de SVC 9,5–18,4 → 3,9–4,9 µs (teste de host) | depois: antes, conferir se alguma thread do MM3D pede o processor 1 | PARCIAL |
| 10 | Swap interval 2 quando o jogo está em 30 puro: cadência 2v constante, no lugar de pares 1v/3v | SwitchWakerHD `docs/frame-pacing-plan.md:39-60`; Dusk `frame_telemetry.cpp:268-300` | não: `gfx_deko3d_device.cpp:284` chama `dkSwapchainSetSwapInterval(mSwapchain, 1)` fixo | pacing (s20: 351 repetições, 44 nunca mostrados) | P (falta ver como conversa com o present thread e o `pacer_vsync`) | SwitchWakerHD: quadros de 1 vblank de 0–9 para 0; trocas de hold de ~30 para ~15 por janela; custa até 1 vblank de latência | depois que o guest couber em 33,3 ms (hoje o passo atrasado domina) | PARCIAL |
| 11 | Limitador do MM3D do upstream (`NativeFramePacingLayout` + `mm3d_frame_pacing.h`) | b8e9006c (upstream; etapa 1 de `2026-11-24-mm3d-60fps-plano.md`) | não | pacing | M | sem número | depois do guest | CONFIRMADO (ontem) |
| 12 | Núcleo 3 pelo forwarder (NPDM `highest_cpu_id=3`, máscara 0xF em vez de 0x7) para a render thread, o áudio ou o item 9 | SwitchWakerHD aa8666e, 2e3bef2, c6da1d8; DS2_switch 3743311 | não (grep `highest_cpu_id\|forwarder` vazio) | CPU (tira trabalho dos núcleos 1–2) | M (exige forwarder ou NSP) | a app fica com 75,7–89,5% do núcleo 3; threads do guest lá deram +1,9% de fps (main thread 34,17 → 33,47 ms); cópias de vértice +1,3% numa cena | depois | CONFIRMADO |
| 13 | Read-back de cópia de textura com fence + `PhysicalMemoryDefer`, no lugar da espera síncrona | John add90bdb (fora até da integra-john-2) | não (temos a espera em `gfx_deko3d_device.cpp:947`) | pacing e thread do jogo, só quando o jogo lê de volta o que a GPU copiou | P–M | OoT3D: 38,5 ms por cópia e 15 fps no flashback; depois: sem número | só se o MM3D fizer read-back (não medido) | PARCIAL |
| 14 | Malha de wake "quieta": só sinalizar se o outro lado anunciou que vai dormir; no libnx todo notify é `svcSignalProcessWideKey` | aurora `lib/gx/fifo.cpp:52-58` (Dusk) | não: grep vazio; nosso `notify_one` é incondicional (`gfx_deko3d_device.cpp:620,667,767`, `pica_preparation_queue.cpp`) | handoff jogo↔render/plano | M | o mesmo "+2 a +9 FPS" do conjunto do item 8 | depois; antes contar os wakes por quadro | PARCIAL |
| 15 | Clamp-to-border com cor de borda (registradores 0x081/0x091/0x099). No PC ele derruba o MM3D no Bombers' Hideout e na cena da ocarina; no nosso deko3d vira clamp-to-edge sem crash (`gfx_deko3d_pica_plan.h:30`) | upstream PR #168 (aberto, 3ba9219e) | não (grep `BorderColor` só acha o NRI) | qualidade | M | `unsupported_wraps=0` em todo o `deko3d.txt` da s20: o tour de 45 áreas não passa por isso | quando aparecer: conferir nas duas cenas | CONFIRMADO (que não temos); impacto PARCIAL |
| 16 | LTO do GCC nos shards + ordem de funções (`--section-ordering-file`) | nfsmw-nx 20f8dc1 `app/CMakeLists.txt:206-221,276-280` | não (grep vazio; o ThinLTO é só do Clang e está OFF, `build-mm3d.sh:100`) | CPU do guest (I-cache do A57) | G: o link LTO deles, com 144 MB de fonte, já precisou de `-flto=2` em 16 GB; o nosso C++ é maior | só combinado com chamadas diretas e PGO: 30,3 → ~34 fps (`performance-history.md:20`); isolado: sem número | depois de tudo | CONFIRMADO |
| 17 | Thread de lógica do MM3D-PC: o passo do guest numa thread própria, com snapshot copy-on-write por página para o host | MM3D-PC fc4d8f6 (`GuestStepWorker`, `BeginHostSnapshot`) | não (grep vazio) | pacing: sobrepõe o trabalho de host da thread do jogo; não baixa os 44–52 ms do guest | G | comentário da fonte: "~4.5 ms every other refresh" no PC; README: "fewer frame-time spikes", experimental e desligado; ganho medido: sem número | só se o guest chegar perto de 33 ms | CONFIRMADO (existe); ganho SEM SUPORTE |
| 18 | Modo produto do whole-AOT para o MM3D | upstream 892d6656, a3f82701 | não (`build-mm3d.sh:97`) | CPU do guest (despacho) | G | sem número | por último | CONFIRMADO (ontem) |

Itens pequenos, sem prioridade:

- VFP de software com `std::bit_width` e shift no lugar da divisão (MM3D-PC `a32_vfp_scalar.cpp`; nosso
  `:116,288`). Perde quase todo o efeito quando o item 2 estiver feito. Sem número. PARCIAL.
- `-fno-math-errno` nos shards (Dusk `SwitchOptions.cmake`). Não sei quanto o C++ do guest chama `sqrt` da libm.
  Sem número. PARCIAL.
- Staging em memória com cache de CPU (`DkMemBlockFlags_CpuCached` + flush), no lugar do nosso stream
  CpuUncached (`gfx_deko3d_device.cpp:859`). O SwitchWaker mediu 160,6 ms contra 2,47 + 0,52 ms num teste
  sintético e nada no jogo real (32,36 contra 32,47 ms, `FPS60_PLAN.md:930-933`). PARCIAL.
- Memo da resolução de pipeline por draw (Dusk h31: 26,69 → 29,27 fps, uma rodada, caminho Dawn). Não conferi o
  caminho estado→pipeline do deko3d, que roda na render thread. PARCIAL.
- Amostrador de PC de ~1 ms com `svcSetThreadActivity` + `svcGetThreadContext3` (Dusk `src/dusk/sampler.cpp`).
  - Conta a lição do Dusk: no Hyrule Field a thread principal deles passa ≈ 50% esperando (`svcSleepThread`
    29,5%, `svcWaitProcessWideKeyAtomic` 17,7%; `v1.1-cpu-plan.md:12-24`).
  - Nós já separamos `guest`, `present`, `pica_submit` e a espera no perf.txt, então a lição vale como conferência,
    não como ferramenta nova.
  - M. PARCIAL.

### Situação no OoT3D (conferido em 25/11, pergunta do Gustavo)

"Roda no OoT3D" não quer dizer "medido isolado". Conferido com `git merge-base --is-ancestor` na `gustavo/integra-john-2`
(linha das versões 1.0.x) e em `0633181:docs/pesquisas/2026-11-13-queda-guest-span-vfp.md:19-40`:

| Item | Roda no OoT3D | Medido isolado no console |
|---|---|---|
| 1. Caminhos rápidos do John | sim (1ff04ef2, 3c819d5e na integra-john-2) | sim: desligados, Market guest máx 19,36 contra 14,9 ms (13/11) |
| 2. Opções do gerador | sim (manifest do OoT3D) | não: só o lean-stack no qemu (−20,8% de stores de pilha) |
| 3. Fastmem | sim (07c27f8d; dentro da v1.0.2, 2aea548a) | não: só a estimativa da fonte (7–10%) |
| 4. Perfilador | sim (faixa do OoT3D) | não se aplica |
| 5. Flags de PGO do nfsmw/Dusk | não | não |
| Dusk (malloc direto, swap interval 2, wake quieto, staging) | não | não |

Decisão do Gustavo (25/11): o que for medido primeiro no MM3D volta para teste no OoT3D. Vale para os itens 5 e do
Dusk, que nunca rodaram, e para a medida isolada dos itens 2 e 3, que rodam no OoT3D sem número próprio.

## Decisão e alternativas rejeitadas

Decisão proposta (nada aplicado):

1. **Agora, sem perder o PGO em compilação:**
   - **Já:** item 4 (perfilador com a faixa do MM3D);
   - **no build seguinte à medida do PGO:** item 1 (os seis caminhos rápidos do John, por cherry-pick da
     `integra-john-2`, com os testes dele).
   - Nenhum dos dois mexe nos shards.
2. **Depois do PGO medido, numa rodada só:**
   - itens 2 e 3 (opções do gerador + fastmem), com o item 5 nas flags;
   - regerar o C++ uma vez, fazer uma coleta de PGO nova com o tour de 183 acks e medir contra a NRO com
     PGO de hoje.
   - Juntar evita pagar duas coletas: cada um sozinho já invalida o perfil.
3. Em seguida: item 6 (substituições, guiadas pelo perfilador do item 4) e o 7 (N4, com censo do MM3D).
4. Pacing (10, 11, 13, 14) e núcleos (9, 12) só quando o guest couber em 33,3 ms. Antes disso o passo atrasado
   domina a irregularidade.

Rejeitado:

- **Do upstream:**
  - a free list do heap no host (3fcb27ca), que eles reverteram em 5cd7a9d1;
  - não há nada de desempenho novo desde 12/11.
- **Clocks:**
  - GPU Boost do Dusk (`apmSetPerformanceConfiguration` 0x92220008, `gpu_boost.cpp:26-29`): a própria fonte diz
    que põe a CPU em 1020 MHz;
  - modo de desempenho do John com clkrst (606f98b3);
  - `appletSetCpuBoostMode` (Dusk e ds2scholar).
  - O sys-clk já nos deixa em 1785 e a regra é não mexer em clkrst ou pcv no app (`SWITCH_PORT.md:807`).
- **Coisa de 60 fps ou de interpolação**, contra o gargalo de hoje:
  - `pacer_entry_recover`/StaleRatio e a meia-quadro do Full 60 do John;
  - a interpolação do dekui e a do Dusk (h33);
  - `deko3d_clear_draw` (db70e738): desligado na fonte e com ganho só estimado.
- **Só decomp:** no Dusk, o mapa id→ator, as display lists de grama, o reuso de uniforms do GX e o NEON nas
  folhas do jogo. Para nós isso só entra como substituição por PC (item 6).
- **Só Vulkan/NVK/Mesa/x86:**
  - mesa-switch e o pipeline cache do DS2_switch;
  - a troca de driver Mesa do Dusk;
  - o PR #22 do MM3D-PC (glslang e pipelines Vulkan);
  - os caches de vertex layout e de pipeline do MM3D-PC, que só o Vulkan/NRI usa;
  - o VFP com float do host do MM3D-PC: `#if defined(__x86_64__)`, e nós já temos o nativo de ARM64 (item 2);
  - `nwindowSetSwapInterval(0)` do nfsmw.
- **Backend deko do Ocarina-ReTuned:**
  - validado só em emulador;
  - faz `dkFenceWait` a cada submit (pior que o nosso anel de fences);
  - compila GLSL no console (nós pré-compilamos);
  - o orçamento de textura, o LRU, o cache de sampler, a LUT por hash e o hash de conteúdo, nós já temos.
- **ReadFast/WriteFast frios do MM3D-PC:** já temos (`OOT3D_AOT_COLD` em `oot3d_native_a32_memory.h:30,315-332`).
- **`-fno-stack-protector`:** é o padrão do devkitA64.
- **`-fno-trapping-math`:** arrisca a emulação exata das flags do VFP.
- **`rwlock_quiet` do Dusk:** não usamos rwlock nem `shared_mutex`.
- **mimalloc/jemalloc:** nenhuma fonte usa (SEM SUPORTE).
- **`-O2` nos shards do nfsmw:** sem resultado.
- **Afinidade com máscara exclusiva:** o nfsmw mediu pior, e já temos o mapa de núcleos.
- **Tiled cache do SwitchWakerHD:** nunca verificado no console.
- **mm3d-dekui e mm3dr:** nenhum patch que corte trabalho do jogo (culling, distância de desenho).

## Em aberto

- O ganho do PGO do MM3D (build "use" em compilação no Ryzen). A ordem acima parte de "o PGO não resolve sozinho".
  Se ele já levar as áreas pesadas para perto de 33 ms, os itens 1 e 2 passam a ser margem.
- O C++ que o Ryzen compila hoje (`/root/agentes/conv/mm3d/cpp`, com sítios) não foi conferido. A cópia local, de
  23/11, e o `ctr_convert.py` dizem que ele saiu sem VFP nativo; falta confirmar no manifest de lá.
- Os números do John são do OoT3D, a maioria de bancada ou estimativa. Nossa única A/B no console é agrupada:
  todas as chaves juntas, no Market.
- O cherry-pick do item 1 sobre a base de 12/11, que já tem as levas do MM3D: conflitos não avaliados.
- Se alguma thread do MM3D pede o processor 1 (decide o item 9).
- Se o MM3D faz read-back de cópia de textura (item 13) e se usa clamp-to-border fora do tour (item 15).
- A fastmem com o Thumb do MM3D e com as regiões de memória do MM3D (o John só testou o OoT3D).

## Custo de trazer os caminhos rápidos do John (25/11, depois do PGO)
- Os 6 commits (7fcbbef6, 3c819d5e, 5ee45f23, 1ff04ef2, 5901e96b, 9eb475dd) não entram sozinhos: dependem de
  163 commits anteriores do John (a captura por delta, `oot3d_native_pica_capture_delta.cpp`, não existe no
  MM3D). Simulação com `git merge-tree --merge-base=<c>^ HEAD <c>`: 1, 3, 7, 10, 9 e 12 conflitos.
- O merge já resolvido do OoT3D (60900e50, testado no console) traria 302 commits (227 do John), 617
  arquivos, +102 743/−10 880 linhas; `git merge-tree --write-tree HEAD 60900e50`: 34 arquivos em conflito,
  12 deles no backend deko3d (onde estão a Tael e o quadro 16:9 do MM3D) e 4 no PT-BR.
- A fastmem (07c27f8d, e0427212) também vem dessa linha: fora do MM3D.
- Decisão pendente do Gustavo: merge inteiro, ou seguir sem o John e ir para o gerador (VFP nativo).

## Rodada 2: gerador + flags de PGO (25/11, decisão do Gustavo: sem o John por ora)
- `ctr_convert.py` repassa `--native-vfp-aarch64 --vfp-zero-aware --lean-stack` ao gerador (8694ef81, 7933ad71);
  PGO com `-fno-profile-values` nos dois lados e `-fprofile-correction` no uso (d8688db1).
- C++ regerado no notebook (232 s) das mesmas entradas do C++ da NRO com PGO (functions.json e
  aot_program.json com o mesmo md5 no notebook e no Ryzen), com o manifesto de shards anterior: 21943 funções,
  1775465 instruções e 256 shards, como antes. Contagem nos shards: `Oot3dVfpMultiply` em software
  43346 → 0; `Oot3dVfpZeroAwareMultiply` 27924, `...MultiplyAccumulate` 12342, `...Add` 8662,
  `...Subtract` 7718, `Oot3dVfpNativeFromSigned` 10974, `...Compare` 7940. Pasta `~/oot3d-work/conv/mm3d-vfp/cpp`
  (no Ryzen `/root/agentes/conv/mm3d-vfp/cpp`, md5 do generated.cpp 2ad16b58).
- A fastmem fica de fora: vem da linha do John (ver acima).
- Próximo: NRO de coleta, tour de 183 acks, NRO com PGO, tour contra a 3ed1389c (29,2 fps, guest 27,21 ms).

### Resultado da rodada 2 no console (25/11, 15:31-15:45): REJEITADA
- NRO 7eac29e8 (C++ com `--native-vfp-aarch64 --vfp-zero-aware --lean-stack`, PGO da coleta nova 183/183 com
  `-fno-profile-values`/`-fprofile-correction`) contra a 3ed1389c, mesmo tour, mesmo clock (1785/614, portátil):
  fps global 29,2 → 22,5; p10 27,5 → 19,9; mínimo 24,8 → 17,6; guest (perf_report) 26,57 → 42,35 ms;
  guest médio das 45 áreas 27,21 → 43,90 ms (+61%), as 45 piores (Road to Southern Swamp 25,70 → 50,12,
  East Clock Town 25,59 → 48,85). `~/oot3d-work/bench/mm3d-vfpuse-tour`.
- Hipótese (não medida): as operações VFP não escrevem FPCR, mas cada saída do caminho rápido troca o FPCR
  duas vezes (`Oot3dGuestFpSlowPathScope` no acesso lento à memória, `oot3d_native_a32_memory.h:458,493`;
  `Oot3dGuestFpHostCallScope` nas chamadas ao runtime, `oot3d_native_whole_aot_runtime.h:350-748`). O MM3D
  não tem fastmem (quase todo acesso é lento) e roda o Thumb no runtime decodificado; o OoT3D tem as duas
  coisas a favor. Não separado: o quanto vem do VFP e o quanto do `-fno-profile-values`/`--lean-stack`.
- Gustavo (25/11): "a gente já testou isso no oot3d e ele ficou ruim também". Sem registro achado (git log,
  docs/pesquisas, SWITCH_PORT.md, memória): o produto do OoT3D é gerado com as três opções desde 18/10
  (SWITCH_PORT.md:343,384). Em aberto: A/B do VFP nativo no OoT3D no console.
- Decisão: o MM3D fica com o C++ sem essas opções (o da 3ed1389c); no Switch voltou a 3ed1389c, a 7eac29e8 saiu
  (cópia em `~/oot3d-work/conv/mm3d-vfp-pgouse`). Não religar o VFP nativo no MM3D sem a fastmem e sem medir
  a troca de FPCR.
