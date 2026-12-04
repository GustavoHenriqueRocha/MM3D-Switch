# MM3D: o que ainda dá para aplicar (levantamento de 04/12)

Data: 2026-12-04 · Título: MM3D (EUR) no Switch Lite, CPU 1785 / GPU 614 · Commits: só leitura (nada compilado)

## Pergunta

Refazer o levantamento de 25/11 (`2026-11-25-mm3d-melhorias-outros-ports.md`) com o cenário de hoje. Desde lá entraram
o percurso rápido da lista, o fill no lugar, a fastmem com PGO novo e as natives (aguardando PGO). Foram rejeitados o
VFP nativo com pilha enxuta (+61% de guest), o ZCULL (sem ganho) e o LTO (`2026-12-02-mm3d-lto.md`). O que sobra, de
fora e de casa? E o que mexe nos shards, que invalida o PGO, deveria entrar antes da coleta das natives (NRO 1eaba055
já no Switch, tour ainda não rodado)?

## Fontes

- Dois agentes de leitura, cujas alegações principais conferi por amostra:
  - tour das 6 chaves nunca rodado: `~/oot3d-work/chaves6-02-12.log`, 0 B;
  - `sparse_block_entries` e `wrap=malloc` ausentes no `mm3d/mm3d-pacote`;
  - swap interval fixo em 1: `gfx_deko3d_device.cpp:284`;
  - um bloco de memória por textura: `gfx_deko3d_pica_resources.cpp:227`;
  - FPCR escrito sem comparar: `oot3d_guest_fp_environment.h:47-48`;
  - commits do John e054eb71, f548fec1, e5ae18ae e 7e0d1c56 existem em `john/english`.
- **Base de tempo:** controle `~/oot3d-work/bench/mm3d-zcull-v9-pesadas-1`, NRO 0081f734, 12 áreas pesadas, roteiro 99667373.
- **Ports de fora:** passada completa em 04/12, com HEADs no catálogo do guia (guia-port-switch a076930, cap. 14):
  - mudaram desde 25/11: o John (english 54ef853c, 248 commits, quase todos de tela dividida) e o Dusk (e3a88dbe,
    só compatibilidade de mods);
  - parados: upstream, MM3D-PC, Ocarina-ReTuned, dekui, mm3dr, SwitchWaker(HD), DS2, nfsmw, reNut e mesa-switch
    (este só com correção de timestamp que já temos);
  - novos: Producdevity/ctr-recomp (2bc3c958) e Spawnn-7/Mgrr-nx (72374152).

## Onde vai o tempo hoje (controle, uma rodada)

- **Quadro:** 29,6 fps, p10 29,0.
- **Thread do jogo:** guest 22,90 ms; captura PICA dentro do guest 3,34 ms/quadro (125 draws, chaves de snapshot
  desligadas); `present` 9,19; `pica_submit` 6,11.
- **Fora da thread do jogo:** `plan_worker` 7,36 ms, render thread 4,37 ms.
- **GPU:** busy médio 21,46 ms, máx 41,5.
- **Áreas:** nenhuma passa de 33,3 ms na média; as maiores são Great Bay 26,76, Zora Cape 26,68 e Snowhead 26,35.
  O máximo por janela passa: Pinnacle Rock 36,65 (4 perdidos), Snowhead 34,52, Stone Tower 34,42, Ikana Canyon 34,12.
- **Atrasos:** a maior parte é de lógica (13 de 17 no `hitches.txt` do controle, contados a partir do quadro 1500).
  PARCIAL: o corte ainda pega carregamentos.
- **SVCs:** o último `svc_profile` é de 27/11, antes da fastmem: SubmitCommandList 4,01 ms e romfs Read 0,31 ms/quadro
  (~1,6 ms por chamada síncrona).

## Conclusão

**Nenhum candidato que mexe nos shards justifica segurar a coleta das natives.** Os quatro que existem estão abaixo:
nenhum tem número no console, e o maior pede um censo próprio do MM3D. A coleta segue agora. Eles vão juntos numa
rodada 2 de PGO, cada um medido no host antes.

Os ganhos mais prováveis agora estão **fora dos shards** e não invalidam o PGO. Ordem, por ganho esperado ÷ custo:

