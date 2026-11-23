# Shards estáveis do whole-AOT nos títulos do conversor (address-append)

Data: 2026-11-23 · Título(s): MM3D (conversor genérico; vale para SM3DL/MK7 pelo `ctr_convert`), OoT3D sem
mudança · Commits: `28340382` (estratégias), `70404191` (pesquisa e guardas)

## Pergunta

Ao regerar o MM3D com algumas funções novas, cerca de metade dos objetos do build -O0 recompilava (rodada de
~13 min no Ryzen). Queríamos que só os poucos shards tocados recompilassem (meta: 2–3 min), sem mudar um byte do
OoT3D.

## Fontes

- `tools/ctr/ctr_convert.py:91-94` (antes do commit): generate com `--shards 256`, sem `--shard-strategy`, ou seja
  `stable` (padrão de `generate_whole_aot_cpp.py`).
- `whole_aot_cpp.py`, `_stable_shard_index` (hash multiplicativo do entry) e `_generate_files`: cada shard declara só
  as próprias funções e os chamados diretos; a tabela de despacho já fica num .cpp próprio
  (`oot3d_whole_aot_generated.cpp`); `oot3d_whole_aot_generated.h` e `_internal.h` não dependem das funções;
  `_write_if_different` só regrava o que mudou. O build (`build_title_boot_probe.sh`) usa ccache e o CMake acha os
  shards por glob (`CMake/oot3d/native_runtime.cmake:416`).
- Histórico: `git log -i --grep shard` mostra `affinity-incremental` (preserva o manifesto anterior; só o OoT3D usa
  `affinity`) e as estratégias `stable`/`balanced`/`incremental`. Nenhuma pensada para funções novas agrupadas.
- `docs/pesquisas/2026-11-23-mm3d-metodos-melhores.md` (worktree deko3d, `a365743d`): pelos horários dos arquivos,
  124 de 260 mudaram na leva 5 (+158 funções).
- Dados reais: três descobertas seguidas do MM3D, mesmo `code.bin`: leva 4 (`~/oot3d-work/conv/mm3d/disc-thumb/`,
  12:24, 20 838 funções, `aot_program.json` sha256 `0074d2a4…`), leva 5 (13:01, 20 996, `2d1212e6…`) e leva 7 (13:38, 18 436, `5ed9c1ec…`). As cópias de leva 5 e 7
  foram apagadas depois da medição; o discover do commit de cada leva as refaz.
- Simulação leve (sem renderizar o C++): `sim2.py` (scratchpad da sessão) carrega os programas e diz que um shard
  muda quando muda a lista das funções dele, o texto de entrada de alguma delas (nome, blocos, chamadas diretas
  com o nome e o estado do alvo) ou as declarações. A colocação usa as funções do gerador
  (`_stable_shard_index`, `_address_shard_index`) e a regra do `_address_append_buckets`:
  `python3 -I sim2.py tools/oot3d/native_a32_runtime <leva4> <leva5> <leva7>` (pastas com `aot_program.json` e
  `functions.json`).
- Medição: `medir.py` (scratchpad da sessão; cópia em `/root/agentes/shard/medir.py` no WSL do Ryzen) roda o
  `generate()` real com a escrita dos shards desligada (o manifesto traz o sha256 de cada arquivo) e compara os
  sha256 entre duas gerações, por estratégia:
  `python3 -I medir.py repo/tools/oot3d/native_a32_runtime code.bin medicao.json A/aot_program.json A/functions.json B/aot_program.json B/functions.json 50 1`.

## Conclusão

- **A divisão já era estável; o problema era o espalhamento.** O `ctr_convert` usava `stable`, o hash do entry,
  que já não depende das outras funções. Os cabeçalhos comuns não dependem das funções, e a tabela de despacho
  (`oot3d_whole_aot_generated.cpp`) já ficava num .cpp só dela. Mas o hash espalha de propósito: na leva 5, as 158
  funções novas (141 delas em 0x61xxxx, achadas seguindo o Thumb) caíram em 122 shards diferentes.
