# Ports de Xbox 360 no Switch: o que dá para aproveitar (26/11)

## Pergunta
Saíram vários ports de Xbox 360 para o Switch (pedido do Gustavo, 26/11). Quais são, e o que deles serve ao
MM3D, ao OoT3D e ao DS2? Só leitura: nada compilado nem rodado.

## Fontes
- Busca na web e `gh search repos renut deko3d` (26/11). Todos os repositórios são de 15/10 a 26/11, GPL-3.0
  (o Guardian Heroes está sem licença declarada) e não trazem dados do jogo. Base comum: o ReXGlue SDK
  (rexglue/rexglue-sdk, Tom Clay sobre o Xenia), que recompila o PowerPC para C++.
- Lidos por inteiro:
  - Thorhax/Thorhax-deko3d-reference b7e298f9: README, `docs/01-deko3d-case-study.md` §6–8 e
    `docs/03-game-side-cpu-lessons.md`;
  - ChanseyIsTheBest/renut-nx bfa19fd9: README e `docs/four-core-mode.md`;
  - hazevauks/MajulaRecomp 42872ca0: o começo do README.
- Os nossos: `2026-11-25-mm3d-melhorias-outros-ports.md` (item 12, o núcleo 3) e
  `docs/SWITCH_PESQUISA_2026-10-17.md:11`.

## Ports encontrados
Os repositórios se dividem em três famílias.

- **reNut no deko3d.** É o renderer em nível de Direct3D do masterspike52, levado ao deko3d pelo
  ChanseyIsTheBest e usado pelos outros com a permissão do autor.
  - Do ChanseyIsTheBest:
    - renut-nx (Banjo-Kazooie: Nuts & Bolts);
    - sa2-nx (a base de quase todos);
    - blur-nx, sasrt-nx, culdcept-nx;
    - os XBLA nights-nx, peggle1-nx, bejeweled3-nx, zuma-nx, zumasrevenge-nx, feedingfrenzy-nx, feedingfrenzy2-nx,
      keflings-nx, bangaio-nx e ketsui-nx.
  - De outros autores:
    - Thorhax: mk9-nx, scudrace-nx e usf4-nx;
    - tuancapoo/mgr-nx-deko (Metal Gear Rising);
    - malinkin-s/naruto-rise-of-a-ninja-nx;
    - nxoblivion/NXOblivion (Oblivion);
    - VasilkovND/ds1-nx (Dead Space);
    - nx-mod/xbox360-nx (NFS Most Wanted e Halo 3, este em andamento).
- **Vulkan no NVK.**
  - fungalspores/prototype-switch;
  - XDASCATX/DS2_switch e KostinKD/ds2scholar-nx (Dark Souls II);
  - hazevauks/MajulaRecomp (DS2, sobre o sa2-nx fdd6f14 com o NVK do nfsmw-nx);
  - ramonDias07/LP3-nx (Lost Planet 3, ainda não jogável).
- **Outros.** UnleashedRecomp-NX e MarathonRecomp NX (Sonic) e rashevskyv/guardian-heroes-recomp-public
  (60 fps estáveis no console, segundo o tópico do GBAtemp).

## O que serve para nós, em ordem

| # | Técnica | Fonte | Número da fonte | Para nós |
|---|---|---|---|---|
| 1 | **Quarto núcleo sem NSP**. O jogador cria o forwarder no Sphaira (X, Install Forwarder, Address Space 39-bit). A própria NRO calcula o program id do forwarder (os 8 primeiros bytes do SHA-256 do caminho escrito duas vezes, `05…000` ou `01…000`) e grava `sdmc:/atmosphere/contents/<id>/exefs/main.npdm` com CPU 0–3. Na segunda vez que o jogo abre, a máscara já vem 0xF. Os núcleos 0–2 ficam com o jogo; no núcleo 3 vão o áudio, o mixer, o XMA e as compilações de shader. Um `--wrap=svcSetThreadCoreMask` tira o núcleo 3 das máscaras com mais de um núcleo. | renut-nx `docs/four-core-mode.md`, vindo do NetherSX2_nx f33e41e (MIT) | as threads movidas custam ~0,4 núcleo; o núcleo 3 tem ~55% livre (estimativa do autor) | MM3D e OoT3D. É o item 12 de 25/11, que estava "M (exige forwarder ou NSP)": agora o caminho é concreto e não precisa de NSP. O MM3D passa de 33,3 ms de guest, e tirar o áudio e as compilações dos núcleos 0–2 dá folga a eles. |
| 2 | **Loop de espera do guest gira e trava os outros no Horizon**. Entre threads de mesma prioridade o Horizon só troca quando uma cede ou a cada 10 ms. A correção é ceder com `svcSleepThread(YieldType_WithCoreMigration)` ou dormir numa variável de condição. O limitador de quadro do jogo também passou a dormir e só gira no último 1 ms. | Thorhax 03 §1–2 | luta a 10–12 fps → 60 travado; thread principal 81 → 54% de núcleo; CPU 235 → ~205% | MM3D: procurar no svc_profile ou no perfil uma thread a 100% numa função minúscula. Sem número nosso ainda. |
| 3 | **Texturas lineares estáveis**. Depois de 60 conferências iguais, a textura passa a ter hash amostrado em todo quadro e hash completo a cada 16 quadros, escalonado por endereço. Qualquer mudança a devolve ao hash completo. | Thorhax 01 §6 | 11,3 → 0,7 GB de hash a cada 10 s; render thread 6,4 → 2,8 ms | Só se o perfil mostrar o hash de textura ou de vértice pesando na captura (o `pica_capture_ms` é 1,8–2,7 ms). O risco é uma escrita de CPU aparecer até 16 quadros atrasada. |
| 4 | **Entrada tardia contando a folga do limitador**. A leitura do controle atrasa pela menor folga dos últimos 16 quadros, com margem. | Thorhax 01 §7 | entrada → tela 34 → 31 ms, 0 quadros perdidos em 150 s | Depois do desempenho; o MM3D está a 30 fps sem folga. |
| 5 | **Instalador no navegador**. Gera os shaders e o pacote a partir do jogo do próprio jogador, sem enviar nada, com cada resultado fixado por SHA-256. A NRO só leva o que o jogo gera em tempo de execução. | renut-nx-webinstaller; Thorhax 04 | — | Distribuir OoT3D e MM3D sem derivados no repo público (a regra do TriAevum-Switch). |
| 6 | **Compilação que um draw espera passa na frente do pré-aquecimento**. | Thorhax 01 §6 | ganho pequeno; some o pior caso | Conferir se a nossa fila de compilação do deko3d é FIFO. |
| 7 | **Armadilhas do console**. Um depth target menor que o color target corta o draw no Maxwell, e o Ryujinx não mostra. Antes de comparar renderers, prove que cada um desenha (print + contagem de draws no quadro apresentado): o "NVK mais rápido" deles não desenhava nada. | Thorhax 01 §5 e §8 | — | Já aprendemos o segundo no DS2 (tela preta sem `.dkp`, 19/11). |
| 8 | **SD**. Indexar as pastas graváveis pela listagem (`fsDirRead`), sem `stat` por arquivo, e truncar o arquivo existente em vez de apagar e criar. | Thorhax 03 §4 | montagem 216–570 → 5–6 ms; escrita 18–31 → 9–23 ms | Só se houver pico na hora de salvar (hitches.txt). |