| # | Item | Fonte | Gargalo | Custo | Número da fonte | Selo |
|---|---|---|---|---|---|---|
| 1 | Tour das 6 chaves de captura (LRU, snapshots, `plan_*`) a 614, em grupos e depois uma a uma: só `config/`, sem build | nossas, do John (41e59846…c29fa667) | captura 3,34 ms/quadro | P (só tours) | John, OoT3D no console (66272733): snapshots −0,5 a −0,7 ms; plano 90–110 → 64–78 µs/draw. MM3D só medido a GPU 922, todas juntas: frontend 4,411 → 3,970 | CONFIRMADO |
| 2 | Tour com `svc_profile` na NRO nova | nossa (63098937) | medida | P | sem número desde a fastmem | CONFIRMADO |
| 3 | Arena de textura: blocos de 16 MiB no lugar de um `dkMemBlockCreate` por textura | John e5ae18ae | render thread nos picos de entrada de área | M | OoT3D: ~0,9 ms por criação, 54 blocos = 46 ms | CONFIRMADO que falta; ganho no MM3D PARCIAL |
| 4 | Pré-decodificação que esquece o despejado (hoje o `mSeen` só esvazia em 16384, `pica_texture_predecode.h:185`) | John e5ae18ae, 7e0d1c56 | render thread | P–M | ~6 ms por textura redecodificada | CONFIRMADO |
| 5 | Diagnóstico de travadas `logs/stalls.txt`, depois save fora da thread e leitura de romfs assíncrona | John f548fec1, e054eb71; nosso svc_profile | atrasos de lógica (picos acima de 33,3) | M | OoT3D: 73–106 ms por quadro ao salvar; romfs ~1,6 ms por leitura | PARCIAL (save no MM3D não medido) |
| 6 | Swap interval 2 em 30 fps puro | SwitchWakerHD, Dusk (25/11) | pacing: 88 repetições e 9 nunca mostrados no controle | P | SwitchWakerHD: quadros de 1 vblank 0–9 → 0 | PARCIAL |
| 7 | malloc direto (`_malloc_r` sem `memalign(32)`) e wake quieto (`notify_one` só se o outro lado dorme) | Dusk | CPU do host, passagem jogo↔render | P–M | "+2 a +9 fps" no Dusk, junto com outras mudanças | PARCIAL |

**Rodada 2 de PGO (invalidam; entram juntos, cada um medido no host antes):**

| Item | Fonte | Número | Selo |
|---|---|---|---|
| `--sparse-block-entries` com censo do MM3D (2566 blocos de sítio) | nosso OoT3D f063c4f0, 25b448b2 | estático nos 4 shards quentes do OoT3D: instruções −14,3%, stores −22,2% | CONFIRMADO |
| FPCR só escrito quando muda | Mgrr-nx `context.h:188-190` | sem número; ataca a hipótese dos +61% do VFP nativo | PARCIAL |
| Mais natives: Mtx3x3 0x0061C230, upload de uniforms, MeshCommandPacket_Submit | perfil de 25/11 | Mtx3x3 0,199 ms bruto | PARCIAL |
| `-mearly-ra=none` e `-fipa-pta` nos shards | Mgrr-nx `app/CMakeLists.txt:254,265` | sem número | PARCIAL |

**Qualidade, quando der:**
- conferir o clamp-to-border em três pontos que o tour não cobre: 5h35 (troca de dia), nascer do sol e pegar a
  ocarina. Fontes: upstream #177 e #182; no PC o jogo cai, aqui vira clamp-to-edge;
- filtro Linear/Nearest no menu (John af61bde5).

## Alternativas rejeitadas

- Segurar a coleta das natives para a rodada 2: nenhum item dela tem número no console, e o maior (sparse) pede censo novo.
- Núcleo 3 (item 12 de 25/11): os núcleos 1 e 2 estão ~80% ociosos e só o 0 lota (81964ec0).
- Checagem de página agrupada e `preserve_most` do ctr-recomp: a fastmem já cobre o primeiro, e o `preserve_most`
  só existe no Clang, enquanto os shards são GCC. Licença GPL-3.0: só ideia.
- Repetir o LTO, o ZCULL ou o VFP nativo antes da rodada 2: já medidos e rejeitados.

## Em aberto

- Se o MM3D tem thread que pede o processor 1 (pré-requisito do segundo núcleo, item 9 de 25/11).
- Se o MM3D faz read-back de cópia de textura (item 13 de 25/11).
- A fastmem só foi medida contra uma base em outro clock (691): falta um número limpo dela isolada.
- Limitador do upstream (item 11), GuestStepWorker do MM3D-PC (17) e modo produto (18): sem mudança, por último.
