# MM3D: caminhos rápidos da captura e do plano portados do John (27/11)

## Pergunta

Quais caminhos rápidos da thread do jogo que o John fez no OoT3D (branch `integra-john-2`) entram no
MM3D portados à mão, cada um atrás de uma chave própria, sem mudar o resultado? Continuação do item 1
de `2026-11-25-mm3d-melhorias-outros-ports.md`; o `list_walk_fast` já entrou em e630327b
(`2026-11-26-mm3d-percurso-lista.md`) e serviu de modelo.

## Fontes

- Commits do John: 7fcbbef6 (LRU da geometria), 5901e96b (vertex_snapshot_fast), 9eb475dd
  (texture_snapshot_fast), 3c819d5e (plan_*), 5ee45f23 (capture_delta).
- Números do John: `git show 0633181:SWITCH_PORT.md`, seções "Geometry snapshot cache: O(1) LRU
  eviction" (linha ~6186), "Plan build cost per draw" (6424), "Vertex snapshot hit path" (6661) e
  "Texture snapshot and packet stages" (6771).
- Certificados no MM3D: `NativeA32Memory::RangeWriteGeneration` (máximo dos carimbos das páginas de
  4 KiB; nullopt com ponteiro de escrita escapado). Não há cards nem segundo núcleo.
- Quem lê a identidade canônica no MM3D: só a ponte Vulkan (`vulkan_bridge.cpp`, scene frame e histórico
  temporal), os backends `gfx_vulkan_*` e o rastro semântico (`semantic_trace.cpp`); o
  `gfx_deko3d_pica_draw.cpp` não lê (guarda).
- Reproduz: `tests/switch/run.sh` (testes `oot3d_native_snapshot_fast_tests` e
  `oot3d_native_pica_plan_build_tests`), `python3 tests/switch/test_bug_guards.py`.

## O que entrou (chaves em `config/` no SD, arquivo presente = ligado; sem arquivo = como antes)

| Chave | Commit | O que faz |
|---|---|---|
| `geometry_lru_fast` | e374a325 | despejo do cache de geometria (4096 entradas) pela lista intrusiva em vez da varredura `min_element`; mesma entrada despejada |
| `vertex_snapshot_fast` | 8d10a4e7 | visão e certificado diretos (`ViewCertified`) quando uma região só cobre a faixa; certificado por página e comparação só das páginas que mudaram; tabela da frente de 1024 posições |
| `texture_snapshot_fast` | 4c920450 | o mesmo para as texturas (tabela de 512 posições, limpa com o cache) e prefetch da posição do próximo pacote |
| `plan_no_identity`, `plan_in_place`, `plan_parallel` | este commit | identidade canônica vazia onde ninguém a lê (deko3d sem rastro semântico nem diagnóstico estendido); plano zerado no lugar, uniforms escritos nele e tabela de neblina reusada; worker e render construindo slots diferentes ao mesmo tempo |

As chaves do plano no John são de desligar (`plan_full_identity`, `plan_copy_build`, `plan_one_lock`);
aqui foram invertidas para seguir a regra das outras (presença = ligado). Desktop: as variáveis
`TRIAEVUM_GEOMETRY_LRU_FAST`, `TRIAEVUM_VERTEX_SNAPSHOT_FAST`, `TRIAEVUM_TEXTURE_SNAPSHOT_FAST`,
`TRIAEVUM_PLAN_NO_IDENTITY`, `TRIAEVUM_PLAN_IN_PLACE`, `TRIAEVUM_PLAN_PARALLEL`.

`perf.txt` ganhou: `geometry_lru_fast`, `geometry_misses`, `geometry_evictions` (bloco offload), o grupo
`vsnap:`, o grupo `tsnap:` e `plan_identity`, `plan_in_place`, `plan_parallel`, `plan_worker_draws`,
`plan_us_draw`, `plan_slot_waits`, `plan_slot_wait_ms`; `perf_report.py` resume os dois grupos novos.

## Exatidão (medida minha, no Ryzen/WSL, host)

- `oot3d_native_snapshot_fast_tests` (novo, sintético sobre `NativeA32Memory`, sem ROM): três filas
  (referência com tudo desligado, rápida com tudo ligado e uma que troca as chaves ao acaso) recebem os
  mesmos draws com escritas, reescritas com o mesmo valor, ponteiros escapados, escritas adiadas, alias,
  restore no meio e uma semente com troca de conteúdo das texturas. Cada draw: mesmos snapshots, mesmo
  conteúdo da memória, mesmos contadores; estado salvo igual a cada 16 quadros. Resultado no último
  commit da captura: 35.606 draws, 13.258 despejos, 5 restores; geometria comparada 161,0 M → 102,1 M
  bytes; texturas 79,4 M → 45,5 M bytes.
