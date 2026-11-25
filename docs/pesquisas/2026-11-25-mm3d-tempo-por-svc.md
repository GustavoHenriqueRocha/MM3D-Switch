# Tempo de host por SVC no MM3D (25/11)

## Pergunta
O perfil do guest (2026-11-25-mm3d-perfil-guest.md) mostrou o SendSyncRequest a 17,8 µs por chamada, ~70 por
quadro medido. Qual serviço/comando é, e quanto é trabalho do HLE no host?

## Fontes
- Contador novo b1fdaefd (`config/svc_profile` → `logs/svc_profile.txt`, teste `TestSvcTimeProfile`).
  NRO bf298887 = e15e4d9e + o contador (mesmos shards, mesmo PGO).
- Tour do lab 183/183 acks, `~/oot3d-work/bench/mm3d-svcprof-tour/` (svc_profile.txt de 21600 quadros, perf.txt
  sessão 29: 29,4 fps, guest 25,52 ms, pica_submit 6,53 ms, present 6,55 ms, CPU 1785/GPU 922/mem 1600).

## Conclusão
| ms/quadro | µs/chamada | chamadas/quadro | chave |
|---|---|---|---|
| 7,012 | 201,7 | 34,8 | SendSyncRequest gsp::Gpu TriggerCmdReqQueue |
| 0,297 | 1809,9 | 0,2 | SendSyncRequest file:romfs Read |
| 0,165 | 10,1 | 16,4 | WaitSynchronization1 |
| 0,086 | 8,3 | 10,4 | ArbitrateAddress |
| 0,041 | 15,1 | 2,7 | gsp::Gpu FlushDataCache |

- Total dos SVCs: 166,9 s em 21600 quadros = 7,7 ms/quadro; 91% é o TriggerCmdReqQueue (fila de comandos do GSP:
  lista PICA, MemoryFill, DMA, DisplayTransfer, TextureCopy).
- Os outros serviços somam menos de 0,7 ms/quadro: espera e sincronização não são o problema no host.
- O mesmo padrão do SM3DL (2026-11-06-sm3dl-velocidade-w11.md): lá 28,8 de 37,9 s eram TriggerCmdReqQueue,
  com MemoryFill na CPU a 7 ms cada.

## Em aberto
- Quanto dos 7,0 ms já aparece como `pica_submit` (6,53 ms) no perf.txt: não confirmado.
- Divisão por comando GSP dentro do TriggerCmdReqQueue (lista PICA × fill × DMA × DisplayTransfer × TextureCopy):
  no SM3DL foi instrumentação temporária não commitada; aqui vale tornar permanente na mesma chave do svc_profile.
