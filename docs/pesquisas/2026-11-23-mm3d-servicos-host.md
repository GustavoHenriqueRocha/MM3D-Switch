# MM3D: serviços do host CTR trazidos do upstream (branch mm3d-servicos)

Data: 2026-11-23 · Título(s): MM3D (alvo), genérico; OoT3D só em 034405bd e c2324b12 ·
Branch `mm3d-servicos` (worktree `.claude/worktrees/mm3d-servicos`), base `mm3d` `16c9df4c`.

## Pergunta

Quais commits de serviço do host 3DS do upstream (coccofresco/TriAevum) o boot do MM3D vai pedir, e como
eles ficam na nossa linha sem mudar o OoT3D por acidente. A ideia é trazê-los antes do boot probe chegar
neles. Ordem pedida pelo coordenador: 416e86eb, c98e981c, 82bf5a2f, 109bc32f, 2734bbac, 034405bd,
657e3d0f, e63f6fcb, c2324b12.

## Fontes

- `git cherry-pick -x <sha>` sobre `mm3d`; cada mensagem traz a resolução dos conflitos.
- Azahar em `~/oot3d-work/ref/azahar`: `src/core/hle/service/apt/applet_manager.{h,cpp}` (ids e titles dos
  applets), `src/core/hle/applets/swkbd.cpp` (teclado), `src/core/hle/kernel/shared_memory.cpp:114-145`
  (permissões do MapMemoryBlock).
- Testes de host: Debug, alvos `oot3d_native_a32_ctr_host_tests`, `oot3d_native_a32_ctr_fs_tests` e
  `oot3d_native_a32_process_tests`. Os três primeiros commits foram testados no notebook (`-j 1`), o resto
  no WSL do Ryzen (`/root/agentes/servicos/{src,build}`, `-j 2`). Guardas `tests/switch/test_bug_guards.py`:
  240/240.

## Conclusão

| upstream | nosso | como ficou |
|---|---|---|
| 416e86eb OpenLinkFile, File Set/GetPriority | b2e672df | entrou no nosso HandleRomFsRequest; `file_priority` só no savestate quando não é 0 |
| c98e981c ir:USER, CreateMemoryBlock, prazos, evento | 49d48e8c | entram o ir:USER e a devolução do evento no CloseHandle; ficam o nosso prazo (KernelWaitTimeouts) e o nosso CreateMemoryBlock |
| 82bf5a2f nunca estacionar thread | (já no ancestral) | `git merge-base --is-ancestor 82bf5a2f mm3d` é verdadeiro |
| 109bc32f Circle Pad Pro, ptm:u | 03c82594 | entra; a chave `ir` só vai no savestate quando há sessão IR; os testes de serviço stub trocam ptm:u por mic:u |
| 2734bbac teclado de software | 43d2b82c | reescrito no nosso módulo de applet; ids do Azahar (teclado 0x201/0x401, Mii 0x202/0x402) |
| 034405bd saída de uma thread | 49eddfa2 | entra igual; o teste novo falha sem a correção |
| 657e3d0f DSP Flush/InvalidateDataCache | (já em 9d7a7ff0) | veio com o e2af9560 da leva 2, com teste |
| e63f6fcb RTC na shared page | (já em 51074da6) | é o port do nosso 51074da6; `_time.cpp` igual, mais o relógio em µs do 419bff1a |
| c2324b12 linha de falha com registradores | 03bde086 | entra; fica o nosso laço com tempo por thread |

- Os testes de host passaram nos 6 commits novos, cada um no topo da branch.
- Muda o OoT3D de propósito: 034405bd (a visão da Pedra Sheikah deixa de fechar o jogo) e c2324b12 (mais
  texto na linha de falha). Os outros são serviços que o OoT3D não abre. Também não mudam as chaves do
  savestate dele.
- Um erro nosso corrigido no caminho: o módulo de applet tratava 0x401 como seletor de Mii. Pelo Azahar,
  0x401 é o teclado (SoftwareKeyboard2) e 0x402 o seletor (Ed2). O SM3DL usa 0x402, que não muda.

## Decisões

- MapMemoryBlock do bloco de applet: fica a nossa regra. As permissões dos outros têm de cobrir o RW do
  bloco, como no `SharedMemory::Map` do Azahar. O upstream aceita qualquer valor de 0 a 7, e o teste dele
  mapeia com others = R. No nosso, o teste usa RW.
- Teclado: o Request do bloco de captura exige os 0x20 bytes do CaptureBufferInfo, como o Azahar faz.
  O teste do upstream mandava 4 bytes.
- Testes do upstream que não entraram: TestGetThreadId (espera id 1, o nosso dá 0x100 + id) e a parte de
  prazo finito do TestWaitSynchronization1 (do 65209ead, que já tinha ficado de fora). As duas coisas são
  cobertas por TestThreadQueries, TestGuestMutexSemaphoreAndTimeouts e TestOot3dProfileWaitsStayInfinite.

## Alternativas rejeitadas

- Trazer o APT de applet do upstream (HandleAptLibraryAppletRequest, QueueAptParameter): ficariam dois
  mecanismos de parâmetro APT e dois slots de applet ao lado do nosso módulo do SM3DL.
- Trocar o nosso prazo do WaitSynchronization pelo do upstream (SleepWaiter com flag): duplicaria o
  mecanismo e mudaria a chave do savestate do OoT3D.

## Em aberto

- A janela (`window_frame.cpp`, `window_setup.cpp`) e o módulo (`oot3d_game_module_runtime.cpp`) mudam em
  109bc32f e 2734bbac. Eles não entram na configuração de host sem AOT, então só compilam no build do
  boot probe ou no do Switch.
- O teclado não trata o callback (`filter_flags` Callback, sinal Message), nem o upstream. Se um título
  usar o callback, o applet fecha sem chamá-lo.
- O `oot3d_native_a32_ctr_host_applet.cpp` cresceu com o teclado. Separar seletor e teclado em funções
  próprias fica como proposta.
