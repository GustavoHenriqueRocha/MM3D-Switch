# MM3D: integração do upstream na linha Switch (levas 1 e 2 da rota A)

Data: 2026-11-23 · Título(s): MM3D EUR Rev 1 (0004000000125600), OoT3D, genérico ·
Branch `mm3d` (worktree `.claude/worktrees/mm3d`), base deko3d `4a7e4a24`, upstream origin/main
(coccofresco/TriAevum). Decisão de origem: `docs/pesquisas/2026-11-23-mm3d-integrar-upstream.md` (rota A).

## Pergunta

Trazer do upstream, por cherry-pick, os commits do gerador com Thumb (leva 1) e os do boot do
MM3D (leva 2), resolvendo à mão onde eles cruzam com o nosso trabalho (mídia ARMv6 do SM3DL,
raízes da descoberta do `ctr_convert`, serviços genéricos de título do MK7/SM3DL, salto de command
buffer da PICA), sem mudar o OoT3D. Critérios da leva 1: (a) testes do gerador verdes; (b) C++ do
OoT3D byte a byte igual ao do deko3d; (c) `ctr_convert` do MM3D passa do generate. Leva 2: testes
de host dos serviços CTR e da PICA verdes e boot probe do MM3D: até onde chega e qual o próximo erro.

## Fontes

- Commits da leva 1 na branch `mm3d` (upstream → nosso): `b77f12a7`→`7d70ef5a`, `3e27183b`→`06b13466`,
  `3cd558e7`→`1d09a9df`, `b1878f7a`→`37415625`, `5d8b549a`→`00de23b8`, `af9860df`→`a1dc44d4`,
  `407a4b43`→`98255aa4`, `85503360`→`6ddacf83`, `757f90ae`→`8e992a0c`, `0ccc7184`→`e79fd797`,
  `716b0ba6`→`6fc3f95f`, mais o nosso `a7aa2e88` (proveniência). Tag local `integra-leva1-fim`.
- Commits da leva 2: `70f97061`→`ded788f6` (pré-requisito, fora da lista original), `e2af9560`→`9d7a7ff0`,
  `c7479893`→`2d66e589`, `419bff1a`→`1683e8c7`. Cada mensagem traz `(cherry picked from commit …)` e
  a resolução.
- Testes do gerador: script `rodar_testes.sh` (scratchpad da sessão) roda cada
  `tools/oot3d/native_a32_runtime/test_*.py`, `titles/mm3d/a32/test_*.py` e `tools/ctr/test_*.py` com
  `~/.venvs/triaevum/bin/python -m unittest`, da pasta do teste e, se falhar, como módulo da raiz.
- C++ do OoT3D: mesmas entradas do build Switch (`~/oot3d-work/build-switch/CMakeCache.txt` e o comando
  de `SWITCH_PORT.md:381-387`): programa por `generate_whole_aot.py` (inventário do upstream fixado,
  `OOT3D_OPERATIONAL_oot3dExtractRoot=~/oot3d-work/extract`) e C++ por
  `generate_whole_aot_cpp.py --selection whole_aot_functions.json --code ~/oot3d-work/extract/exefs/code.bin
  --shards 256 --shard-strategy affinity --native-vfp-aarch64 --vfp-zero-aware --lean-stack --guest-overrides
  --giant-function-instructions 1000` + `apply_guest_overrides.py`. Saídas em
  `~/oot3d-work/conv/integra-check/{antes,depois}` (`antes` = worktree em `4a7e4a24`, `depois` = `a7aa2e88`),
  `cpp.sha256` e `programa.sha256` em cada uma.
- MM3D: `ctr_convert.py --work ~/oot3d-work/conv/mm3d --jobs 2 --force <rom>`, log em
  `~/oot3d-work/conv/mm3d/convert-leva1.log` (parado ao entrar no build local, que foi para o Ryzen).
- Boot probe no Ryzen (WSL): `/root/agentes/conv/mm3d/{src,cpp,extract,build}`, fonte no commit de
  `SRC_COMMIT`, `build_title_boot_probe.sh --jobs 3 --vblanks 600 --complete-gpu-work --run`,
  log em `/root/agentes/conv/mm3d/build.log`, relatório em `build/title/{report.json,stderr.log}`.

## Conclusão

### Leva 1 (gerador com Thumb)

