# Janela fastmem do John no MM3D

Data: 2026-11-30 · Título(s): MM3D (código genérico, o OoT3D usa o mesmo) · Branch: `mm3d-fastmem` (base `bea275b1`)

## Pergunta

Portar para o MM3D a janela fastmem do John Uzoka (branch `integra-john-2`): os acessos guest inline
deixam de percorrer a tabela de páginas e vão direto a `base da janela + endereço`, guiados por uma
tabela de flags por página. Era o item 3 de `2026-11-25-mm3d-melhorias-outros-ports.md` e de
`2026-11-27-mm3d-proximos-passos.md`. O cherry-pick direto conflitava já no primeiro commit
(`6aba1ad9`), porque o MM3D divergiu (tradução, `UnmapRegion`, `KernelState`, `FillPattern`).
O que entra, o que fica de fora, e o resultado continua exato?

## Fontes

- Commits do John, lidos com `git show`: `6aba1ad9` (cards por página), `baf7f8aa` (segundo núcleo),
  `c80cecf1`/`b0ecdc5d` (fase 1), `e0427212`/`d6854daf` (fase 2), `627c5938` (diff sob o qemu),
  `07c27f8d` (ligada por padrão), `19a8ea64` (créditos).
- Números do John: `git show 0633181:SWITCH_PORT.md`, linhas 1953-2088.
- O `generico-john` (`9b0daafb`, 27/11) já tinha juntado essa linha com o genérico do MM3D. Ele serviu
  de conferência: a memória (`.h`/`.cpp`) e a janela daqui só diferem dele no que é do MM3D e no que
  ficou de fora. Comando: `diff <(git show generico-john:<arquivo>) <arquivo>`.
- Layout do MM3D: `docs/MM3D_PORT.md` (texto `0x00100000`, 0x51CFB4 bytes, até `0x0061CFB4`; rodata
  `0x0061D000`; data `0x0064B000`; BSS até `0x007CF000`). Blocos: `oot3d_native_a32_ctr_host.cpp`,
  svc 0x20 (`UnmapMemoryBlock` → `UnmapRegion`). Estado do kernel: `RegionInfos` (svcQueryMemory).
- Reproduz: build de host `~/oot3d-work/build-host-mm3d-fastmem` (Debug, `-j 2`), `tests/switch/run.sh`,
  `python3 tests/switch/test_bug_guards.py` e os diffs
  `tools/oot3d/native_a32_runtime/memory_lean_diff/run_{memory_lean,store_sequence}_diff.sh`.

## O que entrou (commits no `mm3d-fastmem`)

| Commit | Origem | O quê |
|---|---|---|
| `227e4041` | `6aba1ad9` | cards por página no lugar do contador global (ABI 4); `FillPattern` marca com `NoteWrite`; `TestMemoryFillInPlace` confere os dois contratos de geração |
| `60e68ef4` | parte do `baf7f8aa` | `oot3d_native_a32_second_core.h` (inerte) e a parte da memória: trava do kernel, parada do mundo, monitor exclusivo global |
| `146f3fa5` | `c80cecf1` | fase 1: regiões em base + endereço, gancho do alocador (newlib no Switch, `operator new` nos testes de host) |
| `2beba7eb` | `b0ecdc5d` | guardas, alvo `oot3d_switch_guest_window_tests` no `run.sh`, relatório "fastmem_window at exit" |
| `9b6e5d8d` | nosso | `config/fastmem_window` na pasta do produto (`sdmc:/switch/mm3dre` no MM3D) |
| `753cbcfc` | `e0427212` | fase 2: caminhos inline pela tabela de flags e pela janela, cards de 2 bits, monitor global também no núcleo único (ABI 5) |
| `8cba2573` | `d6854daf` | guardas da fase 2 e scripts de diferença com a base de janela e monitor |
| `facd5789` | `07c27f8d`, `627c5938` | ligada por padrão no Switch; o arquivo só desliga (`off`/`0`) ou pede `verify` |
| `54acdd78` | nosso | include de `fast/switch_sd_root.h` no alvo do processo |
| `18dee9b1` | nosso | cópia para a janela mantém o `KernelState` (bug, com teste) |
| `b73d100e` | parte do `19a8ea64` | créditos de referência (usf4-nx/nfsmw-nx, sa2-nx) |