- Mutações pegas: despejar a segunda mais antiga (estado salvo difere); última sequência suja não
  comparada (snapshot difere); tabela da frente conferindo só o endereço (contadores diferem, depois de
  o teste ganhar draws com o mesmo endereço e outra contagem); textura comparando os certificados
  guardados com eles mesmos (snapshot difere); cache de neblina conferindo só a primeira palavra (plano
  difere em "fragment uniforms", depois de o teste ganhar trocas de uma palavra só da tabela: a troca da
  tabela inteira do John muda a palavra 0 junto e escondia essa mutação).
- Mutação não pega e por quê: manter os certificados velhos num acerto por conteúdo. Os bytes do cache
  não mudam num acerto, então certificados de quando eles eram iguais à memória continuam valendo; a
  limpeza é conservadora (igual ao John).
- `oot3d_native_pica_plan_build_tests` (do John, com a referência congelada
  `oot3d_native_pica_vulkan_plan_reference.inc`): conferi por diff que cada linha da referência está no
  `oot3d_native_pica_vulkan_plan.cpp` do MM3D em 0842f67c, então "igual a antes" vale aqui também.
  Passa, assim como `deferred_plan_tests`, `deferred_plan_soak_tests` (heap por draw: serial 2071,
  parallel 2077), `vulkan_plan_tests`, `offload_tests` e `pica_submission_tests`.
- Guardas: 285 → 304, todas verdes.

## Ganho esperado (números do John, OoT3D; nada medido no MM3D nem no console aqui)

- LRU: bancada -O2 com muitas faltas 53,7 → 5,2 µs/draw, cerca de 85 µs por despejo.
- Vértices: no console a etapa custava 10–18 µs/draw (55–69% da captura); bancada estável
  2,19–2,54 → 1,48–1,98 µs/draw. Estimativa dele para o console (inferência): −0,3 a −0,55 ms/step.
- Texturas: no console 2,6–3,7 µs/draw; bancada estável 0,64–0,89 → 0,51–0,61 µs/draw. Estimativa
  dele (inferência): cerca de −0,1 ms/step na textura.
- Plano: bancada 12,3 → 5,4 µs por build; quadro de 133 draws resolvido ao lado do worker 4,51 → 0,75 ms
  (85 draws: 3,02 → 0,46). No console ele mediu ~90–110 µs por build; a estimativa de −6 a −7,5 ms de
  render por quadro de step (cortando arbusto) é inferência dele.

## O que ficou de fora e por quê

- `capture_delta` (5ee45f23): depende das linhas sujas da captura por delta, que o MM3D não tem.
- A parte "tables deferred" do 9eb475dd (`Oot3dPicaStateTablesDeferred`): as tabelas do pacote deixadas
  ao log do capture_delta; sem ele não existe.
- O "card peek" do 5901e96b: a `NativeA32Memory` do MM3D não tem cards (o certificado é o máximo dos
  carimbos de página). A parte que ele economiza (par load/store exclusivo por página limpa no A57) não
  tem equivalente aqui.

## Riscos

- Nenhuma chave nasce ligada: sem arquivo no SD o jogo faz o que fazia. Ligadas, só o teste de host
  provou a igualdade; nada rodou no Switch.
- `plan_parallel` muda a ordem em que o cache de shaders se enche; o teste do John
  (`TestKeysDetermineSources`) cobre que a chave determina o programa.
- O prefetch do próximo pacote (texture_snapshot_fast) só vale se a posição falta no L2 do A57; sem o
  capture_delta o pacote do MM3D é maior, não medido.

## Em aberto

- Medir no console (tour do MM3D) cada chave ligada, com duas rodadas, olhando `vsnap:`, `tsnap:`,
  `geometry_evictions` e `plan_us_draw`; só então decidir se alguma nasce ligada.
- O John rodou o `plan_build_tests` sob TSan; aqui não rodei TSan.

## Resultado no console (27/11, GPU 922, CPU 1785, mem 1600, portátil, tour 183/183)
NRO c29fa667 (fill no lugar f106f9ed + os quatro commits acima) contra a d46d79f1, no mesmo dia, com
`config/svc_profile`. Guest médio das 44 áreas (`lab_tour_report.py`), ms:

