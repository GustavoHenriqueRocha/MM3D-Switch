# Pesquisa pesada: o que mais traz ganho no MM3D agora (08/12/2026)

## Pergunta

Com o pacote v11 (GPU 19,4 ms por passo a 3x, thread do jogo 23,4 ms, 8,5 quadros perdidos por tour nas 12
pesadas), o que mais traz ganho agora, na GPU, na CPU do host, no código do jogo e nas travadas? Pedido do Gustavo:
"pesquisa pesada".

## Fontes

- 4 agentes só de leitura em paralelo (GSP/captura, código traduzido, GPU, travadas/núcleos). As alegações
  principais foram conferidas por mim, nos logs e no código.
- Logs: `~/oot3d-work/bench/mm3d-v11-pesadas`, `mm3d-diag-pesadas` (svc_profile, stalls, hitches),
  `oot3d-1.0.2-ref`, `mm3d-perfil-tour` (perfil do guest de 25/11).
- Fork do John (`john/english` 54ef853c): commits 0604d730, 5ee45f23, f51587c1, f063c4f0/25b448b2 e 9a4cdb15.
  Nenhum deles é ancestral da `mm3d-pacing`.
- Scripts de conta dos agentes no scratchpad da sessão. Não foram versionados: são contas de uma vez só.

## Conclusão

### Duas correções nas premissas de 07/12

1. **O OoT3D desenha metade dos pixels do MM3D.** O alvo do OoT3D tem 720x1280 (`oot3d-1.0.2-ref/deko3d.txt:25`,
   nativo 480x400 com `config/deko3d_line_samples 1`, l. 13; `top_line_samples=1` em 4451 janelas do perf.txt). O do
   MM3D tem 1536x1280 (`mm3d-v11-pesadas/deko3d.txt:18`, nativo 512x400, sem line_samples). São 2,13x pixels. Isso
   explica quase todo o "2,4x" (19,4 / 8,7 = 2,23x; sem luz, 17,8 / 8,7 = 2,05x). A frase "mesma escala" da pesquisa
   de 07/12 estava errada: a escala é a mesma, a largura do alvo não. **CONFIRMADO.**
2. **A fila GSP não custa 10,7 ms, custa ~5,6.** A chave `gsp SubmitCommandList` (`ctr_host_gsp.cpp:446`) é
   somada dentro do SVC `TriggerCmdReqQueue` (`ctr_host.cpp:773`). Host em SVC na thread do jogo: ~6,5 ms por
   passo. Guest puro: ~16,5 ms (estimativa: 23,0 − 6,5, com o svc_profile ligado). **CONFIRMADO.**
3. Os 8,5 quadros perdidos não são as travadas do `stalls.txt`. Das 44 travadas depois de 60 s, 40 caem nos
   carregamentos entre áreas. As perdas são passos do guest entre 33 e ~45 ms, abaixo do limite de 40 ms da amostragem
   (`missed_by_stage_guest` 31, `gpu` 0). **CONFIRMADO pelo agente; o cruzamento não foi refeito por mim.**
4. As cópias de feedback (4176 no v11) param no quadro 300 (abertura), então não são da água de Pinnacle Rock.
   **Agente; não conferido por mim.**

### Ordem por ganho ÷ custo