Comportamento: no Switch a janela liga sem arquivo. `sdmc:/switch/mm3dre/config/fastmem_window`
com `off` ou `0` desliga, e com `verify` confere as tabelas a cada mudança. No host,
`TRIAEVUM_FASTMEM_WINDOW=1|verify` liga, e só nos binários de teste que ligam o gancho; sem a variável
fica desligada, então os testes cobrem os dois caminhos. O log ganha
`fastmem_window: on base=… regions=… slabs=… route=… access=window` (ou `off (motivo) access=slow`).

## O que ficou de fora, e por quê

- **Segundo núcleo** (`baf7f8aa`, `2706cf21`, `e4280d76` etc.): `RunSecondCore`, a thread do núcleo 1,
  a bomba do DSP, `config/second_core`, as linhas de perf e `oot3d_native_a32_second_core_tests`.
  A fastmem só precisa do monitor exclusivo global e das travas (inertes sem `SetActive(true)`, que
  ninguém chama aqui). Ninguém conferiu se o MM3D tem thread no processor 1.
  O `TestMonitorInactive` do John virou `TestExclusiveMonitorSingleCore` no teste do processo, e o
  `TestTwoCores` saiu do teste da janela.
- **`BeginHostUpdate`/`EndHostUpdate`** (`f8b96aa2`, mixagem do DSP): é outra mudança, de áudio.
- **Peek do card no certificado** (`5901e96b`, `config/vertex_snapshot_fast` do John): o certificado
  lê o card antes de fazer o and-fetch atômico. O `vertex_snapshot_fast` do MM3D (`8d10a4e7`) foi
  portado sem ele, porque na época o MM3D não tinha cards. Sem o peek, cada `RangeWriteGeneration`
  faz um and-fetch por página. Fica como próximo passo, se a medida no console pedir.
- **Seções do `SWITCH_PORT.md`** do John: o registro fica aqui e nos commits.

## Diferenças do MM3D tratadas à mão

- `FillPattern` (MemoryFill no lugar, `f106f9ed`): `NoteWrite` no lugar do contador (fase 1 também com
  `ShadowNoteWrite`, posto pelo merge), trava do kernel.
- `UnmapRegion`: parada do mundo; o buffer liberado sai da janela pelo free do gancho, e
  `RebuildPageTable` refaz as flags.
- `KernelState`: `CopyRegionsHome` do John não copiava o campo. Com a janela ligada, um savestate
  carregado da memória devolvia todas as regiões como `Private`, e o svcQueryMemory responderia errado.
  O `TestMm3dLayout` falhou ("copy assignment kept the kernel states") antes da correção e passa
  depois. O `generico-john` tem o mesmo defeito.
- Pasta do SD: o John lia `sdmc:/switch/oot3dre/config/fastmem_window` fixo. A guarda "pasta do SD só
  pela macro do produto" do MM3D falhou por isso, e passou a passar com `TRIAEVUM_SWITCH_SD_ROOT`.
- `SelectReadyThread`: a limpeza do monitor entra depois da regra de yield própria do MM3D.
  `RestoreState` zera o monitor antes do `return`.
- O C++ gerado do MM3D (`~/oot3d-work/conv/mm3d/cpp`) não usa regiões de memória: o grep por
  `regionMemory.Commit`/`NativeA32UnobservedMemory`/`MarkRangeWritten` dá 0 arquivos. Então basta
  recompilar os shards (ABI 5), sem regerar. O C++ do Ryzen não foi conferido.
- O Thumb do MM3D roda no runtime A32 decodificado, pelo `MemoryBus` virtual (`Read32`/`Write32`…),
  que chama os mesmos `ReadFast`/`WriteFast`. Ele também passa pela janela, mas com a chamada virtual
  na frente.

## Exatidão

Rodado no notebook (build de host Debug `~/oot3d-work/build-host-mm3d-fastmem`):

- `run_memory_lean_diff.sh` contra a base `9b6e5d8d` (fase 1), `WINDOW=1`, arnês do John (sem os
  passos novos do MM3D): `memdiff: 2000000 operations, 200 episodes (200 in the fastmem window), zero
  divergences`. Isso compara bytes, `WriteGeneration`, `RangeWriteGeneration` por página e por faixa,
  fingerprints e `CaptureState`.
- `oot3d_switch_guest_window_tests` (com `TestMm3dLayout`), `oot3d_native_a32_process_tests` (sem a
  variável e com `verify`: `checks=79 mismatches=0`) e `oot3d_native_pica_transfer_tests` (sem a
  variável e com `verify`): ok.
- `python3 tests/switch/test_bug_guards.py`: 349/349.