- **Medição com o gerador real** (Ryzen, 4 min 52 s, pico de 2,37 GB; `.cpp`/`.h` cujo sha256 muda entre duas
  gerações, registro incluído; total de 259 arquivos, 260 com o shard de acréscimo):

| troca | stable (antes) | address-append, base address | address-append, base stable (o caso de agora) |
|---|---|---|---|
| leva 4 → 5: +158 funções (real) | **124** (123 shards + registro) | **4** (2 shards + `shard_256` novo + registro) | **6** (4 + `shard_256` + registro) |
| +50 sorteadas da leva 5 (sintético) | 121 | 54 | 98 |

  O maior shard tem 12 932 instruções com base stable e 44 412 com base address (média 6468).
  Para reproduzir, no WSL do Ryzen: `python3 -I /root/agentes/shard/medir.py repo/tools/oot3d/native_a32_runtime code.bin
  medicao.json A/aot_program.json A/functions.json B/aot_program.json B/functions.json 50 1`.
- Shards de base que mudam (fora o registro, que muda sempre), pela simulação. Na leva 4→5 ela bate com a
  medição real:

| troca | stable (antes) | address | address-append, base address | address-append, base stable |
|---|---|---|---|---|
| leva 4 → 5: +158, −0 (real) | **123** (122 das novas + 1 de chamador) | 14 | **3** (1 de acréscimo + 2) | **5** (1 de acréscimo + 4) |
| leva 5 → 7: +947, −3507 (real, redescoberta grande) | 256 | 256 | 256 + 23 de acréscimo | 256 + 23 de acréscimo |
| +50 sorteadas da leva 7 (sintético, outro programa que o da medição) | 155 (47 + 108 de chamadores) | 112 (47 + 65) | 81 (1 + 80) | 130 (1 + 129) |

  "Base stable" é o caso de agora: o `cpp/` atual do MM3D foi gerado com `stable`, e o address-append preserva
  essa distribuição.
- **Chamadores.** Uma função nova muda o texto de quem já a chamava direto (antes era `Oot3dAotCallExternal` ou
  não existia; o nome também pode mudar, como o 0x005C4E14, de `address_taken` para `direct_target` na leva 5). Nas
  trocas reais isso foi 1 a 4 shards. A descoberta só acha uma função nova que nenhuma função ARM já selecionada
  chama direto: se alguma chamasse, a descoberta anterior já a teria seguido. No caso real, as novas vêm do Thumb
  (interpretado) ou de tabelas. O sorteio de 50 é o pior caso artificial: tira funções comuns, com chamadores no
  binário inteiro, e aí os chamadores dominam (na medição real: 54 e 98 arquivos contra 121; na simulação da
  leva 7, 80 a 129 shards).
- **Redescoberta grande** (leva 7, que troca 3507 funções) muda tudo em qualquer estratégia: os corpos e os
  limites das funções mudam. O acréscimo não piora o caso, mas deixa 23 shards extras e os de base mais vazios.
- **OoT3D idêntico: confirmado.** O C++ do OoT3D foi gerado com este commit no Ryzen, com o comando da
  integra-check (`generate_whole_aot_cpp.py --program aot_program.json --selection whole_aot_functions.json --code
  code.bin --shards 256 --shard-strategy affinity --native-vfp-aarch64 --vfp-zero-aware --lean-stack
  --guest-overrides --giant-function-instructions 1000`, `aot_program.json` de `integra-check/depois`, 12 439
  funções, 19 substituições). Os 259 `.cpp`/`.h` têm o mesmo sha256 de `~/oot3d-work/conv/integra-check/depois/cpp.sha256`;
  o único fora da conta é o manifesto, que muda no `generator_sha256`. Script: `/root/agentes/shard/rodar_oot3d.sh`.
  O gerador entre `a7aa2e88` (a integra-check) e o pai deste commit não mudou.
