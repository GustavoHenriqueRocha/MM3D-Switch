# MM3D: percurso rápido da lista PICA (config/list_walk_fast)

## Pergunta
O frontend da lista PICA custa 4,494 ms/quadro no MM3D (NRO 7a557100, sessão 31,
2026-11-25-mm3d-tempo-por-svc.md), dos quais a captura dos draws (`pica_capture_ms`) é 1,8–2,7 ms.
Para onde vai o resto (~2,7 ms) e como cortar sem mudar o resultado?

## Fontes
- Nosso laço: `tools/oot3d/native_pica_frontend/oot3d_native_pica_frontend.cpp`, `SubmitGspCommand`:
  cada palavra passava por uma lambda que guardava o registrador, chamava
  `ApplyShaderRegisterSideEffects` (oito testes de faixa antes de ver que a maioria dos registradores
  não tem efeito), conferia histórico, salto, draws e interrupção.
- John, `1ff04ef2` (integra-john-2), SWITCH_PORT.md 6571-6662 em 0633181: no OoT3D o percurso fora da
  captura era 1,81 ms/quadro, 34,7 K palavras/quadro, ~52 ns/palavra no console; o percurso rápido
  (tabela de despacho + lote) ficou 2,3–3,9× mais rápido na bancada.
- O contador da captura (`mCounters` em `oot3d_native_pica_submission.cpp`) começa depois do mutex da
  fila; os outros donos do mutex só trocam vetores (`TakePending*`), então a espera não explica os 2,7 ms.

## Conclusão
- O resto do frontend é o percurso palavra a palavra, o mesmo custo que o John mediu no OoT3D.
- O commit do John não entra por cherry-pick: 10 arquivos em conflito, e o núcleo depende das linhas
  sujas da captura por delta, que o MM3D não tem. Portado à mão:
  - tabela `kRegisterKinds` (comum, efeito colateral, gatilho, salto, dado de uniform float);
  - registrador comum repetido em modo consecutivo: uma escrita com os bits da última palavra;
  - rajada de uniform float por `WriteFloatUniformBurst` (fila e setup lidos uma vez);
  - o `CMDBUF_JUMP0/1` (SM3DL, UI do MM3D) vira o tipo salto e continua valendo no fim do comando,
    igual ao percurso antigo; draw e interrupção numa lambda comum aos dois percursos.
- `config/list_walk_fast`: sem o arquivo = ligado; `0` = palavra a palavra (A/B no console).
- Exatidão: `oot3d_native_pica_list_walk_tests` (no `run.sh`): os 773 ids com as 16 máscaras, sozinhos,
  consecutivos e agrupados, e 16 sequências de 400 listas (2,43 M palavras, 16.507 draws, saltos,
  interrupções que param a lista, listas truncadas, draws recusados) dão os mesmos draws, interrupções e
  estado salvo. Duas mutações de propósito (lote com a primeira palavra; rajada sem espelho na
  geometria) foram pegas. 38 s no build Debug do Ryzen.

## Decisão e alternativas rejeitadas
- Merge da linha inteira do John (302 commits, 34 conflitos): fora, decisão do Gustavo em 25/11.
- Cherry-pick dos 6 caminhos rápidos: dependem de 163 commits anteriores (2026-11-25-mm3d-melhorias-outros-ports.md).
- Comparar o estado salvo com `operator==` do JSON: dá falso positivo, porque os uniforms viram NaN com
  as palavras do teste e NaN != NaN. O teste compara os bytes do msgpack.

## Resultado no console (27/11, NRO d46d79f1, tour 183/183)
Contra a 7a557100 (sessão 31), mesmo tour, CPU 1785/mem 1600, portátil. `~/oot3d-work/bench/mm3d-listwalk-tour`
(sessão 32) contra `mm3d-listprof-tour`; `perf_report.py --session -1` e
`lab_tour_report.py <pasta> titles/mm3d/adapter/mm3d_dev_warp.cpp`.

| | 7a557100 | d46d79f1 |
|---|---|---|
| "gsp SubmitCommandList frontend" (ms/quadro) | 4,494 | 3,643 (−19%) |
| por lista (µs, 22,9 listas/quadro) | 196,4 | 158,8 |
| "gsp SubmitCommandList leitura" (ms/quadro) | 0,248 | 0,198 |
| guest (perf_report, ms) | 25,16 | 24,19 |
| guest médio das 44 áreas (ms) | 26,58 | 24,87 |
| áreas com guest ≥ 0,5 ms melhor / pior | — | 35 / 3 |
| áreas com guest > 33,3 ms | Zora Cape (35,95) | nenhuma |
| fps global / p10 / mín | 29,6 / 29,0 / 26,0 | 29,6 / 28,8 / 24,7 |

- As mais pesadas: Zora Cape 35,95 → 31,23 ms, Pirates' Fortress Moat 33,19 → 30,24, Ancient Castle of Ikana
  32,12 → 30,04, Great Bay Coast 31,33 → 27,00.
- O GPU estava em 922 MHz na 7a557100 e em 614 MHz nesta (sys-clk). O guest é CPU e serve para comparar; o fps e o
  `present` (6,78 → 7,84 ms) não, e o fps mínimo de algumas áreas caiu por isso (Great Bay 29,3 → 27,8).
- Uma rodada só. A leitura da lista, que o percurso não toca, também caiu 20%, e o guest médio caiu 1,7 ms contra
  0,85 ms do frontend: parte da diferença é oscilação entre rodadas.

### Segunda rodada (27/11, GPU 922, sessão 33, `~/oot3d-work/bench/mm3d-listwalk-tour2`)
- Frontend 3,704 ms/quadro (rodada 1: 3,643); MemoryFill 0,615 (0,633).
- Guest médio das 44 áreas 24,89 ms (rodada 1: 24,87; 7a557100: 26,58). Nenhuma área acima de 33,3 ms; Zora Cape
  32,08, Pirates' Fortress Moat 29,65, Great Bay Coast 29,22.
- fps médio das áreas 29,82 (7a557100: 29,71); fps mínimo médio das áreas 29,62 (29,40).
- A sessão ficou ~95 min aberta com o jogo parado depois do tour (fps global 3,3 e guest médio 295 ms no
  perf_report): o resumo da sessão não serve, só o por área.
- Conclusão: o ganho se repete nas duas rodadas (−1,7 ms no guest médio das áreas).
- Falha antiga, corrigida em commit separado (pedido do Gustavo, 26/11): em
  `ApplyShaderStageRegisterSideEffects` a fila de uniform completava com `==`. Se o modo trocasse de
  float32 para float24 com 3 palavras na fila, a escrita passava do vetor de 4. Agora usa `>=`, como o
  Azahar (`float_regs_counter >= 3`): a próxima palavra fecha o vetor e a fila zera. O teste
  `RunUniformModeSwitch` falhou antes (fila em 4) e passa depois; o gerador do teste de exatidão voltou a
  trocar o modo à vontade. O jogo não faz essa troca, então o resultado no MM3D e no OoT3D não muda.