- **(a) Testes do gerador: confirmado verde.** Depois da leva (`a7aa2e88`): `test_whole_aot_program` 24
  testes (18 antes), `test_whole_aot_cpp` 50 (46), `test_whole_aot_thumb` 11, `test_prove_whole_aot_coverage`
  13, `test_whole_aot_media_execution` 3, `test_whole_aot_media_core_vectors` 3, `test_pinned_local_extensions`
  4, `titles/mm3d/a32/test_whole_aot_inventory` 2, `test_discover_functions` 3, `tools/ctr/test_*` 16, e os
  demais como antes. Falham só os dois que já falhavam no deko3d por ambiente:
  `test_generate_whole_aot_guest_map` (sem `pytest` no venv) e `test_resolve_whole_aot_minidump` (módulo
  `resolve_whole_aot_minidump` não existe).
- **(b) C++ do OoT3D: confirmado igual.** 259 de 260 arquivos com o mesmo sha256 (os 256 shards, os três
  cabeçalhos/registro). Muda só `whole_aot_cpp_manifest.json`, em dois campos: `generator_sha256` (o gerador
  mudou, esperado) e `program_sha256`. O `aot_program.json` muda (`fea71586…` → `baabf4da…`) só na categoria
  de duas instruções do bloco 0x00495B34: `MRS r2, APSR` (0xE10F2000, 0x00495B38) e `MSR APSR_nzcvq, r2`
  (0xE128F002, 0x00495B44) passam de `decoded_system` para `core_system` (o `arm_ir.py` do 3e27183b classifica
  MRS/MSR APSR como operação do núcleo). `core_system` 282 → 284; funções, blocos, instruções e arestas iguais
  (12 442 funções, 162 766 blocos, 924 535 instruções). Geração: 518 s cada.
- **(c) MM3D passa do generate: confirmado.** discover: 20 813 funções, 1 243 002 instruções, 0 blocos sem dono,
  3 arestas sem destino, 5535 ponteiros de código em ro/data; seleção 20 810 funções com CFG fechado (2
  externas). generate: 20 810 funções, 1 655 188 instruções, 256 shards (598 MB). Os 1536 BLX imediatos do
  código ARM descoberto viram arestas `thumb_call` (fronteira Thumb chamada por `Oot3dAotCallExternal`, que o
  runtime executa no interpretador Thumb do 3e27183b). Discover + generate: 501 s. O erro de antes
  (`instruction 0xFA06D22F at 0x0014EBC0 is unsupported`) sumiu. Não foi preciso o inventário do upstream.
- O nosso discover não passa `thumb_ranges` ao `build_program`: o Thumb do MM3D é interpretado, não traduzido.
  A tradução Thumb do 85503360 só entra com o `titles/mm3d/a32/thumb_ranges.csv`.

### Leva 2 (boot)

- **Testes de host: confirmado verde** (Ryzen, build Debug -O0 do commit `1683e8c7`, `-j 3`, 109 s):
  `oot3d_native_a32_ctr_host_tests`, `oot3d_native_a32_ctr_fs_tests`, `oot3d_native_a32_process_tests`
  (inclui a rotação do yield do 70f97061), `oot3d_native_pica_frontend_tests`,
  `oot3d_native_pica_submission_tests`, `oot3d_native_a32_thumb_tests` e `oot3d_native_a32_media_tests`
  (do 3e27183b), todos com saída 0. Guardas estáticas `tests/switch/test_bug_guards.py`: 240/240.
- **Boot probe do MM3D: confirmado, para cedo.** `ctr_title_boot_probe` (-O0, 333 etapas, 740 s no Ryzen,
  md5 `4ef519bf77d89ecbdf2048d638a10d6d`), `--vblanks 600 --complete-gpu-work`, perfil `ctr_title` (genérico,
  serviços stub e timeouts do kernel ligados). Processo "Joker", title id 0004000000125600. Chega a 10 SVCs na
  thread 0 (prioridade 48), todos tratados: CreateAddressArbiter, ConnectToPort `srv:`, SendSyncRequest `srv:`,
  GetResourceLimit, GetResourceLimitCurrentValues, CloseHandle, ControlMemory ×2, DuplicateHandle. O 10º é
  **`svcQueryMemory` (0x02) em pc 0x0010FDFC, não implementado**: `run=faulted`, 0 de 600 vblanks, 0 fronteiras
  de quadro, 0 draws. Whole-AOT: 237 421 entradas, 0 faltas de memória, 0 saídas `unsupported`.
- O QueryMemory é do 65209ead do upstream ("kernel and APT behaviour Majora's Mask 3D boots through":
  QueryMemory sobre estados de memória tipados, GetThreadId com IDs não nulos, WaitSynchronization1, VBlank antes
  da fila de relay do GSP, APT:A, GlanceParameter). Ele não estava nas levas; é o próximo commit a trazer.

## Leva 3 (65209ead) e o próximo bloqueio

