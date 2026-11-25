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

## Levantamento de onde está o maior ganho (25/11, pedido do Gustavo)
Meta: guest ≤ 33,3 ms em toda área (30 travado). Tour bf298887 (lab_tour_report): Zora Cape 36,64 ms de guest,
Pirates' Fortress Moat 34,35, Great Bay Coast 32,76, Ikana Castle 31,93, Stone Tower 31,84; média 25,52 ms.
Do guest médio, 7,7 ms são SVCs no host (acima) e ~17,8 ms são o código do jogo, com perfil plano (função mais
cara 3,4%, 2026-11-25-mm3d-perfil-guest.md). `pica_submit` (6,53 ms) se sobrepõe ao guest: só 0,56 ms fica fora.

| # | Alvo | Tamanho medido | Ganho esperado | Custo | PGO |
|---|---|---|---|---|---|
| 1 | Fila GSP (TriggerCmdReqQueue) fora da captura | 7,0 − 2,28 = ~4,7 ms/quadro, sem divisão | até ~4 ms se for fill/DMA/cópia na CPU (no SM3DL o fill ia para a GPU) | P (código do host) | não invalida |
| 2 | Captura PICA dentro do guest | 2,28 ms/quadro, 114 draws | ~1–1,5 ms (John: 2,3–3,9× na lista) | G (merge de 302 commits, 34 conflitos) | não invalida |
| 3 | Fastmem | ~19% das instruções do guest (fonte John) | 2–3 ms (estimativa da fonte, não medida) | G (vem com o 2) | invalida |
| 4 | Substituições nativas (0x0021B640, 0x001FE8A0, ...) | ~1 ms somado no perfil | 1–3 ms | M–G | invalida |
| 5 | Pacing (swap interval 2) | 364 repetições e 43 quadros nunca mostrados no tour | cadência, não custo | P | não |

Ordem escolhida: 1 primeiro (maior bloco, barato, não mexe no PGO). Divisão por comando GSP em a672ec36.

## Divisão por comando GSP (a672ec36, NRO 916f710d, 25/11 17:18-17:30)
Tour 183/183, sessão 30: 29,7 fps, total 33,68 ms; captura PICA dentro do guest 1,83 ms/quadro (111 draws).
`~/oot3d-work/bench/mm3d-gspprof-tour/svc_profile.txt`, 20700 quadros:

| ms/quadro | µs/comando | comandos/quadro | chave |
|---|---|---|---|
| 5,869 | 161,6 | 36,3 | TriggerCmdReqQueue inteiro |
| 4,522 | 193,4 | 23,4 | gsp SubmitCommandList |
| 0,793 | 709,1 | 1,1 | gsp MemoryFill |
| 0,015 | 9,5 | 1,6 | gsp RequestDma |
| 0,014 | 6,9 | 2,0 | gsp DisplayTransfer |
| 0,007 | 0,8 | 8,3 | gsp CacheFlush |

- 77% da fila é a lista PICA (SubmitCommandList); a captura (1,83 ms) é parte dela, sobram ~2,7 ms de leitura da
  lista + percurso do frontend. O MemoryFill é 0,8 ms (um por quadro a 709 µs), bem menor que no SM3DL.
- Nesta rodada a fila inteira deu 5,87 ms contra 7,01 na anterior (mesmo código fora do contador): a medida oscila.
- Próximo: separar dentro do SubmitCommandList a leitura da lista e o frontend.

## Leitura × frontend da lista PICA (63098937, NRO 7a557100, sessão 31)
Tour 183/183, 29,6 fps (p10 29,0, mín 26,0), total 33,75 ms, 49,5 perdidas; igual à 916f710d dentro da oscilação.
SubmitCommandList 4,922 ms/quadro (22,9 listas, 215 µs cada) = leitura 0,248 ms + frontend 4,494 ms.
Conclusão: copiar a lista do guest não pesa; o alvo é o percurso do frontend (decodificação PICA + captura de 1,8 ms),
onde estão a tabela de despacho da lista e os snapshots rápidos do John (item 2 do levantamento).
