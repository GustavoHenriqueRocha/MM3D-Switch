# Limitador do MM3D no console e tour de diagnóstico (GPU, SVCs, travadas) (07/12/2026)

## Pergunta

1. Etapa 1 do plano de 60 fps (2026-11-24-mm3d-60fps-plano.md): o limitador do upstream (b8e9006c), ligado na
   sessão da tela única (2f2a1b86), segura o jogo a 30 sem piorar o tempo?
2. Item 1 do levantamento de 04/12: onde vai a GPU por área, quanto custam os SVCs desde a fastmem e de onde vêm
   as travadas de lógica?

## Fontes

- NRO ed277a6a (257910244 B): PGO use de 2e41263a (mm3d-pacing), mesmo perfil de 04/12, build no Ryzen em 113 s
  (vigia `~/oot3d-work/pacing-07-12.sh`). GPU 614 / CPU 1785, roteiro das 12 pesadas (md5 03f2365b).
- Tour do limitador: `~/oot3d-work/bench/mm3d-pacing-pesadas-1` (51/51 acks). O tour 2 foi cortado pelo Gustavo:
  o limitador não é para ganhar ms, e o tour de diagnóstico também grava os contadores dele.
- Tour de diagnóstico: `~/oot3d-work/bench/mm3d-diag-pesadas` (51/51), com `config/gpu_timing`, `svc_profile` e
  `stall_samples` ligados (vigia `~/oot3d-work/diag-07-12.sh`; desligados depois, `<nome>.diag` no SD).
- Contas: `lab_tour_report.py` (guest e perdidas); a mesma conta com a coluna `gpu_ms_step` no lugar do guest
  (GPU por área); `logs/svc_profile.txt`; `logs/stalls.txt` simbolizado com o ELF da NRO
  (`build-switch-mm3d-pacote-use/oot3d_native_game.elf`, `aarch64-none-elf-addr2line`).

## Conclusão

### Limitador (etapa 1)

| tour | guest médio (12 pesadas) | perdidas | quadros | commits | rejected | unpaired | writes | violations |
|---|---|---|---|---|---|---|---|---|
| textura 1 / 2 (base) | 22,30 / 22,41 ms | 10,5 / 9,5 | — | — | — | — | — | — |
| limitador 1 | 22,49 ms | 9,5 | 4892 | 4891 | 0 | 0 | 31 | 1 |
| diagnóstico (com medidas) | 23,02 ms | 8,5 | 4890 | 4889 | 0 | 0 | 31 | 1 |

- Funciona: um commit por quadro, nenhuma recusa nem ponto sem par. Só corrige o jogo ~31 vezes por tour
  (perto das trocas de área). Tempo igual ao da textura (+0,1 ms, dentro do ruído).
- **1 violação por sessão, sempre na 2ª janela do perf.txt** (quadros 147–291, antes do 1º warp, fora do jogo).
  Repetiu nos dois tours. A etapa pede 0. Causa não investigada; suspeita: o jogo abre com `maximum` 16.

### GPU por área (gpu_ms_step, ms por passo de 30 Hz)

Pinnacle Rock 35,67 · Ancient Castle of Ikana 29,67 · Stone Tower 27,52 · Pirates' Fortress Moat 25,81 ·
Zora Cape 24,69 · Romani Ranch 24,34 · Road to Ikana 22,64 · Ikana Canyon 21,85 · Stone Tower Temple 21,34 ·
Zora Hall 21,19 · Great Bay Coast 19,45 · Snowhead Temple 17,17. Média das 12: 24,3 ms.

- Pinnacle Rock passa de 33,3 ms **já a 30 fps**: a GPU segura essa área sozinha.
- A 60 (teto de 14,2 ms por imagem, plano de 24/11), nenhuma das 12 cabe. Snowhead Temple é a mais perto (17,2).
- O `gpu_timing` só dá o total por passo. Não há divisão por passe ou por draw no deko3d: para saber o que pesa
  dentro de Pinnacle Rock (suspeita de 24/11: a água, com 1856 cópias de framebuffer no `deko3d.txt` deste tour;
  08/12: as cópias param no quadro 300, então são da abertura),
  falta instrumentar por passe.

### SVCs (svc_profile, 4500 quadros; com as medidas ligadas, então valores um pouco altos)

| SVC | ms/quadro | us/chamada | chamadas/quadro |
|---|---|---|---|
| gsp TriggerCmdReqQueue | 5,63 | 159 | 35,4 |
| gsp SubmitCommandList (captura PICA) | 5,04 (frontend 4,83, leitura 0,07) | 223 | 22,6 |
| romfs Read | 0,49 | 1805 | 0,3 |
| gsp MemoryFill | 0,26 | 244 | 1,0 |

