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

### Prova da hipótese e a descoberta que segue o Thumb (leva 4)

- Prova barata: o decodificador Thumb (`whole_aot_thumb.discover`) roda sobre os `thumb_ranges.csv` do upstream
  e acha 10 482 instruções, 292 entradas Thumb e 46 alvos ARM de BLX imm. Das 1135 entradas ARM que faltavam,
  **só 30 são alvo de BLX vindo do Thumb**, 0x103E08 entre elas. Nenhuma vem de literal do Thumb. A hipótese
  vale para essas 30, não para as 1135.
- As outras 1105, comparadas com os blocos do nosso programa:
  - 349 já são início de bloco nosso (o upstream as lista como função, nós como bloco interno);
  - 548 caem no meio de um bloco nosso;
  - 208 estão fora de qualquer bloco. Dessas, 193 não aparecem em nenhum outro arquivo de `titles/mm3d/a32`
    e só 3 têm uma palavra igual ao endereço no code.bin. Algumas nem são código (0x1082E0 = 0x007C16E0),
    outras são prólogos sem referência (0x115E1C `push {r4, lr}`). As outras 11 estão em
    `audited_dispatch_entries.csv`.
- O upstream não tem descoberta própria (não existe `discover_functions.py`/`ctr_convert.py` nele): não havia
  o que trazer por cherry-pick.
- `25cea7c9`: `discover_functions.py` passa a seguir o Thumb sem precisar dos `thumb_ranges`. As entradas Thumb
  são os alvos `thumb_call` e os ponteiros `address|1` no .text/.ro/.data que caem em bytes sem dono ARM. O
  `whole_aot_thumb.walk` as decodifica só sobre esses bytes; os alvos ARM dos BLX imm viram `seed_roots`, e as
  passadas se repetem até não sair alvo novo. O Thumb segue no interpretador. Dois testes sintéticos
  falhavam antes da mudança: BLX de dentro do Thumb e ponteiro Thumb no .ro.
- MM3D com a descoberta nova: 20 841 funções (eram 20 813), 1 243 767 instruções, 0 blocos sem dono, 488 s.
  Cobertura das 1135: 33 viram entrada (26 das 30 do Thumb), 350 início de bloco, 548 meio de bloco, 204 fora.
  Faltam 4 das 30 do Thumb (0x15AF6C, 0x301EEC, 0x61B9A0 e 0x61B9A8): o código Thumb que as chama só é
  alcançado a partir do início de um intervalo ou de uma função listada no `thumb_ranges.csv` do upstream.
  Nenhum código ARM ou Thumb que achamos chega a elas, e nenhum ponteiro aponta para elas.
- generate: 20 838 funções, 1 655 939 instruções, 256 shards, 802 s com o discover.
- OoT3D: o build de produto não usa `discover_functions.py` (só o `ctr_convert`, o `casar_funcoes` e uma sonda
  de decomp o importam), e `whole_aot_program.py`/`whole_aot_cpp.py` não mudaram. Os shards do OoT3D ficam os
  mesmos do critério (b).

- Boot com `25cea7c9` (md5 `624b69425a7225dedf98aef24c69f949`, 163 s de build incremental): passou de 0x103E08 e
  parou em **MissingBlock em 0x61A9B0**, com os mesmos 12 SVCs. LR = 0x1009F3 (Thumb), r0 = 0x61A9B0,
  r4 = 0x64AAE8, r5 = 0x64AD28: é o laço Thumb que percorre os construtores estáticos.
- A tabela 0x64AAE8–0x64AD28 tem 144 palavras **autorrelativas**: entrada = slot + palavra (0x64AAE8 +
  0xFFFCFEC8 = 0x61A9B0). Nenhum ponteiro absoluto aponta para esses construtores. O fim 0x64AD28 é literal no
  .text (0x1042C0/0x1042C4), o começo não é. A pesquisa externa (`2026-11-23-mm3d-pesquisa-externa.md`, linha
  "Construtores estáticos") já registrava a tabela.
- `9d5bd4da`: a descoberta lê, em volta de cada literal do .text que nomeia um endereço do .ro/.data, a
  sequência de palavras slot + palavra que cai no .text (ARM alinhado a 4, ou Thumb ímpar), para trás e para
  frente. Com 4 entradas ou mais a sequência vira tabela. No MM3D só passa a dos construtores (144 alvos: 141
  ARM, 3 Thumb); as outras 41 sequências junto de um literal têm de 1 a 3 palavras. Três testes sintéticos:
  tabela delimitada vira código (falhava antes), sequência curta não vira (falhava sem o mínimo), palavras sem
  literal não viram.
