# Substituições nativas do MM3D (guest_overrides) para o pacote LTO + PGO

Data: 02/12/2026. Branch `mm3d-natives` (base `mm3d-fastmem` dc0c3d02).

## Pergunta
Quais rotinas quentes do guest do MM3D dá para trocar por versão nativa, com a prova de equivalência
que o OoT3D já usa, antes da coleta nova de PGO? A pesquisa de 01/12
(`2026-12-01-mm3d-30fps-sem-overclock.md`, item 6) apontou memcpy, Mtx3x4_Multiply, cópias de matriz e o
free do alocador como ~6,6% bruto do perfil.

## O que já existia (procurado antes)
- 24 substituições do OoT3D (`guest_overrides.json`, `oot3d_native_guest_overrides.cpp`), ligadas no C++ por
  `apply_guest_overrides.py` e provadas por `run_guest_override_equivalence.py`. O MM3D não tinha nenhuma, e o
  perfil de título dele (herdado do genérico) desligava as substituições em tempo de execução
  (`ctr_title_profile.h`, `GuestOverrides = false`; `oot3d_native_a32_window_setup.cpp:594`).
- Núcleo exato da Mtx3x4 (`oot3d_native_mtx3x4_kernel.h`, `Mtx3x4MultiplyFast`), usado no OoT3D pela chamada
  externa manual `ExecuteMtx3x4Multiply`, que no MM3D fica desligada (`ManualCompiledFunctions = false`).
- Casamento OoT3D → MM3D (`2026-11-23-mm3d-mapa-especifico.md`): Mtx3x4_Multiply 0x0036C174 → 0x0021B640,
  Runtime_Memcpy 0x00371738 → 0x001F26D8.
- O upstream (coccofresco, `titles/mm3d/a32/whole_aot_inventory.csv`) só tem nomes automáticos
  (`mm3d_fun_*`): nenhum nome para essas funções.

## Fontes que reproduzem
- Perfil: `~/oot3d-work/bench/mm3d-perfil-tour/guest_profile.txt` e `resumo.md` (tour de 25/11, 4726
  quadros medidos, sobrecarga do perfil descontada no resumo).
- Desmontagem: code.bin do MM3D (`~/oot3d-work/conv/mm3d/extract/code.bin`) num ELF com
  `llvm-objcopy -I binary` e `llvm-objdump --triple=armv6k --mattr=+vfp2 --adjust-vma=0x100000`; o mesmo com o
  `code-eur-canonical.bin` do OoT3D para comparar instrução por instrução.
- C++ traduzido: `/root/agentes/conv/mm3d/cpp` no Ryzen (manifesto md5 fc053e95, igual ao do notebook).

## Funções escolhidas e como foram confirmadas

| entrada MM3D | rotina | perfil (ms/quadro bruto) | confirmação |
|---|---|---|---|
| 0x0021B640 | Mtx3x4_Multiply (1 bloco, 36 VMUL/VMLA) | 0,614 (1445790 entradas, 2,0 µs cada) | desmontagem: as 57 instruções iguais às de 0x0036C174 do OoT3D (diff vazio) |
| 0x001F26D8 | Runtime_Memcpy | 0,665 | desmontagem: igual a 0x00371738 fora os alvos de desvio |
| 0x001FE8A0 | Mtx3x4_CopyIfDistinct (`cmp r1, r0; bxeq lr; vldmia/vstmia` de 48 bytes) | 0,353 | desmontagem: mesma sequência de 0x00372224 do OoT3D |
| 0x0012DDC0 (em 0x0012DD70) | Heap_Free: percurso da lista livre ordenada | 0,855 (a função inteira, 12 blocos) | desmontagem: tira o bloco da lista de usados, anda a lista livre ordenada por endereço (`[nó + 0xC]` = próximo), junta com os vizinhos e insere |

Implementação (`oot3d_native_guest_overrides.cpp`):
- Memcpy: o corpo do OoT3D virou `RuntimeMemcpy(índice, entrada, ...)`, chamado pelas duas entradas (o único PC
  que o corpo usava era o intervalo do gancho, entrada até entrada + 0x70).
- Mtx3x4: o vpush/vpop de d8-d10, as leituras depois do vpush e as escritas depois do vpop, como a tradução;
  a conta é `Mtx3x4MultiplyFast`, que carrega o FPCR do guest sozinho (o MM3D roda sem o
  `Oot3dGuestFpScope`, que só o C++ com `--native-vfp-aarch64` abre).
- Heap_Free: substituição de bloco no topo do laço (retoma em 0x0012DDDC ou 0x0012DE10), só leituras, com o
  limite de blocos reproduzido como na 0x003563E0 do OoT3D.