| # | Item | Gargalo | Ganho (fonte ou estimativa) | Custo | Imagem | Selo |
|---|---|---|---|---|---|---|
| 1 | **line_samples=1 no MM3D** (cherry-pick de 0604d730, +396 linhas; `render_resolution_policy.h:50-53` aceitar largura 512) | GPU | estimativa (custo = fixo + k·px, a partir de 3x/2x): 19,4 → ~10,5 ms; Pinnacle 30,7 → ~16 | M | perde a média 2:1 de colunas, como no OoT3D | causa CONFIRMADA, ganho PARCIAL |
| 2 | Cortar estágios de passagem do combinador no pacote (`byteround` de valor que já está na grade k/255) | GPU | uam, amostra de 300: −13% de código (−14,8% com o final). Em ms: não medido | P | igual (falta comparar os bits) | PARCIAL |
| 3 | Hash das LUTs de luz sem refazer 24 KiB por troca (parte de 5ee45f23), mais as medidas `cap_*`/`lut_hashes` do mesmo commit | CPU host | estimativa: até ~1,6 ms por passo (MM3D tem 20 LUTs vivas contra 2) | P–M | — | PARCIAL |
| 4 | Tour com `config/stall_samples` = 36, para ver os passos de 33–45 ms | medida | — | só config | — | CONFIRMADO que falta |
| 5 | Violação do limitador: observar o `IntervalInit` 0x109048 e chamar `Reset()` | correção | — | P | — | r0 CONFIRMADO, causa SEM SUPORTE (ver item 5 abaixo) |
| 6 | Tabelas de fog/proctex compartilhadas no pacote do draw (f51587c1) | CPU host | estimativa: 0,1–0,2 ms | P–M | — | PARCIAL |
| 7 | Perfil novo do guest (amostrador de PC contínuo), depois PGO 2 com sparse-block-entries + natives | CPU guest | estimativa: 0,7–1,2 ms somados | M–G, invalida PGO | — | PARCIAL |
| 8 | Envio da lista PICA numa thread de trabalho (núcleos 1/2 ~80% livres) | CPU host | teto −4,8 ms | G, risco alto | — | SEM SUPORTE |

- **Para 60 fps:** os itens 1 e 2 levariam a GPU perto dos 14,2 ms por imagem. Com a DRS a 2,25 por cima, fica
  com folga (estimativa). A CPU (16,5 ms de guest + 6,5 de host por passo de lógica) continua sendo o outro muro: os
  itens 3, 6, 7 e 8 somam ~2,5–3 ms sem o 8.

## Por que a resolução não apareceu antes

- O `deko3d_line_samples` veio do fork do John (0604d730, 07/11) para o OoT3D pela fusão `integra-john-2`. Nenhuma
  pesquisa nossa o registrou (até 08/12, `line_samples` não aparecia em `docs/`). Ele é ligado por um arquivo em
  `config/` no SD do OoT3D, então não aparece lendo o código da branch nem os commits nossos.
- A linha do MM3D nasceu do upstream (coccofresco) mais portes escolhidos a dedo. As comparações "o que o OoT3D tem
  e o MM3D não" (24/11, 04/12) listaram commits e pesquisas, não o conteúdo de `config/` do SD nem as linhas
  `targets:` do `deko3d.txt`.
- Em 07/12 comparei a linha `resolution scale 3.00` dos dois logs e concluí "mesma escala". A largura do alvo, duas
  linhas abaixo, já mostrava 720 contra 1536.
- **Regra que fica:** ao comparar desempenho entre títulos ou branches, compare os arquivos de `config/` do SD e as
  linhas `targets:` do `deko3d.txt` (tamanho do alvo em pixels), não só a escala. Anotado nas Armadilhas do
  CLAUDE.md, no guia de ports (capítulo 14) e no estado do MM3D no ai-memory.

## Item 5: a violação do limitador (conferido em 08/12)

- Disassembly do `code.bin` EUR 1.1 (`llvm-objdump --triple=armv6k`, 0x108ff4–0x1090d4): é o construtor do
  gerenciador. Contando os deslocamentos desde o `this` (r0 na entrada; as sub-construtoras devolvem o próprio r0),
  em 0x109048 o r0 vale `this+0xAC`. O `stm` grava `maximum`=16 em +0xC8 e `interval`=2 em +0xCC; no fim
  (0x1090c8) zera o contador de VSync 0x6A3A08 e põe 2 em 0x6A3A14. **CONFIRMADO.**
- Mas o construtor tem um só chamador (0x105b74, a inicialização gráfica em 0x105b40, que aloca 404 bytes,
  guarda o ponteiro em 0x6A3A4C e cria o alvo 512x400), e ela também só tem um chamador (0x103f80). Ele deve
  rodar uma vez, no boot, antes do 1º begin. Então a teoria "o jogo reconstrói o gerenciador" fica **SEM SUPORTE**.
- Outros `str` em +0xC8 perto do código do limitador (0x1098d0, 0x11347c) são campos de ponteiro de outros
  objetos, não o gerenciador.
- Decisão: não chamar `Reset()` às cegas. A NRO v12 registra a última violação (`pacing_last_violation=`
  maximum/interval@vsync@quadro no `perf.txt`) para o tour dizer quem escreveu o valor.