- Armadilha de ambiente: dois `sed` no mesmo segundo deixaram o `__pycache__` do `discover_functions` velho
  (mesmo mtime e tamanho) e o teste rodou com a constante anterior. Apagar o `.pyc` resolveu.
- MM3D com as duas mudanças: discover com 20 999 funções e 1 246 472 instruções, 0 blocos sem dono; generate
  com 20 996 funções, 1 658 684 instruções e 256 shards; 1172 s no total.

### Leva 6: primeiro quadro

- Boot com `9d5bd4da` (md5 `e89814262cde0de2a9b05d1d5c74287e`, 428 s): sem MissingBlock. O probe roda 600 VBlanks,
  1390 SVCs, 5 threads, faz GSP AcquireRight/RegisterInterruptRelayQueue e 3 TriggerCmdReqQueue, mas termina com
  0 quadros. A thread 0 liga acelerômetro e giroscópio (hid:USER EnableGyroscopeLow) e espera o evento
  `hid_gyroscope` sem prazo (WaitSynchronization1, pc 0x10570C).
- Causa: a janela chama `AdvanceHidToCurrentTick` a cada quadro (`oot3d_native_a32_window_frame.cpp:2469`); o boot
  probe nunca chamava, nem no upstream. `2ce3ebdc`: o probe avança o HID com a entrada neutra antes de cada VBlank.
  A guarda nova em `test_bug_guards.py` falhava antes (241/241 agora).
- **Primeiro quadro** (`2ce3ebdc`, md5 `9bd4ec870dc98f3e0d629fc4deb71428`):
  - fronteiras de quadro (gsp_present): **294 em 600 VBlanks**, a primeira no VBlank 6, com intervalo de 2
    VBlanks em 291 delas (30 quadros/s);
  - commits do GSP: topo 294 e baixo 294, pela memória compartilhada (588); SetBufferSwap 0;
  - 22 105 draws, 2050 conclusões de GPU e 7 739 434 escritas de registrador da PICA;
  - 61 511 SVCs, 10 threads (8 esperando, 2 encerradas); nenhuma falta.
  - Os 7 testes de host saíram com 0 nessa rodada.
- `6dd980bf` (pedido do coordenador): `--seed-functions` no discover e no `ctr_convert` semeia com uma seleção
  revisada (a do upstream no MM3D). Teste sintético: falhava antes, passa agora. A regeração com a semente foi
  interrompida quando o primeiro quadro saiu, então o número de entradas que só ela traz ainda não foi medido.
- O interpretador A32 como reserva para MissingBlock não é barato: `a32_thumb.cpp` interpreta só Thumb, e o A32 em
  tempo de execução só roda blocos do registro (`PackedOp` decodificado na geração, em Python). Não foi feito.

### Leva 7: janela headless no Ryzen e a semente completa

- A janela roda no WSL do Ryzen sem monitor: `xvfb-run` (Xvfb já instalado), `SDL_VIDEODRIVER=x11`, sem
  `WAYLAND_DISPLAY`, e Vulkan por software (lavapipe, `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json`).
  O WSLg derrubava a janela antes (`2026-11-10-mk7-zero-draws.md`). `build_title_window.sh --run` grava os PNGs
  (`--shot-start/--shot-interval`). O build do alvo `oot3d_native_game` reaproveita os objetos dos shards
  (672 s com -j2). O boot probe não serve para PNG: ele só conclui o trabalho da GPU, não desenha.
