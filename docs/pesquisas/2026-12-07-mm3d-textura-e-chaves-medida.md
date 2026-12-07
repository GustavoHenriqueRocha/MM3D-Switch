# Textura do John e chaves de captura nas 12 pesadas (07/12/2026)

## Pergunta

1. A memória de textura em blocos e a pré-decodificação após o despejo (46e73bbf, John e5ae18ae/7e0d1c56)
   diminuem o guest ou os quadros perdidos do MM3D no console?
2. As 6 chaves de captura (2026-11-27-mm3d-caminhos-rapidos-captura.md) devem ficar ligadas?

Critério (de 04/12): entra se os 2 tours ficarem ≥ 0,5 ms abaixo da base, ou se não piorarem e os quadros
perdidos caírem.

## Fontes

- NRO 379218f4 (257910244 B): PGO use de 37726c89 (mm3d-stalls = pacote 4aac3d18 + textura 46e73bbf + travadas,
  `config/stall_samples` desligado), mesmo perfil de 04/12, build no Ryzen (rc=0, 78 s, pico 2,19 GB).
  Vigia `~/oot3d-work/textura-07-12.sh`, log `textura-07-12.log`.
- Base: NRO 4757eb08 (pacote das natives), tours `mm3d-pacote-pesadas-1/2`. Chaves: mesma NRO com as 6 ligadas,
  `mm3d-pacote-chaves6-1/2`. Textura: `mm3d-textura-pesadas-1/2`. Tudo em `~/oot3d-work/bench/`, roteiro
  `script-pesadas.jsonl` (md5 03f2365b), GPU 614 / CPU 1785, 51/51 acks em cada tour.
- Conta: `tools/oot3d/lab_tour_report.py <pasta> titles/mm3d/adapter/mm3d_dev_warp.cpp`, média da coluna
  "guest ms" e soma da coluna "perdidas" das 12 áreas.

## Conclusão / decisão

| tour | guest médio (ms) | perdidas |
|---|---|---|
| base 1 / 2 | 23,27 / 23,33 | 13,0 / 13,0 |
| chaves 1 / 2 | −0,26 (estado de 04/12) / 23,14 | — / 11,5 |
| **textura 1 / 2** | **22,30 / 22,41** | **10,5 / 9,5** |

- **Textura entra:** −0,97 e −0,89 ms contra a média da base (23,30), os dois tours acima do critério, e os
  quadros perdidos caem de 13 para 10,5 e 9,5. Melhora em 10 das 12 áreas. Pinnacle Rock continua a única
  abaixo de 29 fps mínimo (27,9 / 28,0 contra 27,4).
- **Chaves ficam desligadas:** −0,26 e −0,16 ms, abaixo do critério nos dois tours. A queda de perdidas
  (11,5) é de um tour só, porque o tour 1 das chaves tem só 5 janelas no perf.txt. A textura foi medida com
  elas desligadas, que é como o SD está agora (`<chave>.chaves6`).

## Alternativas rejeitadas

- Ligar as chaves junto com a textura sem medir: elas mexem nos mesmos snapshots de textura. Uma coisa por vez.

## Em aberto

- Pinnacle Rock é limitada pela GPU (pendência de 04/12, `config/gpu_timing`).
- `config/stall_samples` com esta NRO: ainda não foi ligado no console.
- Na textura 2, o `lab_tour_report` estima o guest final em 17363 contra o ack final de 9680. O jogo ficou
  aberto depois do `fim`. As janelas são casadas pelo quadro, então o número das áreas não muda.