- A captura PICA continua o maior custo de host na thread do jogo: ~4,8 ms por quadro. Em 27/11 eram 4,01 ms,
  mas o perfil daquele dia é de outra NRO e sem `gpu_timing`, então os números não são comparáveis.
- O romfs Read subiu de 0,31 para 0,49 ms por quadro (1,8 ms por leitura).

### Travadas (stalls.txt: thread do jogo parada ≥ 50 ms)

- 85 na thread do jogo e 9 na render. Depois de 60 s de sessão (tour, com warps e carregamentos), 44 do jogo:
  - **17 (1431 ms) lendo o romfs do SD na thread do jogo**: `HandleRomFsRequest` → `OverlayFile::Read` →
    `fsdev_read` → `svcSendSyncRequest` (109 das amostras em `+0x1cd9ffc`);
  - 27 (1778 ms) outras: lógica do jogo (`Execute_pc_relative_005E2A18`, `Override_0012DDC0` com memcpy) e a
    captura (`CaptureGeometryResource`).
- Antes de 60 s (abertura): 41, das quais 24 (3303 ms) também no romfs.

## Por que a GPU do MM3D custa 2,4x a do OoT3D (07/12, tarde)

Pergunta do Gustavo: o OoT3D é muito mais leve; tem algo que não estamos vendo?

- **Correção de 08/12:** a escala é a mesma, mas o alvo do OoT3D tem metade da largura (720x1280 com
  `deko3d_line_samples`, contra 1536x1280 no MM3D); ver `2026-12-08-mm3d-pesquisa-pesada-ganhos.md`.
- **Mesma escala e quase os mesmos draws.** OoT3D (`bench/oot3d-1.0.2-ref`, GPU 614): 109 draws por quadro,
  GPU mediana 8,7 ms (p90 11,5), escala 3x em 71% das janelas (DRS ligada, desce até 2,25x). MM3D (diag): 123
  draws por quadro, GPU mediana 21,2 ms, escala 3x fixa. O que muda no `deko3d.txt`: 6 alvos contra 1, 20 LUTs de
  iluminação contra 2, 1,4 fills e 2 transfers por quadro contra 0 e 1,1, 1856 cópias de feedback no tour contra 0,
  e 42134 estágios no pack contra 4795.
- **Experimento:** o mesmo tour com `config/resolution_scale` = 2 (44% dos pixels) e `gpu_timing`
  (`bench/mm3d-escala2-pesadas`, mesma NRO ed277a6a).

| área | GPU a 3x | GPU a 2x |
|---|---|---|
| Pinnacle Rock | 35,67 | 17,24 |
| Ancient Castle of Ikana | 29,67 | 13,52 |
| Stone Tower | 27,52 | 13,51 |
| Pirates' Fortress Moat | 25,81 | 12,98 |
| média das 12 | 24,28 | 11,66 (0,48x) |

- **A GPU cai na mesma proporção dos pixels (0,48x contra 0,44x):** o custo é por pixel, não por draw nem por
  estado. As operações de tela cheia (fills, transfers, cópias, ~4 por quadro) somam ~1–2 ms a 3x pela banda;
  não explicam 13 ms. Sobra o shader de fragmento: a suspeita principal é a iluminação por fragmento do PICA
  (o MM3D usa 10x as LUTs do OoT3D).
- Guest a 2x: 21,86 ms (contra 23,02 no diag a 3x, os dois com medidas ligadas).
- **Decisão do Gustavo (07/12):** DRS ligada no MM3D como no OoT3D (`config/dynamic_resolution`, escala 3, mínimo
  2,25). Revê a decisão de 01/12 ("sem DRS"). Ligada no SD às 16:11.
- **Próximo:** achar quais programas de fragmento pesam (custo por programa × pixels) e o que a iluminação gera
  no GLSL do pack. É lá que está o corte, não no número de draws.

### Iluminação morta: sem ganho (07/12, 16:36)

- 92% dos fragments do MM3D têm iluminação por fragmento (OoT3D: 6%); em 9097 deles nenhum estágio do combinador lê
  a luz, e o uam não corta o trecho (amostra de 60: 4945 → 2365 bytes de Maxwell).