- Primeira rodada (`2ce3ebdc`, shards de `9d5bd4da`): 660 quadros em 87 s, 6 PNGs. O de 660 mostra a abertura
  (Vendedor de Máscaras com a Majora's Mask, tela de baixo com "Return to HOME Menu"). Depois o jogo chamou
  `file:romfs` 0x080C (OpenLinkFile, sem serviço), recebeu erro e abriu `err:f` (ConnectToPort sem serviço): falha.
- Do agente "serviços" vieram por cherry-pick 416e86eb (OpenLinkFile, Set/GetPriority), c98e981c (ir:USER,
  CreateMemoryBlock, esperas com prazo) e 109bc32f (Circle Pad Pro, ptm:u): `9d0c19d1`, `cb944faf`, `d1e0470a`.
- `prove_whole_aot_coverage.py --check completeness` no programa de `9d5bd4da` (8 s):
  - 23 640 bytes residuais em 359 trechos, 12 132 deles dentro dos `thumb_ranges` (o Thumb não é traduzido);
  - os 145 trechos fora do Thumb (5698 bytes) são quase todos bordas dos intervalos Thumb;
  - a alcançabilidade falha em 193 `thumb_call`, o esperado com o Thumb interpretado.

  A ferramenta supõe Thumb traduzido; para nós ela não lista código ARM faltante de forma direta.
- `fbeb35bb`: a semente lê todos os fatos revisados do upstream (seleção, `audited_dispatch_entries.csv`,
  `guest_patch_supplemental.csv`, `inline_argument_calls.json`). `--inline-argument-calls` passa o fato do helper
  0x1D8764 (comparação de float do RVCT), que lê uma palavra de flags depois de cada BL. Sem esse fato, a palavra
  virava instrução e a volta da chamada caía nela: era um erro de execução no MM3D, não só de cobertura.
- `95a8d737`: semeada, a descoberta caiu de 20 999 para 18 437 funções, com 3507 entradas `address_taken` a
  menos. A busca de ponteiros do fluxo só registra raízes que ampliam o alcance, e a semente chegava antes a
  esses endereços. Agora, quando há semente, a descoberta sem semente roda primeiro e as entradas dela entram
  na semente. O teste sintético falhava antes.

### Leva 8: serviços, shards estáveis, fronteiras dos sítios de patch e a semente medida

- Da mm3d-servicos vieram, por cherry-pick, 43d2b82c (teclado do sistema para nomear arquivo), 49eddfa2 (=034405bd:
  saída de uma thread não encerra o jogo, muda o OoT3D de propósito), 03bde086 (linha de falha com registradores)
  e c6d96888 (pesquisa). Dois testes de guarda novos: `ResolveStoppedThreadRunKind` nos dois pontos do `Run()`, e
  os ids de applet 0x201/0x401 e 0x202/0x402. A rodada de testes de host no Ryzen com `ed8613dc` deu os 7 testes ok.
  Os arquivos da janela que só compilam no build do probe ainda não foram verificados naquela rodada: o build da
  janela abortou, ver o item seguinte.
- O build da janela abortava em 9 s com `ninja 1.13.2: build.cc:435 RefreshDyndepDependents: Assertion
  'edge && !edge->outputs_ready()'`. O ShaderMake do NRI reescreve e o `.dd` (dyndep de módulos C++) é refeito no
  meio do build. Contorno no script do Ryzen: refazer os 4 `CXX.dd` sozinhos e chamar o ninja de novo. O primeiro
  build tinha passado porque a árvore era nova.
- O merge da mm3d-shard (`fdfc24d0`) foi feito antes da regeração. O `whole_aot_cpp_manifest.json` fica em `cpp/`
  e vai junto ao Ryzen.
- `--supplemental-entries` (`bbed0722`, `dc50b5ac`): o ctr_convert repassa à descoberta os PCs de
  `guest_patch_supplemental.csv` (736: as 571 fronteiras dos sítios de patch, mais os alvos da cola). A descoberta
  os torna raízes, como o inventário do upstream, e início de bloco obrigatório. PC sobre literal é recusado.
  Sem a raiz, 11 sítios não eram alcançados na passada sem semente (0x112D44, 0x14C218, 0x1D87D8..E4, 0x5B39B0,
  0x5FEBBC, 0x61CE7C...). Resultado: 736 de 736 são início de bloco.
- Semente completa (seleção upstream + dispatch auditado + sítios de patch + inline) com fatos inline e fronteiras:
  - sem semente: 20 999 funções e 1 246 475 instruções;
  - com semente: 21 944 funções e 1 247 468 instruções;
  - 945 funções entram só pela semente. 351 delas já eram bloco interno sem semente; o resto traz 993 instruções
    de código novo. Nenhuma função sem semente se perdeu (antes de `95a8d737` eram 3507);
  - das 18 751 entradas da seleção upstream, 317 não viraram função: Thumb, literal ou fora do `.text`.

  Comando da contagem: `discover_functions.py` sem `--seed-functions` contra o programa da regeração.

### Leva 9: tela-título, arquivo novo e o jogo (janela headless, roteiro de botões)

- Rodada `dc50b5ac` com os shards da leva 8 (md5 do `oot3d_native_game` 6cc997e05d30ae6c84dca45eaeab1f9b), no Ryzen
  com Xvfb + lavapipe e o roteiro `input_timelines/mm3d_title_to_new_file.json`:
  - 900 s, 11 580 quadros, rc=0, nenhum pedido sem serviço e nenhuma falha;
  - nos PNGs aparecem a tela de arquivos ("Select File", 660), o texto de abertura do jogo novo ("In the land of
    Hyrule...", 1140–1860), a cena da Floresta Perdida (Link, Epona, Tatl/Tael, Skull Kid, 2100–3800) e o diálogo
    do Skull Kid ("Hee, hee. You two fairies did great!", de 4020 em diante). O diálogo para ali porque o roteiro
    só aperta A até o quadro 4100;
  - PNGs e a folha de contato estão em `~/oot3d-work/conv/mm3d/shots-jogo-ingles/` (fora do repo).
  Os 7 testes de host passaram com esse fonte.
- Duas armadilhas do build no Ryzen:
  - `rsync -a` preserva o mtime do notebook. Os shards novos ficavam mais velhos que os `.o` do Ryzen, o ninja
    não os recompilava e o link falhava com `undefined reference Execute_pc_relative_...`. Correção: `touch` em
    `cpp/*` depois de cada envio de shards novos.
  - O ninja 1.13.2 aborta em `RefreshDyndepDependents`. O `NRI_Shaders` é um alvo que roda sempre e refaz o `.dd`
    de módulos do NRI com os `.o` já prontos. Apagar só o `.dd` não basta; apagando os `.o` do NRI, o build passa
    (o NRI recompila, poucos minutos).
- Idioma: um título que não é o OoT3D só tinha o inglês. `06b5acd7` (`CtrSystemLanguages`) dá os idiomas do CFG com
  o inglês como padrão, e o `game_language.json` com `"selected": "es"` escolhe o espanhol, onde está o PT-BR do
  MM3D (`romfs-ptbr.bin`).
- A mm3d-switch entrou por merge (`7e901c66`): scripts `build-mm3d.sh`/`stage-mm3d.sh` e perfil de título. O
  c68d5732 entrou por cherry-pick só com o cabeçalho e o teste (`e83c2d65`, scratch por warp de 10 KiB para as 4
  bases do pack previsto).
- Rodada em espanhol com a `romfs-ptbr.bin` (`e83c2d65`, md5 6dcade86c4b141181247c48dc370229a, mesmo roteiro, 900 s,
  rc=0, sem falha), com `game_language.json` `"selected": "es"`. Nos PNGs:
  - logo com "© 2000 - 2015 Nintendo / Codeveloped by GREZZO" (540) e a tela de baixo com "APERTE START";
  - "Escolher arquivo", com o arquivo "Link" criado pelo teclado do sistema (780). O título aparece cortado,
    "Escolher arquivc": a textura do cabeçalho PT-BR precisa de conferência;
  - abertura em PT-BR ("Na terra de Hyrule, ecoa uma lenda...", 1020–1740);
  - Skull Kid: "Hi, hi. Vocês, fadas, mandaram bem!" (de 4140 em diante).

  PNGs em `~/oot3d-work/conv/mm3d/shots-jogo-ptbr/`. A primeira rodada (`06b5acd7` já no fonte) ainda gravou
  `selected: en`: o `rsync -a` levou o fonte com o mtime do notebook, mais velho que o `.o`, e o binário não mudou.
  O envio agora é `rsync -rlpc` (sem `-t`): conteúdo novo, mtime novo.
- NRO: `build-mm3d.sh --dry-run` conta 0 etapas porque todo `ninja -n` refaz o CMake (glob) e para ali. O build
  real roda no Ryzen (`/root/agentes/conv/build-switch-mm3d`, -j2, deps do `/root/agentes/deko3d/build/_deps`).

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

- Medir a semente do upstream (`--seed-functions titles/mm3d/a32/whole_aot_functions.json`): quantas entram
  só por ela e quantas não fecham CFG.
- Shard estável por endereço: um agente faz na branch `mm3d-shard`; depois é fazer o merge aqui e ligar para o MM3D.
- O probe avança o HID com entrada neutra; os probes de MK7, SM3DL e OoT3D com essa mudança ainda não rodaram.
- As 4 entradas ARM do Thumb que ainda faltam (0x15AF6C, 0x301EEC, 0x61B9A0, 0x61B9A8) e as 11 entradas de
  despacho auditadas pelo upstream que caem fora dos nossos blocos.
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