No Ryzen (30/11, WSL, build de host Debug `/root/agentes/conv/build-host-mm3d-fastmem`; diffs no clone
`/root/agentes/conv/mm3d-fastmem-git` em d59fe08b, que já tem os passos novos do MM3D):

- `run_memory_lean_diff.sh`, base `9b6e5d8d`: `WINDOW=1` 2000000 operações, 200 episódios (200 na janela),
  zero divergências; `WINDOW=0` 2000000 operações, 200 episódios (0 na janela), zero divergências.
- `run_store_sequence_diff.sh`: `WINDOW=1` `runs=20000 divergences=0 digest=f7e34cbbe8509528
  window_runs=20000`; `WINDOW=0` o mesmo digest, `window_runs=0`.
- `tests/switch/run.sh`: 56 ok, 0 falhas, 1 pulado (o de áudio, esperado); 349/349 guardas.
- Sem a variável e com `TRIAEVUM_FASTMEM_WINDOW=1`: `oot3d_native_a32_process_tests`,
  `oot3d_native_a32_savestate_tests`, `oot3d_mm3d_restoration_tests`, `oot3d_mm3d_dev_warp_tests` (9/9),
  `oot3d_mm3d_window_session_tests` e `oot3d_mm3d_dekui_hud_tests` (7218); `process_tests` também com
  `verify`: ok.

Falta: a mutação (tirar o `MarkCard` do `WriteFast` e ver os testes falharem).

## Desempenho

Nenhum número daqui. Estimativa do John (não medida no console, `0633181:SWITCH_PORT.md:2066-2070`):
o percurso de página é ~19% das instruções do shard 064 do OoT3D. Se for 15–20% do tempo do guest,
cortar pela metade economiza ~7–10%, "about 2–3 ms of the 25–30 ms of guest logic per 30 Hz step".
Com a janela desligada (arquivo `off`, emulador, mapeamento recusado) a mesma conta dá +20–50% de
tempo do guest. Bancada do John (x86, mediana de 3): 64 stores de palavra 117,7 → 61,3 ns com a
janela e 259,7 ns sem ela. O ganho no MM3D só sai do console, e o PGO precisa de coleta nova: os
caminhos inline de todas as funções mudaram.

## Riscos

- **Janela desligada fica mais lenta que hoje**: no PC sem o gancho, no emulador ou com mapeamento
  recusado, todo acesso tipado vai ao caminho lento. A linha `access=slow` do log mostra isso.
- **Memória**: o John mediu ~8–12 MiB a mais no OoT3D (arredondamento de 2 MiB por grupo de slab,
  mais as duas tabelas de 1 MiB). O MM3D tem mais regiões e blocos mapeados, e o número dele não foi
  medido.
- **Exclusivos**: o token passa a ser o valor. Um store que deixa a palavra igual entre LDREX e STREX
  não falha mais o STREX, e uma escrita em outra palavra também não. É o comportamento do dynarmic e
  o do John com o segundo núcleo. O teste de host cobre isso; o console ainda não.
- **ABI 5**: todos os shards e os objetos que incluem `oot3d_native_a32_memory.h` recompilam.

## Alternativas rejeitadas

- **Cherry-pick direto da cadeia**: conflita em 6 dos 7 commits. Os conflitos são quase todos tradução,
  mas `CopyRegionsHome`, a pasta do SD, o yield do MM3D e o `UnmapRegion` precisavam de leitura.
- **Trazer o `generico-john` inteiro**: ele é a linha do John com o genérico do MM3D por cima, com 385
  commits que o `main` do MM3D não tem (segundo núcleo, grama, iluminação…). É muito mais que a fastmem.
- **Portar o segundo núcleo junto**: lock do kernel em todo SVC e serviço, sem saber se o MM3D usa o
  processor 1. Fica para depois, medido à parte.
- **Manter o token do LDREX como geração de escrita**: na fase 2 a geração deixa de mudar a cada store
  (não há mais marca global). O token antigo deixaria passar um STREX depois de uma escrita no mesmo
  endereço.

## Em aberto

- Ganho no console (guest_ms por área) e memória extra: medidas do coordenador, com coleta de PGO nova.
- `verify` no console uma vez (mismatches=0), save state e load com `access=window`.
- Se o MM3D tem thread no processor 1 (pré-requisito do segundo núcleo).
- O peek do card (`5901e96b`) com o `vertex_snapshot_fast` do MM3D.
