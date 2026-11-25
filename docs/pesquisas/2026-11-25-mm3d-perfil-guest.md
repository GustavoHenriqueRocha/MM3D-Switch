# Perfil por função do guest do MM3D no console (25/11)

## Pergunta
Onde vai o tempo do guest do MM3D (27,2 ms/quadro na 3ed1389c), para escolher substituições nativas?

## Fontes
- NRO e15e4d9e = 3ed1389c + perfilador com a faixa de texto do manifesto (675b5969) + lab (db4ed3ee); mesmo C++
  e mesmo perfil PGO (ccache 100%). `config/guest_profile`: sample_every=4, dump_frames=900; mapa de 21944
  funções (`summarize_guest_profile.py --export-function-map`).
- Tour do lab 180/183 acks (faltaram os 3 últimos), `~/oot3d-work/bench/mm3d-perfil-tour/guest_profile.txt`:
  4726 quadros medidos, 957 408 036 entradas de bloco, 40,66 ms/quadro atribuídos (com a sobrecarga do perfil),
  51,9 s descartados como "guest fora: SVC/host".
- `summarize_guest_profile.py --switch-profile ... --top 30 --markdown` (sobrecarga estimada 80 ns/entrada)
  → `resumo.md` na mesma pasta. Desmontagem com capstone sobre `extract/code.bin`.

## Conclusão
- Perfil plano: a função mais cara tem 3,4% do tempo bruto. Não há um laço dominante como o áudio do OoT3D.
- As que mais pesam por chamada são SVCs, não cálculo:
  - 0x00164F24 (10 instr): `svc 0x32` SendSyncRequest (IPC a serviço). 331 182 entradas, 17,8 µs por entrada,
    1,245 ms/quadro bruto (~70 chamadas por quadro medido).
  - 0x0012A11C (6 instr): `svc 0x22` ArbitrateAddress, 16,8 µs por entrada, 0,374 ms/quadro.
  - 0x001D08F0: `svc 0x24` WaitSynchronization1 + `svc 0x19` ClearEvent, 13,8 µs por entrada, 0,553 ms/quadro.
  Parte disso pode ser espera por outra thread (não CPU): é o aviso do Dusk ("confira a espera antes de otimizar").
- Candidatas a substituição nativa (folhas com VFP):
  - 0x0021B640: 57 instr, 36 VFP, 1 445 790 entradas a 2,0 µs (0,614 ms/quadro bruto).
  - 0x001FE8A0: cópia de 12 floats (2× vldmia/vstmia de 6), 6 416 054 entradas a 260 ns (0,353 ms/quadro bruto).
  - 0x00224540 (15 instr, 9 VFP) e 0x0012E2B0 (108 instr, 32 VFP).

## Em aberto
- Qual serviço recebe os ~70 SendSyncRequest por quadro e quanto deles é HLE no host (um contador por
  serviço/comando no IPC resolve, sem invalidar o PGO).
- Quanto dos 17,8 µs do SVC 0x32 é espera e quanto é trabalho do HLE.
- O perfil é do tour inteiro; as áreas da costa não foram isoladas.