- `81954ead`: o `build_title_boot_probe.sh` passa a compilar sem `sensors`, sem teto de temperatura em vez de
  sair com 127. O teste `tools/ctr/test_build_title_boot_probe.py` falhava antes com 127.
- `59643b3c` (65209ead). Entram QueryMemory sobre estados de memória tipados, APT:A, VBlank sem fila de relay
  (não é erro), a correção do handle da fila de relay do GSP e a flag de núcleos manuais no processo.
  Ficam os nossos WaitSynchronization1/N, GetThreadId (0x100 + id) e GlanceParameter (módulo de applet).
  Testes de host: os 7 com saída 0 (Ryzen, 102 s).
- Boot probe (md5 `e6e3ff12be9138a5dab92977f70b2509`, 814 s): agora são 12 SVCs. QueryMemory, GetThreadId
  (0x100) e GetSystemTick são tratados. Depois a thread 0 cai em **MissingBlock em pc 0x00103E08**: não há
  código traduzido nesse PC. Seguem 0 vblanks e 0 quadros.
- Diagnóstico. Os bytes em 0x103E08 são ARM (`CMP r1, #0x6E`, 0xE351006E), logo depois de código Thumb
  (0x103DFE–0x103E05 no `thumb_ranges.csv` do upstream). O endereço está na seleção do upstream
  (`titles/mm3d/a32/whole_aot_functions.json`, 18 751 entradas) e falta na nossa descoberta (20 810).
  A comparação do upstream com a nossa descoberta:
  - entradas do upstream que a nossa descoberta não tem: 1450, das quais 315 Thumb (ímpares) e 1135 ARM;
  - das 1135 ARM, nenhuma cai dentro de uma função que descobrimos;
  - entradas nossas que o upstream não tem: 3509.

  Hipótese, ainda sem prova: são funções ARM que só o código Thumb alcança (BLX/BX do Thumb). A nossa
  descoberta não decodifica Thumb, então nunca chega a elas. Não é serviço faltando: é cobertura da tradução.
- Caminhos possíveis, sem decisão:
  - semear o `ctr_convert` do MM3D com as entradas ARM do upstream (`seed_roots`/`extra_roots` já existem);
  - fazer a descoberta seguir o Thumb (`thumb_ranges` + decodificador Thumb) para achar os alvos ARM;
  - usar a seleção do upstream inteira.

  Qualquer um deles regera o C++ (cerca de 500 s) e recompila (cerca de 800 s no Ryzen).

## Decisões nas resoluções

Leva 1:
- `b77f12a7`: dados do título direto em `titles/mm3d/a32/` (lugar final no upstream, 56747e4e), para os
  commits seguintes aplicarem sem conflito de localização.
- `3cd558e7` (`window_setup.cpp`): fica todo o nosso lado; entra só o registrador de cobertura
  (`TRIAEVUM_A32_COVERAGE`, só com `TRIAEVUM_DEVELOPER_TOOLS`). O resto do bloco deles era contexto que não
  temos (TitleAdapter/TitleSession, PC_DUMP/PROBE).
- `af9860df` (mídia ARMv6): fica a nossa implementação (4c8b9b8d, SM3DL); do upstream entra só o SEL, que não
  tínhamos. O teste deles virou `test_whole_aot_media_core_vectors.py` e roda contra a nossa lowering: antes do
  SEL falhava só no SEL (0xE6810FB2); os outros 17 vetores do núcleo do interpretador já batiam.
- `407a4b43`/`85503360`/`757f90ae` (`whole_aot_program.py`): `build_program` aceita as raízes nossas
  (`extra_roots`, `seed_roots`) e as deles (`inline_argument_calls`, `thumb_ranges`, `thumb_entries`,
  `dispatch_entries`). A segunda passada do fluxo semeia inventário + `seed_roots` + alvos A32 do Thumb + casos
  internos, com o `pointer_root_domain` (sem palavras Thumb). Sem fatos de título (OoT3D, SM3DL, MK7 pelo
  discover) nada muda: (b) e `test_discover_functions` provam.
- `407a4b43` (`whole_aot_cpp.py`): fica o nosso `OOT3D_AOT_STAT`; entra o `link_pc` (LR = BL+4, retomada pela
  aresta `resume`). `tools/ctr_title/data_pointer_entries.py` entra inteiro (versão do 407a4b43) porque
  `titles/mm3d/a32/whole_aot_inventory.py` importa `is_own_address_table_slot`.
- `85503360` (`test_whole_aot_thumb.py`): a asserção `return Oot3dAotReturned(value15);` é texto da lowering
  de LDM do upstream; na nossa o LDM sai por span (60c3fdbe). Passou a conferir `r4 = spanWords[0];` e
  `return Oot3dAotReturned(spanWords[1]);`, igualmente exata.
