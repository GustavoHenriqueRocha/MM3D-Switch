# PGO do MM3D no console: primeira medida (25/11)

## Pergunta
Quanto o PGO (perfil do tour de 45 áreas) rende no MM3D no Switch?

## Fontes
- NRO com PGO 3ed1389c (build `build-switch-mm3d`, `OOT3D_WHOLE_AOT_PROFILE_MODE=use`, perfil
  `/root/agentes/conv/mm3d-pgo-20261125/pgo`, 258 .gcda coletados com a NRO 8dff4ada; 258 unidades com
  `-fprofile-use` no build.ninja, nenhuma com `-fprofile-generate`).
- Tour do lab, 183/183 acks, `~/oot3d-work/bench/mm3d-pgouse-tour` (sessão de 9,7 min, CPU 1785 / GPU 614, portátil),
  contra a NRO 4ef3d0e4 em `~/oot3d-work/bench/mm3d-tour-2` (sessão 20, 10,8 min).
- `tools/oot3d/perf_report.py` e `tools/oot3d/lab_tour_report.py` nas duas pastas; comparação por área com o
  mesmo catálogo (`titles/mm3d/adapter/mm3d_dev_warp.cpp`), 45 áreas nas duas.

## Conclusão
| Medida | 4ef3d0e4 | PGO 3ed1389c |
|---|---|---|
| fps global | 29,1 | 29,2 |
| p10 / mínimo | 27,6 / 24,9 | 27,5 / 24,8 |
| guest médio das 45 áreas (ms) | 28,63 | 27,21 (−4,9%) |
| quadros perdidos (soma das áreas) | 68,3 | 57,0 |
| áreas com guest ≥ 0,5 ms melhor / pior | — | 26 / 15 |

- Ganhos grandes em parte das áreas: Road to Southern Swamp 33,53 → 25,70 ms, Woodfall 33,22 → 27,66,
  Stock Pot Inn 31,32 → 25,96, Ikana Canyon 32,68 → 29,70.
- As três mais pesadas não melhoraram: Zora Cape 36,57 → 37,50, Pirates' Fortress Moat 34,47 → 34,81,
  Great Bay Coast 34,24 → 34,26. O fps travado em 30 esconde o ganho na média.

## Ressalvas
- Uma rodada de cada lado; a variação entre rodadas iguais do MM3D ainda não foi medida.
- Não é só o PGO: a 3ed1389c também tem a Tael (cópia de textura escrita pela GPU) e o quadro 16:9 da UI, que
  a 4ef3d0e4 não tem. Separar exigiria a mesma base sem PGO (build `none`, ~1 h no Ryzen) ou repetir o tour.

## Em aberto
- Repetir o tour com a 3ed1389c para ter a variação.
- As áreas costeiras (Zora Cape, Great Bay, Pirates') seguem acima de 33,3 ms: são o alvo dos itens 2 e 3 de
  2026-11-25-mm3d-melhorias-outros-ports.md (VFP nativo e fastmem).
