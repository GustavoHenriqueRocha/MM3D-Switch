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

## Em aberto
- O ganho no console. Medir pelo tour com `config/svc_profile` (chave "gsp SubmitCommandList frontend",
  4,494 ms na 7a557100) e pelo `guest` do perf.
- Falha antiga, corrigida em commit separado (pedido do Gustavo, 26/11): em
  `ApplyShaderStageRegisterSideEffects` a fila de uniform completava com `==`. Se o modo trocasse de
  float32 para float24 com 3 palavras na fila, a escrita passava do vetor de 4. Agora usa `>=`, como o
  Azahar (`float_regs_counter >= 3`): a próxima palavra fecha o vetor e a fila zera. O teste
  `RunUniformModeSwitch` falhou antes (fila em 4) e passa depois; o gerador do teste de exatidão voltou a
  trocar o modo à vontade. O jogo não faz essa troca, então o resultado no MM3D e no OoT3D não muda.
