# Índice de sintomas

Comece pelo que você tem na mão: o texto de uma linha do log ou o que aparece na tela. Procure aqui
(`grep -i '<texto>' docs/sintomas.md`) e siga o link: ele leva à pesquisa, à armadilha ou ao commit que
explica a causa e a correção. Este arquivo só aponta, não repete o detalhe.

Formato de cada entrada: **sintoma** → causa em poucas palavras → onde ver. O texto literal do log vai
entre crases. `tests/switch/test_sintomas.py` confere os links e o formato.

Outros índices, que continuam valendo:
- bug já corrigido, com arquivo e teste: `python3 tests/switch/test_bug_guards.py --list | grep -i <palavra>`;
- armadilhas do ambiente (build, Ryzen, rede, notebook): [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas).

## Console: crash e travamento

- **Crash com `Function not implemented` (p6x)** → `std::thread::detach()` sem `pthread_detach` na newlib do devkitA64 → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **Exceção C++ aborta o jogo no Switch** → `-ffast-math` na ligação tira o terminador do `.eh_frame` → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **Corrupção de memória com o deko3d (p6d–p6j)** → `dkCmdBufBindVtxBuffers` do deko3d 0.5.0 grava uma palavra além do reservado → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **O mesmo erro aparece em todo tour no `perf.txt` ou no `hang.txt`** → os dois acumulam sessões; a linha pode ser antiga → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **FTP do Sphaira some durante o teste** → ele fecha com o jogo aberto → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **Depois de uma canção nova o HUD some, o ícone B fica em cima do A e o pause não abre** → mecanismos no TopScreen confirmados, gatilho não → [pesquisa](pesquisas/2026-11-06-song-of-time-hud-pause.md)

## Imagem

- **Queda a 11 fps com GPU de 40–119 ms/quadro (Din's Fire, áreas MQ, morte do Link no MM3D)** → shader fora do `deko3d.pack` cai no programa uber → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **HUD com ícones soltos depois do PT-BR** → atlas do TopScreen 3.0 não casa com o romfs redesenhado → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **Tael escura no MM3D** → textura que lê a imagem que a GPU acabou de desenhar, no deko3d → [pesquisa](pesquisas/2026-11-24-mm3d-tael-texturas-da-gpu-deko3d.md)
- **SM3DL sem chão e sem céu (tela cinza por cima)** → depth do Vulkan sem stencil, e a sombra do jogo é por volume de stencil → [pesquisa](pesquisas/2026-11-06-sm3dl-stencil-sombra.md)
- **MK7 com tela preta e 100 mil draws** → a tela de cima é um carregamento desenhado pela CPU na FCRAM → [pesquisa](pesquisas/2026-11-10-mk7-janela-preta.md)

## Títulos do conversor: parado no boot

- **`TRIAEVUM_FS_REQUEST_UNSERVED ... reason=unsupported-fs-command`** → comando de `fs:USER` que o host não atende (OpenDirectory, CreateDirectory) → [OpenDirectory](pesquisas/2026-11-05-sm3dl-opendirectory.md), [CreateDirectory](pesquisas/2026-11-10-mk7-carregamento.md)
- **MK7 parado no "carregamento"** → o jogo espera o botão A; com A ele cria o save → [pesquisa](pesquisas/2026-11-10-mk7-carregamento.md)
- **Título sem draws (MK7: 12 draws em 600 vblanks)** → falta `--complete-gpu-work`; a thread principal espera uma fila sem leitor → [pesquisa](pesquisas/2026-11-10-mk7-zero-draws.md)
- **SM3DL parado no logo amarelo** → várias travas em sequência, uma aparece depois da outra → [pesquisa](pesquisas/2026-11-05-sm3dl-logo.md)
- **SM3DL parado no applet 0x402 (seletor de Mii)** → cinco travas no APT e no kernel, nenhuma no jogo → [pesquisa](pesquisas/2026-11-05-sm3dl-seletor-mii.md)
- **SM3DL cai em vblanks diferentes com a apresentação paralela** → `SetPinnedPicaTextureCopies` fixava só as versões já registradas → [pesquisa](pesquisas/2026-11-06-sm3dl-o1-pins-copia.md)
- **MK7 cai ao entrar na corrida** → display transfer com `block_32` (flags `0x12200`) recusada → [pesquisa](pesquisas/2026-11-10-mk7-corrida-e-saves.md)

## Desempenho

- **Uma versão parece pior que a outra** → rodadas em clocks diferentes, ou tour sem save → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas), [pesquisa](pesquisas/2026-11-30-mm3d-piora-c29fa667.md)
- **Tour com fps mínimo < 20 e `pacer_oversleep_max_ms` enorme** → o console foi suspenso no meio da rodada → [pesquisa](pesquisas/2026-11-30-mm3d-piora-c29fa667.md)
- **MM3D a 19 fps com os sítios do Restoration/dekui ligados** → ~232 saídas do AOT por exceção por quadro, não a lógica → [pesquisa](pesquisas/2026-11-24-mm3d-desempenho-sitios.md)
- **SM3DL a 1/3 da velocidade na janela do PC** → build -O0; a -O1 sobe para ~53 vblanks/s → [pesquisa](pesquisas/2026-11-06-sm3dl-o1-pins-copia.md)

## Saves

- **`a partial write reached save00.bin before Flush/Close (not atomic)`** → escrita no lugar, sem diário → [pesquisa](pesquisas/2026-11-05-saves-seguros.md)
- **`legacy save answered NotFormatted (the game would format it)`** → save antigo sem `.format`; o jogo formataria a pasta → [pesquisa](pesquisas/2026-11-05-saves-seguros.md)

## Build

- **`aarch64-none-elf-g++: fatal error: Killed signal terminated program lto1` no link LTO do MM3D** → o `/tmp` do WSL é tmpfs na RAM e as partições do LTO contam como memória (antes disso, um fork de ~2,4 GB por job: commit 811643a2) → `TMPDIR` no disco, [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas); commit 1df709f0 (branch mm3d-lto, `docs/pesquisas/2026-12-02-mm3d-lto.md` lá)
- **`environment variable 'DEVKITPRO' not defined` só no link** → ninja chamado por ssh sem o ambiente do script de build → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
- **Build "rápido" virou centenas de etapas** → `.ninja_log`/`.ninja_deps` apagados, ou `rsync -a` levando o mtime do checkout → [CLAUDE.md](../CLAUDE.md#armadilhas-conhecidas)