| rodada | NRO | chaves | guest médio | áreas > 33,3 ms | frontend | leitura | MemoryFill |
|---|---|---|---|---|---|---|---|
| `mm3d-listwalk-tour2` (manhã) | d46d79f1 | — | 24,89 | 0 | 3,704 | 0,165 | 0,615 |
| `mm3d-chaves-desl` | c29fa667 | desligadas | 27,70 | 2 | 4,411 | 0,437 | 0,235 |
| `mm3d-chaves-lig` | c29fa667 | as 6 ligadas | 28,31 | 12 | 3,970 | 0,511 | 0,243 |
| `mm3d-base-d46-r3` (depois) | d46d79f1 | — | 22,74 | 0 | 3,488 | 0,144 | 0,628 |

- O fill no lugar faz o que devia: MemoryFill 0,62 → 0,24 ms/quadro.
- Mas a NRO c29fa667 é ~3–5 ms mais lenta no guest, já com as chaves desligadas, e a d46d79f1 rodada
  depois dela no mesmo console voltou a 22,74: não é o console, é a NRO.
- A leitura da lista, que nenhum dos commits toca, quase triplicou: o custo extra parece espalhado,
  não num caminho novo. As chaves são lidas uma vez na abertura e os caminhos novos só rodam com elas
  ligadas (conferido no código).
- Hipótese não confirmada: as duas NROs usam o PGO de 25/11 (`-fprofile-use`, `-fprofile-partial-training`);
  funções que mudaram de linha podem ter perdido o perfil. O log do build não tem aviso de perfil.

### Em aberto
- Separar o fill dos caminhos rápidos: NRO em f106f9ed (só o fill) contra a d46d79f1.
- Se o f106f9ed também cair, refazer a d46d79f1 com o build atual para ver se é o PGO ou o código.

### Bisseção (27/11 tarde)
| rodada | NRO | guest médio | áreas > 33,3 ms | frontend | leitura | MemoryFill |
|---|---|---|---|---|---|---|
| `mm3d-fill` | f106f9ed (só o fill) | 25,82 | 1 | 3,938 | 0,301 | 0,234 |
| `mm3d-bis-3b86e317` | 3b86e317 (fill + LRU + vértices) | 25,10 | 1 | 3,788 | 0,234 | 0,239 |

- LRU e snapshot de vértices não pioram: a diferença para a c29fa667 (27,70 com as chaves desligadas) está no
  snapshot de texturas (b5983d1d) ou no plano (c29fa667). Próxima rodada: NRO em b5983d1d.
- A primeira tentativa do tour da 3b86e317 parou no primeiro warp: o lab aceitou o passo `gameplay` com o demo da
  tela-título (cena 111, sem o Link) e, com a cena 65535 depois da pausa, o warp nunca andou
  (`~/oot3d-work/bench/mm3d-bis-3b86e317-titulo/acks.jsonl`, 2 acks). Corrigir: exigir o ator do jogador.
  **Corrigido em 30/11 (aec0cef1):** o ator do jogador já era exigido desde 25/11 (db4ed3ee), mas o demo do
  título tem o Link (posição -280, 0, -730 no ack), e entrada e cena são as mesmas da Cidade do Relógio Sul.
  Agora o primeiro Play depois do boot (sempre o título) não conta: só vale depois de o jogo sair do Play
  (seleção de arquivo). Teste `TitleDemoWithLinkIsNotGameplay` (falhava antes) e guarda nova.

### Bisseção, 2ª NRO (27/11 16:45, b5983d1d = fill + LRU + vértices + texturas)
- Tour 183/183, `~/oot3d-work/bench/mm3d-bis-b5983d1d`, CPU 1785 / GPU 614 / mem 1600, portátil.
- `lab_tour_report.py` contado do mesmo jeito nas duas (45 linhas de área): guest médio **24,19 ms** (máx 30,84,
  nenhuma > 33,3) contra 25,05 ms da 3b86e317 (máx 33,71, uma > 33,3). Uma rodada de cada.
- As texturas não pioram (melhoram ~0,9 ms). A piora vista na c29fa667 (27,70 desligada / 28,31 ligada) fica
  no último commit, **c29fa667 (plano)**. Próximo: olhar o que a c29fa667 muda mesmo com as chaves desligadas.
