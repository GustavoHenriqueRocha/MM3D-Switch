# MM3D: o que seguir depois do percurso rápido da lista, e se vale tocar mais de uma frente (27/11)

## Pergunta
Com o guest abaixo de 33,3 ms em todas as áreas (NRO d46d79f1, pior área Zora Cape 31,23 ms), qual melhoria
seguir agora, entre as conversadas (fastmem, VFP nativo, caminhos rápidos do John, substituições nativas) e outras?
Faz sentido trabalhar em mais de uma ao mesmo tempo, com subagentes? (pedido do Gustavo, 27/11)

## Fontes
- `~/oot3d-work/bench/mm3d-listwalk-tour/svc_profile.txt` (sessão 32, 18900 quadros) e `perf_report.py --session -1`.
- `2026-11-25-mm3d-melhorias-outros-ports.md` (18 itens e a rodada 2 rejeitada), `2026-11-25-mm3d-tempo-por-svc.md`,
  `2026-11-26-mm3d-percurso-lista.md`.
- Código: `oot3d_native_a32_ctr_host_gsp.cpp:332-372` e `oot3d_native_pica_submission.cpp:1191-1248`;
  SM3DL `497828a7`.

## Onde está o tempo agora (d46d79f1, por quadro)
- Guest 24,19 ms (perf_report); folga na pior área ~2,1 ms.
- Fila GSP (TriggerCmdReqQueue) 5,163 ms, dos quais:
  - SubmitCommandList 4,012 ms: frontend 3,643 (captura dentro dele 1,92 ms com 119 draws, ~16 µs/draw; resto do
    percurso ~1,7 ms) e leitura 0,198;
  - MemoryFill 0,633 ms (1,0 por quadro, 626 µs cada);
  - romfs Read 0,303 ms (0,2 por quadro, 1,6 ms cada).
- Render thread: `present` 6,78 ms a GPU 922 e 7,84 ms a 614 (fora do guest).

## Achado: o MemoryFill roda na CPU mesmo quando vai para a GPU
`SubmitMemoryFill` da fila põe o fill na GPU (`MemoryFillDeferredToGpu = true`), mas o GSP chama
`ExecuteOot3dPicaMemoryFill` antes de olhar esse resultado (`host_gsp.cpp:358-362`): o fill é feito duas vezes,
e a cópia da CPU custa os 0,63 ms. O DisplayTransfer já tem a supressão equivalente
(`DisplayTransferCpuCopySuppressed`). No SM3DL o fill foi acelerado (7,05 → 0,127 ms por 768 KB, 497828a7), não
suprimido. Risco: o jogo ler pela CPU a memória limpa antes da GPU escrever; a mesma questão que a supressão do
DisplayTransfer já resolve.

## Candidatos, em ordem para o cenário de hoje

| # | O quê | Ganho no guest | Custo | PGO | Nota |
|---|---|---|---|---|---|
| 1 | Fill só na GPU quando adiado (`config/memory_fill_gpu_only`) | até ~0,6 ms (medido o custo, não o ganho) | P | não invalida | teste sintético: fill adiado não escreve na memória do guest |
| 2 | Resto dos caminhos rápidos do John (snapshots de vértice/textura, LRU O(1)) | sem número no MM3D; a captura já está a ~16 µs/draw, abaixo dos 19–25 do John | M | não invalida | `capture_delta` depende das linhas sujas que o MM3D não tem |
| 3 | Janela fastmem | 2–3 ms (estimativa do John, não medida) | G | invalida (coleta nova, 15 min no console) | pré-requisito para religar o VFP nativo |
| 4 | VFP nativo de volta | sem número; a rodada 2 piorou 61% sem a fastmem | P depois do 3 | invalida | só junto com o 3 e medindo a troca de FPCR |
| 5 | Substituições nativas | ~0,7 ms por lote de ~3 dias (4% de 17,8 ms, estimativa) | G | invalida | perfil plano (máx 3,4%) |

## Mais de uma frente ao mesmo tempo
- O gargalo não é escrever código: é o Ryzen (um build por vez) e o console (um tour de ~11 min por vez, aberto
  pelo Gustavo). Medir duas mudanças na mesma NRO sem chave separada foi o erro da rodada 2 (pacote com +61%, sem
  saber de quem).
- Dá para paralelizar o desenvolvimento quando cada mudança vem atrás de uma chave em `config/` (como o
  `list_walk_fast`): uma NRO só leva todas, e as A/B são tours trocando arquivos no SD, sem rebuild.
- Os itens 1 e 2 são código do host, em arquivos diferentes, e não invalidam o PGO: cabem juntos, com no máximo um
  subagente (o 2) num worktree próprio e o 1 aqui.
- O 3 (com o 4) muda o código que os shards inlinam e exige PGO novo. Medido junto com 1 e 2, mistura as causas;
  vai numa NRO própria depois de medir 1 e 2.

## Decisão proposta (o Gustavo decide)
Primeiro o segundo tour (GPU 922). Depois o 1 aqui e, se ele quiser, o 2 num subagente; uma NRO com as duas chaves e
tours A/B. A fastmem entra em seguida, sozinha.

## Em aberto
- O ganho real do item 1 (pode ser menos que 0,63 ms se a cópia na CPU esconder outra espera).
- Quanto do resto do percurso (~1,7 ms fora da captura) ainda dá para cortar.