- `757f90ae`: dados de `titles/mm3d/a32` exatamente como no commit.
- `a7aa2e88` (nosso): o `test_pinned_local_extensions` do 0ccc7184 acusou proveniência velha do
  `a32_cpp_aot.py` (o nosso fb671895 nunca atualizou o `provenance.json`; já estava errado no deko3d). O
  registro passou a ter o sha256/tamanho do arquivo e cita a nossa extensão. Só o registro muda.

Leva 2:
- `70f97061` entrou antes do `e2af9560` porque este usa `NativeA32HostResult::Yield` (o SleepThread(0) que cede
  a vez à thread de mesma prioridade). Aplicou sem conflito.
- `e2af9560` contra os nossos serviços genéricos: fs:USER InitializeWithSdkVersion/SetPriority/GetPriority já
  eram nossos (MK7); fica a nossa versão, com prioridade inicial 0xFFFFFFFF como no Azahar e a chave
  `fs_priority` uma vez só no savestate (o auto-merge tinha duplicado membro, captura e restauração com padrão 0).
  Receive/GlanceParameter ficam no nosso módulo de applet (NoData sem parâmetro, como o Azahar); o teste de
  GlanceParameter do bloco deles é do 65209ead e espera Wait, por isso não entra. Entram ScreenCapPostPermission,
  ndm:u Suspend/Resume/Override/Reset/GetDefaultDaemons, dsp Flush/InvalidateDataCache e o diagnóstico estendido.
- `c7479893`: o salto de command buffer da PICA já era nosso (SM3DL, aplicado ao fim do pacote, com testes).
  Ficam os nossos `oot3d_native_pica_frontend.*` e o nosso leitor no `window_setup`; sai o
  `ReadCommandBuffer` deles; o `triaevum_oot3d_pica_host.cpp` (host de PICA do módulo, que não tinha leitor)
  passa a instalar o nosso `MakeOot3dPicaCommandBufferReader`. Não entra o "só o OoT3D EUR prepara a família de
  programas de partida": usa TitleAdapter (não temos) e mudaria MK7/SM3DL na janela.
- `419bff1a`: entra só o relógio do guest em µs (`CtrTicksToMicroseconds`, `SystemTimeMicroseconds`) e o
  teste; a costura TitleSession dele não existe aqui (saem `triaevum_title_session.h` e
  `titles/mm3d/adapter/mm3d_title_session.cpp`). Hoje nada consome o relógio.

## Alternativas rejeitadas

- Ficar com a mídia ARMv6 do upstream ou ter as duas: duplicaria a lowering; a nossa já tinha 66 codificações
  conferidas contra o ARM ARM e passa os vetores deles.
- Usar o inventário revisado do upstream no MM3D já agora: a descoberta própria bastou para o generate; fica
  para quando a tradução Thumb (thumb_ranges) ou a cobertura pedirem.
- `-X theirs` em qualquer conflito: na medição anterior quebrava 20 de 24 testes de `test_whole_aot_program`.

## Em aberto

- Trazer o 65209ead (QueryMemory e o resto do kernel/APT que o boot do MM3D usa) e repetir o boot probe; o
  `e2af9560` já está aqui, então o próximo erro depois do QueryMemory deve ser outro do 65209ead ou além.
- Boot probe do MK7 e do SM3DL não foi repetido depois da leva 2 (só os testes de host). As mudanças que tocam
  esses títulos são aditivas (comandos novos de ndm/dsp/apt, Yield do SleepThread(0) — nenhum dos dois títulos
  foi medido com sleep zero), mas falta a rodada.
- O filtro de programas de partida só para o OoT3D (83 s de espera no MM3D segundo o upstream) vira campo do
  perfil de título quando o MM3D tiver `CtrTitleKind` próprio.
- A tradução Thumb (85503360) não é usada pelo nosso discover: sem `thumb_ranges` o Thumb do MM3D roda no
  interpretador. Passar o `titles/mm3d/a32/thumb_ranges.csv` (ou descobrir os intervalos) fica para depois do boot.
- As estatísticas das lowerings Thumb/BLX do upstream usam `++context.Stats...` direto, não o `OOT3D_AOT_STAT`
  da nossa estatística enxuta: só custo no MM3D, não correção.
- `build_title_boot_probe.sh` sai com 127 numa máquina sem `sensors` (o `temp()` com `set -e` e `pipefail`);
  no Ryzen usei um `sensors` vazio no PATH. Não corrigi o script.
- Os dois testes do gerador que falham por ambiente (`pytest` ausente, módulo `resolve_whole_aot_minidump`
  ausente) continuam como no deko3d.
