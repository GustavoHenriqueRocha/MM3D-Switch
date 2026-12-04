# MM3D: natives com PGO novo medidas no console; chaves de captura; distância para 60 fps

Data: 2026-12-04 · Título: MM3D (EUR), Switch Lite, CPU 1785 / GPU 614 · NRO 4757eb08 (mm3d-pacote, natives
a2d10c20, sem LTO, PGO do tour de coleta de hoje)

## Pergunta

As 4 natives (`2026-12-02-mm3d-natives.md`, branch mm3d-natives) com PGO novo e sem LTO ganham ao menos 0,5 ms de
guest médio nas 12 áreas pesadas, nos dois tours? E as 6 chaves de captura do John, ligadas juntas na mesma NRO?
Quanto falta para 60 fps?

## Fontes

- **Builds:**
  - coleta: NRO instrumentada 1eaba055, `TRIAEVUM_DEVELOPER_TOOLS=ON`; a de 02/12 tinha saído sem o lab;
  - tour de coleta: 183 acks (só o warp 0 falha, igual a 01/12), 258 .gcda em `~/oot3d-work/bench/mm3d-pacote-pgogen-tour`;
  - build use: `build-switch-mm3d-pacote-use` no Ryzen, -j 3, 84 min, sem aviso de perfil;
  - vigias: `~/oot3d-work/pacote-{gen,use}-04-12.sh`.
- **Tours** (`tools/oot3d/lab_tour_report.py`): `~/oot3d-work/bench/mm3d-pacote-pesadas-{1,2}` e
  `mm3d-pacote-chaves6-1`, contra o controle `mm3d-zcull-v9-pesadas-1` (NRO 0081f734). Roteiro `03f2365b` = o
  99667373 com a pausa inicial de 300 quadros, não 180 (ver Armadilhas). O resto do roteiro é igual (diff).
- **Sessão inteira:** `tools/oot3d/perf_report.py <perf.txt> --session -1`.
- **GPU:** média do `busy_ms` das linhas dkperf da sessão.

## Conclusão

| 12 pesadas | controle | natives t1 | natives t2 | natives + 6 chaves t1 |
|---|---|---|---|---|
| guest médio | 24,01 ms | 23,27 (−0,74) | 23,33 (−0,68) | 23,04 (−0,26 vs natives) |
| FPS mínimo médio | 29,51 | 29,55 | 29,53 | 29,56 |
| quadros perdidos (soma) | 14 | 13 | 13 | 9,5 |

- **Natives: entram.** Os dois tours ficaram mais de 0,5 ms abaixo do controle (~3%).
- **Chaves:** o primeiro tour ficou abaixo do critério (−0,26 ms). O segundo ficou para o próximo dia, e sem ele
  não há decisão.
- **Pinnacle Rock é o único ponto limitado pela GPU.** No tour 2 das natives:
  - guest 21,3 e 20,7 ms;
  - GPU ocupada em média 32,4 e 37,1 ms, com máximo de 41,6;
  - 27,4 fps.
  - Nas outras áreas pesadas a GPU fica em 16–19 ms.
  - Não é shader faltando: `uber`, `missing` e `fallbacks` estão em 0 no deko3d.txt.

### Distância para 60 fps (interpolação, lógica a 30 Hz; plano em `2026-11-24-mm3d-60fps-plano.md`)

- **GPU, o maior buraco.** Na sessão do tour 2 das natives, a GPU por imagem ficou com média 22,2 ms, mediana 20,3,
  p90 28,7 e máximo 37,1. A 60, o teto do plano é 14,2 ms por imagem, e o quadro intermediário custa uma
  renderização inteira. Falta cortar ~36% da média. Sem DRS (decisão de 01/12), isso só sai cortando custo de GPU
  de verdade.
- **CPU.** O guest caiu de 28,64 ms/quadro (s20, 45 áreas, 24/11) para 23,02 ms nas 12 pesadas hoje.
  - O `perf_report` dá par do jogo de 38,3 ms (p90 máx 50,2) contra 33,4 em 24/11.
  - Esses dois números não são comparáveis sem conferir o que o par soma: a amostra mudou (45 áreas → 12
    pesadas) e a fastmem e o PGO entraram no meio.
  - Ponto em aberto antes de prometer folga de CPU.
- **Código.** A interpolação do MM3D ainda não começou (plano por etapas na pesquisa de 24/11).

## Armadilhas

- **Tours parados logo no início.** O jogo saiu do gameplay (cena 65535, posição zero) durante a pausa de 3 s em 3
  tours: o tour 2 do LTO e o tour 1 das natives, duas vezes.
  - Com a pausa de 5 s (`03f2365b`) os 4 tours seguintes rodaram.
  - Causa não achada. Pista: o `save1.bin` sumiu do SD entre 03/12 15:43 e 04/12 13:43, e o `save0.bin` não mudou.
- **Sessão errada no relatório.** O `lab_tour_report.py` usa a última sessão do `perf.txt`. Se o jogo abrir de novo
  depois do tour, ele mede a sessão errada (aconteceu no tour das chaves: 5 janelas). Recortar a sessão do tour
  antes de medir.
- **Cópia da NRO.** A cópia do Ryzen pelo ssh caiu no meio uma vez (Tailscale). O vigia relançado achou o build
  pronto (`ninja: no work to do`) e seguiu.

## Em aberto

- Tour 2 das chaves; depois, decidir as chaves.
- Pinnacle Rock: medir a GPU por etapa (`config/gpu_timing`, que o perf_report sugere) para achar o custo.
  Suspeita: o efeito de água, que copia a tela inteira (1937 cópias de framebuffer no tour).
- NRO com a textura (mm3d-textura) e o diagnóstico de travadas (mm3d-stalls): os testes de host passaram no Ryzen
  hoje, e falta medir no console.