- Pacote v10 (`deko3d_shader_pack.py --sem-luz-morta`, f0db96c3; `~/oot3d-work/conv/mm3d-pack-v10`, 213 MB, 0
  falhas), tour em 3x fixo com `gpu_timing` (`bench/mm3d-luz-pesadas`): **GPU 24,23 ms contra 24,28**, áreas
  dentro de ±2–4 ms do diag. O pacote foi usado (42134 estágios, `missing=0`). Esses shaders cobrem poucos pixels.
- O pacote v10 fica no SD (não piora e tira trabalho inútil); o v9 está como `deko3d.v9.pack`.
- Próximo: experimento só de medida com o laço de luzes removido de todos os fragments iluminados
  (`~/oot3d-work/luz-zero/luz_zero.py`), para saber quanto da GPU é iluminação.

### Quanto da GPU é o laço de luzes (07/12, 16:54; experimento, imagem errada de propósito)

- Pacote v10 com o laço `for (uint slot ...)` removido dos 38642 fragments iluminados (`~/oot3d-work/luz-zero/`,
  compilado no Ryzen, 0 falhas; a luz vira só o ambiente). Tour a 3x fixo com `gpu_timing`
  (`bench/mm3d-luzzero-pesadas`, 51/51, `missing=0`). Depois o SD voltou ao v10, com DRS ligada.

| área | GPU v10 | sem o laço |
|---|---|---|
| Ancient Castle of Ikana | 29,22 | 17,76 |
| Snowhead Temple | 21,14 | 11,62 |
| Romani Ranch | 23,63 | 15,64 |
| Pinnacle Rock | 34,44 | 28,27 |
| média das 12 | 24,23 | 17,76 (−6,5 ms, 27%) |

- **O laço de luzes custa 6,5 ms em média (até 11,5 em Ancient Castle).** É o maior pedaço isolado, mas não o
  todo: sem ele o MM3D ainda gasta 17,8 ms contra 8,7 do OoT3D. Pinnacle Rock cai pouco (−6,2): lá o peso é
  outro (água e cópias de framebuffer).
- Guest 22,61 ms, perdidas 7,5 (o guest não muda: o ganho é só de GPU).
- Próximo corte real: iluminação especializada no gerador (laço desenrolado pelo número de luzes, flags e
  LUTs resolvidas na geração, sem `precise` onde o PICA não exige). Teto de ganho: os 6,5 ms acima.

### Laço de luzes desenrolado: −4,9 ms de GPU (07/12, 17:27)

- Pacote v11 = v10 + `--luz-desenrolada` (7c7110ab): 38642 fragments recompilados no Ryzen (9097 sem luz morta,
  o resto desenrolado), 0 falhas, md5 596a4b05, 185697280 B no SD. Tour a 3x fixo com `gpu_timing`
  (`bench/mm3d-v11-pesadas`, 51/51, `missing=0`, `uber=0`).

| área | v10 | v11 | sem o laço (teto) |
|---|---|---|---|
| Snowhead Temple | 21,14 | 14,92 | 11,62 |
| Ancient Castle of Ikana | 29,22 | 19,83 | 17,76 |
| Pirates' Fortress Moat | 27,77 | 22,60 | 19,85 |
| Pinnacle Rock | 34,44 | 30,66 | 28,27 |
| média das 12 | 24,23 | **19,35** | 17,76 |

- **−4,9 ms (−20%), 75% do teto, melhora nas 12 áreas.** Pinnacle Rock passa a 30,66: cabe em 33,3 ms a 30 fps.
- Guest 23,43 ms, perdidas 8,5 (o guest não mudou de verdade: oscila entre 22,3 e 23,4 nos tours de hoje).
- Um tour só: falta a 2ª rodada (regra de medida que oscila) e conferir a imagem.

## Decisão

- Limitador: fica (branch mm3d-pacing). Antes de dar a etapa 1 por passada, explicar a violação da abertura.
- Próximos cortes, pela ordem dos números:
  1. GPU: instrumentar por passe (timestamps do deko3d em volta de cada alvo ou passe) e atacar Pinnacle Rock.
  2. Leitura de romfs fora da thread do jogo, ou em cache na RAM: é a maior causa isolada de travada.
  3. A captura PICA (4,8 ms por quadro na thread do jogo): perfil por função antes de mexer.

## Alternativas rejeitadas

- Rodar o tour 2 do limitador só para repetir a média: o limitador não muda a lógica, e o tour de diagnóstico já
  repetiu os contadores.

## Em aberto

- A violação da abertura (1 por sessão).
- Divisão da GPU por passe.
- O romfs: quanto é carregamento de área (aceitável) e quanto cai no meio do jogo.