## Resultado da v12 (tour de 08/12, 10:31–10:36)

NRO 4452f52d (md5 fef90004, PGO use de 04/12), pacote v12 (md5 65a0701c, 159798 KiB contra 181345 do v11),
3x fixo, `gpu_timing`, `stall_samples` 36, roteiro 03f2365b. Pasta `~/oot3d-work/bench/mm3d-v12-pesadas`
(`gpu_report.py` e `lab_tour_report.py`, média das 12 pesadas).

| | v11 | v12 |
|---|---|---|
| GPU (gpu_ms_step) | 19,35 ms | **8,92 ms** (−54%) |
| Pinnacle Rock (GPU) | 30,66 ms | 14,27 ms |
| guest | 23,43 ms | 22,17 ms (−1,26) |
| quadros perdidos | 8,5 | 8,5 |
| FPS mínimo | 29,2 (Snowhead) | 29,0 (Road to Ikana) |

- `top_line_samples=1` em 38 janelas; `deko3d.txt`: display 768x640 a partir de 256x200 nativo (a tela de cima
  usa a mesma regra). A estimativa da pesquisa (~10,5 ms) ficou acima do medido.
- O ganho do guest (−1,26 ms) vem do lado do host (hash das LUTs, item 3), sem medida isolada: uma rodada só.
- A GPU deixou de ser o gargalo: 8,9 ms cabe nos 14,2 ms de um quadro a 60. As 8,5 perdidas continuam e são do guest.
- Violação do limitador: `pacing_last_violation=16/2@vsync529@frame264`. O contador de VSync é ~2 por quadro
  desde o boot (529 no quadro 264), então ele não foi zerado: o construtor não rodou de novo (bate com a análise
  acima). Alguém pôs `maximum` 16 por volta do quadro 264, na abertura. Causa ainda aberta.
- `stalls.txt` (última sessão, 90 travadas de ≥40 ms; addr2line no ELF da v12, md5 da NRO fef90004 conferido):
  - O `progress` das travadas é quadro de host (30/s); os acks são quadro do guest (60/s). Casando com 2×progress,
    **89 das 90 caem nos carregamentos entre áreas** (rajadas de 4–6 travadas de 50–170 ms a cada ~12,5 s, logo
    depois do warp). Só uma (50 ms) cai dentro de uma área medida (Road to Ikana, +2,2 s).
  - Nas rajadas, a thread do jogo está em: leitura de romfs (`HandleRomFsRequest` → `fsdev_read`), código do jogo
    (`Execute_pc_relative_005E2A18`, `Override_0012DDC0` = Heap_Free, `005A0D70` com 128 KiB de pilha) ou esperando a
    fila do render (`NativeRenderCommandStream::Enqueue`). A thread de render, nas mesmas horas, lê o
    `deko3d.pack` do SD sob demanda (`ShaderStore::FindKey` → `fread`), decodifica textura RGBA8
    (`DecodePicaTextureRgba8`) e traduz shader (`TranslatePicaShaderToOpenGl43`) para achar a chave no pacote.
  - **`logs/spikes.txt` da mesma sessão (gpu_timing liga; um registro por quadro que perdeu o vsync, com a etapa
    culpada): 41 picos, todos no carregamento (de 15 s a 0,8 s antes do ack do warp). Nenhum dentro das 12 áreas.**
    Etapas: 31 guest (lógica de 45–350 ms, carregamento), 9 render, 1 pacer; GPU nunca.
  - As "8,5 perdidas" do `lab_tour_report.py` vêm das janelas de 10 s do perf.txt que pegam mais da metade da área
    e também o fim do carregamento anterior. **Com a v12, as 12 pesadas rodam a 30 sem perder vsync.**
    (A v11 não foi conferida assim; o `spikes.txt` acumula sessões, mas não separei a dela.)
  - Conclusão anterior (antes do spikes.txt): o amostrador a 36 ms não vê as perdidas. Elas são passos entre 33,3 e ~40 ms dentro das áreas (o
    `game_pair_p90_ms` chega a 38,9 em Snowhead e Romani Ranch); a resolução do amostrador é de 10 ms.
  - Os carregamentos (aceitos pela regra de fluidez) pesam em romfs na thread do jogo e no pacote lido sob demanda.