- Manifesto próprio `guest_overrides_mm3d.json` (prólogos `inline`); o perfil do MM3D passa a ligar as
  substituições (`Mm3dTitleProfile`, `GuestOverrides = true`). O genérico segue desligado.

## Testes
- `run_guest_override_equivalence.py --title mm3d` (novo: layout das seções do ExHeader do MM3D por `-D`,
  manifesto do MM3D e, no AArch64, sem o escopo FP do guest, como o C++ do MM3D). Cenários novos para as 4
  entradas em `guest_override_equivalence.cpp`.
- x86, 200000 tentativas por função: as 4 OK (zero diferenças em registradores, flags, VFP, FPSCR, fluxo,
  orçamento, ganchos, memória e gerações de página).
- qemu-aarch64 (devkitA64 com as flags dos shards do Switch, núcleo nativo da Mtx3x4 com FZ, sem escopo FP),
  100000 tentativas por função: as 4 OK.
- OoT3D depois da refatoração do memcpy (`--title oot3d`, só 0x00371738, C++ `~/oot3d-work/gen/cpp-opt`
  shard 028, code-eur-canonical.bin): 200000 tentativas OK.
- Mutações, uma por substituição, todas pegas: Mtx3x4 `r2 + 16` (registradores) e flags sem UFC (fpscr);
  memcpy sem `NoteWrite` (geração da página); cópia `r2 = r0` (registradores); Heap_Free com a máscara de flags
  `0x4` no lugar de `0x6` (registradores).
- Teste do perfil de título (`ctr_title_profile_tests.cpp`): exige `GuestOverrides` no MM3D; visto falhar antes
  da correção. Guarda nova em `test_bug_guards.py` (vista falhar sem a linha do perfil): 351/351.
- `tests/switch/run.sh` no Ryzen (build de host novo `/root/agentes/conv/build-host-mm3d-natives`, `-j 1`):
  54 ok, 1 pulado (`oot3d_native_audio_tests`, sem romfs). As 2 falhas da rodada eram de ambiente e
  passaram refeitas: guardas (a cópia do Ryzen tinha a guarda antes do último ajuste; 351/351 depois do
  sync) e a mixagem DSP AArch64 (o `HOST_DEPS` padrão não existe no root do WSL; com
  `NLOHMANN_JSON_INCLUDE=/root/agentes/conv/host-src/host-deps/include`: PASS).
- C++ do MM3D com os prólogos: `/root/agentes/conv/mm3d-natives/cpp` (cópia de `/root/agentes/conv/mm3d/cpp`,
  manifesto md5 fc053e95, + `apply_guest_overrides.py --manifest guest_overrides_mm3d.json`). Só 4 shards
  mudam (057, 093, 106, 107), cada um com um prólogo em linha (`Override_001FE8A0`, `_001F26D8`, `_0012DDC0`,
  `_0021B640`) e o mesmo número de linhas; os outros 252 são idênticos.
- Correção de passagem necessária para rodar o teste: o script não tinha o include
  `runtime/three_ds_recomp/include` (o `fast/switch_sd_root.h` entrou na janela fastmem depois), e não
  compilava na base.

## Alternativas rejeitadas
- Mtx3x3_Multiply 0x0061C230 (par "frouxo" do casamento): no MM3D a chamada usa passo 16 (`mov r3, #16`) e cai no
  caminho genérico, não no de 0x002DCEF4 do OoT3D; seria outra substituição, 0,199 ms/quadro bruto. Fica para
  depois.
- FUN_003094cc → 0x001C24F0: a desmontagem difere (offset 68 → 36, um VADD a menos): não é a mesma função.
- PicaCommandWriter_UploadVertexFloatUniforms → 0x00141A34 e MeshCommandPacket_Submit → 0x00140E10: pares por
  semelhança, 104 e 48 linhas de diferença na desmontagem; reescrever do zero, fora deste lote.
- As funções do topo do perfil bruto com 10-20 µs por entrada (0x00164F24, 0x0012A11C, 0x001D08F0,
  0x001262D4) são SVC de espera (0x32 SendSyncRequest, 0x22/0x24 WaitSynchronization): tempo de espera, não CPU.
- Ligar as substituições do OoT3D no MM3D: são PCs do OoT3D (cairiam no meio de funções quaisquer).

## Em aberto
- Ganho no console: só medido pelo tour depois do build (vai junto com LTO e as flags de inline, numa coleta de
  PGO só). Estimativa da fonte: a Mtx3x4 nativa tem ~4,7x menos instruções que a tradução (SWITCH_PORT.md,
  OoT3D); a Mtx3x4 custa ~0,61 ms/quadro no perfil de 25/11.
- O memcpy e o Heap_Free recusam quando o perfil guest observa os PCs deles (`Hooked`), como no OoT3D.