- **Peso.** O maior shard tem 12 932 instruções guest com o hash e 44 412 por faixa (leva 5; média 6479). Na
  leva 7 são 59 392. O motivo são as funções `address_taken` sobrepostas, que dividem os mesmos blocos e caem
  todas na mesma faixa. Com o acréscimo sobre a base stable, o peso continua o do hash (11 674 a 12 932).

## Decisão

- Estratégias novas em `whole_aot_cpp.py`:
  - `address`: faixas fixas de `[base, base + executable_size)` (sem `executable_size`, o code.bin inteiro) em
    `shard_count` partes. O shard depende só do endereço (Thumb pelo endereço par).
  - `address-append`: quem já existia fica no shard do manifesto anterior (de qualquer estratégia com a mesma
    contagem de base, então a primeira geração depois do `stable` atual não remaneja nada); as novas vão, em ordem
    de endereço, para shards de acréscimo (`oot3d_whole_aot_shard_256.cpp` em diante), cada um até o peso médio
    de um shard de base; cheio, abre o próximo. Sem manifesto anterior é igual a `address`.
- `ctr_convert.py` passa `--shard-strategy address-append`. O OoT3D (CMake, `affinity`) não muda.
- Testes sintéticos em `test_whole_aot_cpp.py` (`AddressShardingTests`, `AddressAppendShardingTests`): uma função
  nova muda só o shard dela; vizinhas novas, um shard; espalhadas, um shard de acréscimo; remoção só o shard dela;
  manifesto `stable` anterior preservado; acréscimo cheio abre outro; resultado puro e sem depender da ordem da
  seleção; `stable`/`affinity` com sha256 fixados do commit anterior. Falhavam antes com "shard strategy must be".

## Alternativas rejeitadas

- **Só `address` (faixas fixas, sem estado).** Medido sobre os programas reais: 14 shards mudam na leva 5 (contra 123
  do hash), mas funções novas espalhadas pelo binário ainda tocam um shard por faixa. As faixas também desequilibram o
  peso: o maior shard tem 44 412 instruções guest (média 6479; com o hash, 12 932) porque funções `address_taken`
  sobrepostas, que dividem os mesmos blocos, ficam todas na mesma faixa. Ficou como base do acréscimo (primeira
  geração).
- **Faixas menores sorteadas por hash (K faixas por shard).** K=4: 18 shards mudam, maior 27 863; K=8: 21 e 23 377.
  Equilibra melhor que `address` e espalha mais; o acréscimo resolve os dois.
- **`affinity-incremental`.** Preserva o manifesto, mas põe cada função nova sem vizinho colocado no shard mais leve
  da vez: 158 funções novas iriam para dezenas de shards diferentes.
- **Fronteiras balanceadas por peso gravadas no manifesto.** Mais equilibrado, mas depende do estado e não resolve o
  espalhamento das novas.

## Em aberto

- **Tempo de build medido**: não medido. Pela proporção (13 min para ~124 objetos), 5 shards + registro ficariam
  perto de 1 min. O registro (21 MB) é o maior .cpp e recompila sempre.
- **Chamada estável dos chamadores** (via stub ou tabela no shard de acréscimo, para o texto do chamador não mudar):
  não feito, porque nas trocas reais os chamadores são 1 a 4 shards. Custo, se um dia valer: uma busca no despacho
  (`FindDispatchEntry`: página + `lower_bound`) e uma chamada indireta por chamada, no lugar da chamada direta, e
  sem inline no -O2 do Switch. Valeria só até a próxima geração limpa.
- **Recompactar**: com o tempo, os shards de acréscimo se acumulam e os de base esvaziam. Apagar
  `whole_aot_cpp_manifest.json` do `cpp/` volta para as faixas de `address` (tudo recompila uma vez). Ainda não
  há regra automática para isso.
- **Faixas desequilibradas sem manifesto**: a primeira geração sem manifesto usa as faixas (shard de até 44–59 mil
  instruções). Não se mediu quanto isso custa de compilação (-O0 e o -O2 do Switch). Se pesar, a base pode ser o
  hash `stable`, que teria dado 5 em vez de 3 na leva 5.