- Falta conferir a imagem no console (a média 2:1 de colunas saiu, como no OoT3D).

## 60 fps com interpolação (NRO 3b74bf5e, md5 0b7158d8, pacote v12, `config/fps60`, DRS ligada; tour 08/12 ~11:00)

Pasta `~/oot3d-work/bench/mm3d-fps60-pesadas` (`lab_tour_report.py`, `spikes.txt`).

- Interpolação de pé: `interp_frames` 5197 para `step_frames` 5129, nenhum intermediário reduzido ou descartado;
  GPU 9,06 ms por passo (`gpu_ms_full` ≈ `gpu_ms_step`), DRS ficou em 3.
- FPS médio 60,0 em 11 das 12 áreas; Great Bay Coast 58,0 (mín 54,2).
- `spikes.txt`, dentro das áreas (warp +1 s até o fim): 33 quadros que perderam vsync, 28 em Great Bay Coast, 2 em
  Road to Ikana, 3 em Stone Tower Temple. Todos da lógica (guest 26–31 ms por passo, game 28–34 ms): o passo
  passa dos 33,3 ms com o custo extra de host do quadro do meio. Par do jogo da última janela: 31,3 ms, p90 33,0.
- Visual (Gustavo, no console): partículas do bicho de gelo quadradas e névoa estranha ao entrar na água e ao
  levar dano. Suspeita: efeitos com vértices gerados pela CPU, que o dekui trata à parte (ice_particle, splash,
  ripple, water_particle; etapa 9 do plano de 24/11). Não conferido: falta comparar com o fps60 desligado.
- A/B no Snowhead Temple (~11:12): 58 prints a 60 (3 com os quadrados guardados em `~/oot3d-work/prints/mm3d-fps60-0812-quadrados`). A névoa dos
  White Boes sai em retângulos de borda reta (o quadro inteiro da partícula, sem o recorte redondo) em parte dos
  prints e lisa em outros da mesma cena: só os quadros intermediários erram, o que aponta para a interpolação,
  porque o pacote v12 e a resolução nova valem em todo quadro. Com `config/fps60` desligado (fps60.off) o
  Gustavo não viu mais os quadrados no console ("são os 60fps msm"); os 10 prints a 30 não pegaram a névoa.
  Decisão: fps60 fica desligado até a interpolação tratar essas partículas.
## Pacotão (NRO 9b8f5514, md5 7bb9f8e0, fps60 + gpu_timing + svc_profile; tour 08/12 ~13:00)

Pasta `~/oot3d-work/bench/mm3d-pacotao-pesadas`; prints em `~/oot3d-work/prints/mm3d-pacotao-0812`.

- Névoa dos White Boes a 60 com `HoldUntrackedVertexValues`: os 2 prints do Snowhead Temple saem lisos, sem os
  retângulos (antes: parte dos 58 prints com retângulos).
- Primeira abertura (12:58) não rodou o roteiro: 33 s de jogo a 60 sem nenhum ack (nem o `gameplay`); rearmado
  igual, a segunda rodou inteira (52 acks). Causa em aberto.
- `lab_tour_report` (coluna picos, sem o carregamento): Great Bay Coast 56,3 fps médio / 40 picos (28 no tour a
  60 sem o svc_profile), Romani Ranch 58,4 / 0, as outras 59,6–60,1 / 0. GPU 9,24 ms por passo.
  O `svc_profile` pesa (Great Bay pior que no tour sem ele): estes FPS não comparam com o tour anterior.
- `svc_profile.txt`: um total só, de ~100 s (quadros=9900), sem separar área; não responde por que a Great Bay
  Coast perde tempo a 60. O que mostra: o maior custo de host dentro do guest é o frontend PICA no
  `SubmitCommandList` (2,86 ms por quadro; TriggerCmdReqQueue 3,44 ms). Próximo passo, se for atrás: perfil só na
  Great Bay Coast (`config/guest_spike_ms`, que grava os passos lentos por função).
## Great Bay Coast: perfil por função a 60 contra 30 (`guest_spike_compare.py`, 08/12 ~13:25)

