# MM3D a 30 fps sem overclock: onde está o tempo e o que mais rende (01/12)

## Pergunta
O Gustavo quer o MM3D a 30 fps estáveis sem overclock. O que traz mais ganho agora? Busca extensa: levantamento
interno (docs/git), perfil dos tours de hoje e outros ports (web). Três agentes de leitura; as alegações principais
foram conferidas no código (marcadas abaixo).

## Medida (NRO a6efef1b, roteiro das 12 pesadas md5 99667373, só as janelas entre o 1º warp e o fim)
Tours `~/oot3d-work/bench/mm3d-fastmem-pgouse-pesadas-1` (1785/614/1600) e `...-pesadas-307` (1020/307/1331, clock de
fábrica de homebrew; o warp 27 Snowhead Temple falhou: "entrada 0x3C00 não chegou").

| ms por quadro | 1785/614 | 1020/307 | razão |
|---|---|---|---|
| fps (tour) | 29,6 | 20,5 | |
| trabalho da thread do jogo (total − present) | 24,31 | 39,66 | 1,63 |
| guest | 22,55 | 36,88 | 1,64 |
| guest_in_pica (Δ do acumulado / 150) | 5,38 | 9,20 | 1,71 |
| GPU `busy_ms` (dkperf) | 23,82 | 40,48 (DRS média 2,79) | |
| render thread `rt_ms_step` | 4,35 | 8,90 | 2,05 |

- O guest é tempo de CPU: `game_cpu` (ThreadTickCount) × total dá 98% do trabalho fora do `present`; a razão por área
  fica entre 1,57 e 1,71 (CPU ×1,75), menor nas áreas presas pela GPU. A hipótese antiga "guest inclui espera de GPU"
  fica SEM SUPORTE nesta NRO.
- A 307 as duas estouram: jogo 36–43,5 ms, GPU 33–49 ms por área. Pior: Ancient Castle of Ikana (GPU 48,9, jogo 40,0);
  Zora Cape é a pior de CPU (43,5). Para 33,3 ms faltam ~6,4 ms de CPU na média (~10 em Zora Cape) e ~7 ms de GPU.

## Achados (C = conferido no código por mim)
1. **DRS calibrada para 15 fps a 30 Hz (C).** `window_frame.cpp:237` configura o orçamento `2000/rateHz` (66,7 ms) e
   sem interpolação o "par" é um quadro só (`:384-387`): só desce com GPU acima de ~53,7 ms. No tour de 307 mexeu 38
   vezes (picos), no de 614 nenhuma. O John registrou o mesmo ("No change at 30 FPS", SWITCH_PORT integra-john-2:5920).
   Correção: orçamento de 33,3 ms sem interpolação e piso ~2,0 (2,25 estimado em 32–40 ms em Ikana: não basta).
