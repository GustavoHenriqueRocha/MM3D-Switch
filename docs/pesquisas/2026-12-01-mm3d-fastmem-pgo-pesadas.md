# MM3D: fastmem + PGO novo nas 12 áreas pesadas (01/12)

## Pergunta
A fastmem (7683476f) com o perfil de PGO coletado nela mesma deixa o guest das áreas pesadas mais leve que a base
`mm3d-pesadas-lab-2` (NRO 231840e8, 30/11)?

## Como foi medido
- Coleta: NRO instrumentada da466b68, tour de 45 áreas (183/183 acks), 258 .gcda (15551200 B).
- NRO PGO use a6efef1b (264160740 B), no Switch 01/12 14:20; roteiro `lab/script-pesadas.jsonl` md5 99667373.
- Tour `~/oot3d-work/bench/mm3d-fastmem-pgouse-pesadas-1` (51 acks, 0 falhas), **GPU 614** (CPU 1785, mem 1600).
- `tools/oot3d/lab_tour_report.py <tour> <catálogo>`; o catálogo é gerado do `kAreas[]` de
  `titles/mm3d/adapter/mm3d_dev_warp.cpp` no formato `{"N:Nome"}` (o .inc do OoT3D dá nomes errados). Com ele o
  relatório reproduz exatamente a tabela da base lab-2.

## Resultado (guest ms por área)

| área | lab-2 (GPU 691) | fastmem+PGO (GPU 614) |
|---|---|---|
| 27 Snowhead Temple | 22,93 | 21,77 |
| 29 Romani Ranch | 21,52 | 21,84 |
| 30 Great Bay Coast | 26,68 | 24,77 |
| 31 Zora Cape | 27,37 | 26,01 |
| 32 Zora Hall | 23,80 | 22,73 |
| 33 Pirates' Fortress Moat | 26,40 | 24,96 |
| 34 Pinnacle Rock | 22,71 | 21,95 |
| 36 Road to Ikana | 22,47 | 21,96 |
| 38 Ikana Canyon | 24,79 | 22,84 |
| 40 Ancient Castle of Ikana | 24,77 | 23,55 |
| 41 Stone Tower | 24,82 | 22,13 |
| 43 Stone Tower Temple | 22,89 | 22,72 |
| **média** | **24,26** | **23,10** (−4,8%) |
| quadros perdidos (soma) | 13,5 | 11,0 |

## Conclusão
Melhora em 11 de 12 áreas, mesmo com a GPU MAIS BAIXA no tour novo: em 30/11 o guest da mesma NRO subiu de 21,51
(922) para 24,19 ms (614), então a base lab-2 a 691 está favorecida. O ganho real é ≥ 4,8%, mas o tamanho exato
não sai desta comparação (clocks diferentes; 1 rodada só).

## Correção de premissa
O Gustavo (01/12): "691 foi exceção e não regra". O clock padrão dele é a GPU 614. A base lab-2 a 691 não serve
de referência para as próximas medidas.

## Decisão
O Gustavo (01/12) não quer medir a 231840e8 a 614: ela já era pior com a GPU mais alta. A fastmem+PGO (a6efef1b)
fica como a NRO do MM3D e o `mm3d-fastmem-pgouse-pesadas-1` (GPU 614) passa a ser a base das áreas pesadas.
A reserva 231840e8.nro.old saiu do SD.

## Em aberto
- O tamanho exato do ganho da fastmem+PGO no mesmo clock (não será medido).