Pasta `~/oot3d-work/bench/mm3d-greatbay-perfil` (a60, b30, `comparacao.txt`); script
`~/oot3d-work/greatbay-perfil-08-12.sh`; `config/guest_spike_ms` "1 60", roteiro só da área 30.

- Inválido para a pergunta: com o perfil de blocos ligado o jogo caiu a ~16 fps nas duas rodadas e a rodada
  "60" não interpolou nada (`interp_frames=0`, `step_frames=150` por janela): as duas rodaram igual.
- O que vale: por quadro do host as duas executam o mesmo código guest (213 mil contra 212 mil entradas de
  bloco; todas as funções na mesma proporção). O fator 2 da rodada A não se aplicava (sem interpolação, um
  quadro do host já é um passo inteiro). O passo da lógica não faz mais trabalho guest a 60.
- Conclusão parcial: os ms a mais por passo a 60 (26-31 contra 23,4) estão fora do código do jogo. O jogo roda
  sozinho no núcleo 0 (`oot3d_switch_thread_layout.h`, layout fixed), então não é disputa de núcleo com o render.
  Hipótese que sobra (já levantada em 2026-11-30-mm3d-piora-c29fa667.md): espera do host pela GPU dentro das
  chamadas do GSP, que cresce com a GPU desenhando duas imagens por passo; o guest já se mostrou dependente do
  clock da GPU (24,19 ms a 614 contra 21,51 a 922).
- Próximo teste barato: as mesmas duas rodadas com `config/svc_profile` (leve, não mata a interpolação) no lugar
  do `guest_spike_ms`, comparando o `TriggerCmdReqQueue` por passo.
## Great Bay Coast a 60: resolução 3x contra 1x (08/12 ~13:40)

Pasta `~/oot3d-work/bench/mm3d-greatbay-res` (`comparacao.txt`); script `~/oot3d-work/greatbay-res-08-12.sh`;
roteiro só da área 30, as duas rodadas a 60, uma de cada.

| rodada | fps | picos | guest/passo | espera render | trabalho/passo | GPU/passo |
|---|---|---|---|---|---|---|
| 3,00 + DRS | 60,0 | 0 | 25,12 ms | 6,03 | 19,09 | 7,76 |
| 1,00 sem DRS | 60,0 | 0 | 24,14 ms | 7,02 | 17,12 | 2,83 |

- Disputa de memória com a GPU explica pouco: a GPU caiu 64% (7,76 → 2,83 ms) e o trabalho do jogo só 2 ms.
- Sozinha, a Great Bay Coast fica em 60,0 sem nenhum pico nas duas rodadas. As 28 perdas do tour a 60 (e as 40
  com o svc_profile) não se repetem fora do tour: dependem do que veio antes (ela é a 3ª área do roteiro) ou
  oscilam. Uma rodada de cada: falta repetir para afirmar.
- Decisão: parar de caçar a Great Bay Coast; o 60 fica como está.
## Alternativas rejeitadas

- romfs em cache ou assíncrono agora: só encurta o carregamento, não mexe nas perdidas. O `fsdev_read` já faz 1
  IPC direto por leitura (libnx `fs_dev.c`); os 1,8 ms por leitura são do SD.
- Swap interval 2: as perdas vêm do guest, não da cadência.
- Subir o orçamento de blocos (`whole_aot_block_limit_exits` = 93 saídas por passo, ~0,04 ms): não vale.
- FPCR só quando muda: ganho 0 sem VFP nativo (os escopos ficam inativos).
- Modo produto: sem número nem no OoT3D, exige auditoria e invalida o PGO.
- Tirar o `precise` da luz: −2% de código e muda os bits.
- O contador de 90 M pixels do OoT3D (9a4cdb15): soma viewport∩scissor por draw, é limite superior e não mede
  overdraw.

## Em aberto

- Ganho real do item 1 no console, e se a largura 512 passa nos planos de transferência e feedback.
- O que pesa em Pinnacle Rock: falta o tempo por passe (`DkCounter_FragmentShaderInvocations` e timestamps por alvo
  em `gfx_deko3d_device.cpp:481-505`).
- Quantos hashes de LUT o MM3D faz por passo.