2. **ZCULL desligado (C).** `gfx_deko3d_device.cpp:289` `DkQueueFlags_DisableZcull`, copiado do Aurora pelos decalques.
   A correção existe: `DkInvalidateFlags_Zcull` antes das sequências com depth bias (SwitchWakerHD PR #78: grama alta
   41,9 → 34,8 ms de GPU em clock de fábrica; LostOdyssey PR #34: −0,67 ms).
3. **GPU 460,8 MHz é clock oficial**, não overclock: APM `0x92220008` = CPU 1020 / GPU 460,8 / EMC 1331,2 (Dusk
   `gpu_boost.cpp:20-30`; Gears-NX: "official 460.8 MHz GPU mode… not an overclock", 30 fps em clock de fábrica com isso).
4. **Chaves de captura já compiladas e nunca medidas uma a uma** a 1020: `vertex_snapshot_fast`,
   `texture_snapshot_fast`, `geometry_lru_fast`, `plan_no_identity`, `plan_in_place`, `plan_parallel` (opt-in, fora
   do SD). A captura custa 9,2 ms do guest a 1020.
5. **Fila do GSP dentro do guest:** no perfil de 25/11 o SendSyncRequest→TriggerCmdReqQueue custava 5,21 ms/quadro a
   1785 (~21% do guest; 3,70 de frontend da lista). Sem svc_profile nesta NRO: medir.
6. **Perfil do guest plano** (maior função 3,41%); memcpy, Mtx3x4_Multiply, cópias de matriz e free do alocador
   somam ~6,6% bruto: substituições nativas valem ~1–2 ms a 1020 (estimativa).
7. **LTO + PGO** é o maior ganho medido fora (SASRT/Gears-NX: +9,2% fps); invalida o PGO, vai num pacote só.
8. Outros (PARCIAL, a medir antes): acesso à pilha sem checagem de página (Pinyon #431: −17% instruções), cache de
   alvo por sítio indireto (3dsrecomp PR #26), possível duplicação de instruções no manifest (1,78 M instruções contra
   ≤1,08 M palavras na faixa), Thumb interpretado (223 funções), flags de inline do John (34ca5881),
   uma amostra por linha no deko3d (0604d730, só no Vulkan), `HwCompression`, passagem direta do TEV.
- Alegação de agente descartada: "FPCR escrito sem condição" — os escopos de `oot3d_guest_fp_environment.h` só agem
  com o VFP nativo ativo (`mActive`), desligado no MM3D; só volta a valer se o VFP nativo for religado.

## Ordem proposta
1. GPU, barato e sem invalidar o PGO: DRS com orçamento de 33,3 ms e piso 2,0; ZCULL com invalidate; GPU 460,8 pelo APM
   (se o Gustavo aceitar 460,8 como "sem overclock"). Medir a 1020/307 e 1020/460,8.
2. CPU sem rebuild: 6 chaves de captura, uma por tour a 1020; um tour com `svc_profile` para medir a fila do GSP.
3. CPU com rebuild, num pacote com uma coleta de PGO: LTO, flags de inline, natives de memcpy/matriz/alocador.

## Clocks oficiais (switchbrew PTM_services#PerformanceConfiguration, lido 01/12)
- Padrão do sistema: `GetCurrentPerformanceConfiguration` "default value is 0x00020003" = CPU 1020 / GPU 307,2 /
  EMC 1331,2 (é o clock do tour `-pesadas-307`).
- O que um jogo pode pedir (`ISession::SetPerformanceConfiguration`), CPU sempre 1020: portátil até 0x92220007 =
  GPU 460,8 / EMC 1600 (0x92220008 = EMC 1331,2); docked até 0x00010001 = GPU 768 / EMC 1600 ("only available while
  docked"). CPU 1785 só no boost (0x92220009/A), com a GPU em 76,8: serve para carregamento, não para jogar.
- A página não diz o padrão por modo (portátil/docked) nem o que o jogo recebe sem pedir.

## Decisão (01/12, depois da tabela de clocks)
O Gustavo: "vou rodar com overclock mesmo então". A meta sem overclock fica de lado; o clock de trabalho volta a ser
o dele (1785/614/1600, regra desde 30/11). Sem resolução dinâmica (decisão do mesmo dia). O ZCULL e os cortes de CPU
seguem valendo para segurar 30 sem queda nesse clock (a 614: fps 29,6, p10 28,8 nas pesadas).

## ZCULL medido (01/12, 1785/614/1600, sem DRS, roteiro 99667373, 51/51 acks)
NRO 0081f734 (ec862dfe) com `config/deko3d_zcull` (`bench/mm3d-zcull-pesadas-2`) contra a a6efef1b sem ZCULL
(`bench/mm3d-a6ef-volta-1`) e o tour da manhã (`bench/mm3d-fastmem-pgouse-pesadas-1`):

| | sem ZCULL (a6ef) | sem ZCULL (manhã) | com ZCULL |
|---|---|---|---|
| GPU `busy_ms` médio da sessão | 21,38 | 21,79 | 21,78 |
| quadros perdidos (soma das 12 áreas) | 14 | | 8 |
| áreas a 30,0 fps cravados | 5 | | 8 |

- O ZCULL agiu (19146 invalidações em 430806 draws, 4,4%) e não baixou a GPU: sem ganho mensurável neste conteúdo.
  A diferença de quadros perdidos está dentro do ruído de uma rodada (falta repetir).
- Tours que pararam logo após o save (gameplay=false a ~6 s): o Link morreu e, na morte, quadros de ~200 ms
  "render" com 9083 draws no programa uber: o pack v7 não tinha os shaders da morte/game over. Pack v8 (+22) e v9
  (+9, depois deste tour) em `~/oot3d-work/conv/mm3d-pack-v{8,9}`. Uma rodada com a mesma NRO 0081f734 deu certo
  depois: as falhas não eram da NRO.

## Rejeitado pelas fontes
Dual issue, tiled cache, folhas sem frame, floats via NEON, quarto núcleo, ordem de funções, ThinLTO isolado.

## Em aberto
- Meta de clock: 1020/307 ou 1020/460,8 (decisão do Gustavo). A decisão de 26/10 ("não investir em 1020/307",
  CLAUDE.md) foi trocada pelo objetivo de hoje.
- Por que o guest caía com a GPU mais rápida em 30/11 (d46d79f1: 24,19 a 614 contra 21,51 a 922): banda de memória?
- Novos ports deko3d não lidos: jc2nx, ssasr-nx, timeshift-nx, sleeping-dogs-nx, tekken6-nx, boku3-nx, spm-nx, FZeroGX-nx.
- Upstream coccofresco: sem commits desde 672d13f1 (12/11); issues #177 e #182 (crashes no ciclo de dia) talvez valham
  para o MM3D.