## Conferência com o MM3D (pedido "aplicar as mudanças", 26/11)
Antes de mexer no código, conferi os números do MM3D no `~/oot3d-work/bench/mm3d-listprof-tour/perf.txt`
(NRO 7a557100, 2042 linhas `threads:`):
- `game_cpu` chega a 99,8%. Na sessão do tour fica em ~93%, e é a thread do jogo, sozinha no núcleo 0.
- No núcleo 2, `render_cpu` fica entre 16 e 17%.
- No núcleo 1, `plan_cpu` fica em ~19%, mais `audio_cpu` e `sdl_audio_cpu`, que somadas chegam a 2,8% no máximo.
- `service_cpu` chega a 0,3% no máximo.
- `capture_hash_kb` vai até 15 KB por quadro, e `hitch_shader` fica em 0 em todo o arquivo.

Conclusão: nenhuma das técnicas resolve o limite de hoje, que é a thread do jogo ocupando o núcleo 0.
- **Item 1:** os núcleos 1 e 2 já passam ~80% do tempo ociosos. Pôr áudio e serviços no núcleo 3 tira menos de
  3% de um núcleo que já sobra. A lição dos 0,4 núcleo do Banjo não vale aqui: o áudio do MM3D é HLE e barato.
  Também não é preciso escrever NPDM: o Sphaira faz forwarder de 3 ou 4 núcleos desde 204fddee (13/08,
  `npdm_kernel_flags` em `source/owo.cpp`, HEAD 85249671), e o "core launch" (`prepare_core_launch`) abre a NRO
  com 4 núcleos sem forwarder.
- **Item 2:** as threads do guest rodam no nosso escalonador, dentro da thread do jogo, e não como threads do
  Horizon. A falta de fatia de tempo entre prioridades iguais não as atinge. Um laço de espera do guest
  apareceria como custo no perfil do guest, não como fome entre threads.
- **Itens 3 e 6:** o hash da captura é pequeno e não há pico de shader.

Decisão: **nada aplicado no código**. O núcleo 3 só passa a valer se um trabalho sair da thread do jogo e os
núcleos 1 e 2 lotarem. Hoje, o que tira trabalho dessa thread é o percurso rápido da lista (NRO d46d79f1,
esperando o tour).

## DS2
Há mais dois ports do DS2: o MajulaRecomp e o DS2_switch, ambos no NVK. Ninguém pôs o DS2 no reNut. No USF4, o
reNut ganhou mais na render thread (18,6 → 2,8 ms) do que na GPU (9,3 → 8,4 ms a 720p). O nosso DS2 é limitado
pela GPU (36,4 ms, 19/11), então trocar o renderer pelo reNut não fecha os 30 fps, e a decisão de pausa continua.

## Alternativas rejeitadas
- **Copiar o código do reNut ou do sa2-nx para o TriAevum.** São renderers de Direct3D, e o nosso frontend é PICA.
  Além disso são GPL-3.0: entra a ideia, com crédito, não o arquivo.
- **Pacotes em LZ4, música em Opus e vídeo em H.265.** Servem para encolher a instalação de um jogo de DVD; o
  MM3D não tem esse problema.

## Em aberto
- O item 1 volta se o MM3D passar a dividir o trabalho do jogo em mais threads e lotar os núcleos 1 e 2.
- Ver se o Sphaira do console tem a opção de 4 núcleos (1.0.1 ou mais nova). Não conferido: o FTP está fora.
