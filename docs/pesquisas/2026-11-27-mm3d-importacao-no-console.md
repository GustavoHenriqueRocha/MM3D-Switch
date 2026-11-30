# MM3D: importação do cartucho no console e zip de instalação sem arquivo do jogo

Data: 2026-11-27 · Título: MM3D (EUR Rev 1) · Commits: 2e0a9321, 8710706e, cbe41a6e, c828897b e o desta nota

## Pergunta

Dá para publicar o port do Majora's Mask 3D como o do OoT3D? A ideia é um zip extraído na raiz do SD.
O jogador copia o dump do próprio cartucho e o console monta o resto no primeiro início. O zip não
pode levar arquivo da Nintendo/Grezzo, layout do dekui/Restoration nem a fonte do Single Screen.
Até aqui o SD do MM3D era montado no PC (`scripts/switch/stage-mm3d.sh`), com `game/romfs.bin`
trocado inteiro pelo `romfs-ptbr.bin`, a `romfs-layer/` vinda do `preparar_camada_ptbr.py` e o
`font_coverage.zip` gerado pelo `fonte_hd_mm3d.py`.

## Fontes

- Importação do OoT3D: `oot3d_rom_import.{h,cpp}`, `oot3d_switch_rom_import.cpp` e
  `oot3d_rom_import_tests.cpp` (NCCH sintético).
- Modelos na `integra-john-2`, só lidos:
  - `tools/oot3d/switch_release.py`: o leitor de NACP veio dele;
  - `oot3d_romfs_mods`: O3RO, com nomes USA -> EUR do OoT3D;
  - `oot3d_switch_network`: download do TopScreen por libcurl.
- Camada do dekui:
  - `titles/mm3d/dekui/setup/prepare_romfs_layer.py` (`transform`);
  - `dekui_gar.py` (`restore_actions`, `stop_map_slides`);
  - `impressoes-ptbr.json`, com `hud_16_9 = false`.
- Fonte HD: `tools/oot3d/ptbr/fonte_hd_mm3d.py` e `qbf_font.py`. O runtime está em
  `oot3d_native_hd_font_runtime.cpp`.
- HD HUD do Restoration:
  - página oficial: https://restoration.zora.re/hd-hud ;
  - arquivo `https://zora.re/dl/mm3d_big_screen_layout_779512b.7z`, do release v1.5.9.
  - O cabeçalho do 7z é codificado. Decodificado com o `lzma` do Python, ele lista
    `romfs/layout/Joker.Main.New.gar`, `Joker.Main.Play.gar` e `Joker.mfpj`, com codec 0x21 (LZMA2).
- Single Screen Experience: https://gamebanana.com/mods/695893 (download 1879915, versão 3.2.2).
  - Zip: sha256 `d07f5ae7…`.
  - `EUR/Emulator/load/mods/0004000000033600/romfs/message/eu/ltn16.qbf`: sha256 `8b83e081…`.
    É a mesma fonte que gerou o `font_coverage.zip` atual.
- Bibliotecas do devkitPro (portlibs): libcurl, libmbedcrypto, libz, libzstd e libminizip.
  libzip vem pelo `_deps` do build. Nenhum decodificador LZMA/7z.

## O que foi feito, com número

1. **Importação** (2e0a9321). O NRO do MM3D aceita o `.3ds`/`.cci` decriptado do EUR Rev 1
   (CTR-P-AJRP, 0004000000125600), receita `mm3d-eur-rev1-6eec27b1`.
   - Gera `code.bin` (5 967 872 B, sha256 `6eec27b1…`), `exheader.bin`, `romfs.bin` (664 428 544 B),
     `exefs/icon`, `exefs/banner` e o manifesto com `exefs_directory`.
   - No host, com o cartucho real: 24,72 s, e todos os arquivos saem byte a byte iguais aos do PC.
   - O USA (0004000000125500) é recusado com uma mensagem que pede o EUR Rev 1. O OoT3D continua com
     as receitas dele: o título vem do produto (`kTitle`), com guarda.
2. **PT-BR como mod** (8710706e). `oot3d_romfs_mod_layers.h` é neutro quanto ao título.
   - Entram as pastas `mods/<nome>/romfs/` por ordem de nome. A camada da tela única vai por último.
     `config/no_romfs_mods` desliga.
   - `romfs_mod.py` extrai os arquivos que mudaram: 102 arquivos, 5 387 464 B (84 `layout/map`,
     10 `layout/EU_Spanish`, 7 `menu/daytelop/eu-es` e o `message/eu/eus.gmsg`).
   - A RomFS original com `mods/ptbr` em camada serve os 2139 arquivos byte a byte iguais aos do
     `romfs-ptbr.bin`.
3. **Camada e fonte no console** (cbe41a6e). `mm3d_console_assets.cpp` porta o `transform`, o
   `restore_actions`, o `stop_map_slides` e o `fonte_hd_mm3d.py`.
   - Entradas e saídas são conferidas pelas impressões; nada é gravado se um hash não bate.
   - O NRO monta `romfs-layer/` a partir de `game/` + mods + `restoration/` (o 7z extraído). Monta
     `font_coverage.zip` a partir de `message/ltn16.gzf` + `singlescreen/*.zip` (ou da `ltn16.qbf`
     solta).
   - O que falta vai para `logs/mm3d_assets.txt`, e o jogo abre sem a peça.
   - No host, num SD simulado com o cartucho importado, o HD HUD v1.5.9 e o SingleScreen 3.2.2:
     - os 6 arquivos da camada têm os SHA-256 do SD;
     - o zip da fonte tem as 7 entradas iguais (196 células, 468 caracteres);
     - tempo: 0,2 s.
4. **Zip** (c828897b). `tools/oot3d/mm3d_switch_release.py` monta `mm3dre-0.1.0-switch.zip`.
   - Conteúdo: NRO, `shadercache/deko3d.pack` (o `deko3d.mm3d-previsto.pack`, 29 181 696 B),
     `resources.o2r`, a `config/` padrão do `stage-mm3d.sh`, `game_language.json` com `es` e
     `mods/ptbr/`.
   - Tamanho: 118 entradas, 298 824 915 B descomprimidos, 101 422 229 B no zip.
   - Prova de que não leva arquivo do jogo: nenhuma entrada tem o SHA-256 de algum dos 2048
     conteúdos distintos da RomFS original ou do `game/` importado, e nenhum caminho é de
     `game/`, dump, RomFS, camada, `restoration/`, `singlescreen/` ou fonte.

## Instalação para o jogador (o que o zip pressupõe)

1. Extrair o zip na raiz do SD.
2. Copiar o dump decriptado do próprio cartucho EUR Rev 1 (`.3ds`/`.cci`) para `switch/mm3dre/`.
3. Opcional: para a tela única com o HD HUD, extrair o `mm3d_big_screen_layout_779512b.7z` em
   `switch/mm3dre/restoration/`.
4. Opcional: para a fonte HD, copiar o zip do Single Screen Experience para `switch/mm3dre/singlescreen/`.
5. Abrir o jogo. A importação mostra o progresso. A camada e a fonte são montadas em seguida.

## Decisão e alternativas rejeitadas

- **Carregador O3RO da integra-john-2 para os mods:** rejeitado. Ele traduz caminhos USA -> EUR do
  OoT3D e grava um overlay no `game/`. As camadas de pasta que o MM3D já tinha leem sob demanda e
  não copiam nada.
- **Levar `romfs-ptbr.bin` ou um patch binário dele no zip:** rejeitado. São 664 MB de arquivo do
  jogo; o mod leva só os 102 arquivos traduzidos.
- **Patch binário (bps/xdelta) da camada do dekui ou dos layouts do Restoration:** rejeitado
  (THIRD_PARTY_NOTICES). As edições são refeitas em código a partir dos arquivos do jogador.
- **Baixar e descompactar o 7z do HD HUD no console:** ficou para depois. O arquivo é LZMA2 e não
  há decodificador no devkitPro. Escrever um (LzmaDec, centenas de linhas) não se paga agora: o
  jogador extrai no PC.
- **Baixar o Single Screen no console, como o OoT3D da integra-john-2:** não entrou. A rede
  (libcurl) não está nesta linha; o jogador copia o zip.
- **USA v1.1:** não suportado. A adaptação USA -> EUR do MM3D (code.bin e RomFS diferentes) não
  existe e não dá para fazer com segurança agora; a recusa é explícita.

## Em aberto

- Nada disto rodou no console. Falta conferir no Switch:
  - a importação do dump (tempo no SD, tela de progresso);
  - a montagem da camada e da fonte (o `rename` de pasta no FS do Horizon);
  - o boot com os mods em camada.
- A NRO (md5 `47b7172e4e7ea1617c168abd9a1f0e12`, 264 250 852 B) foi compilada no Ryzen em 41 etapas
  incrementais. Não foi testada.
- O `deko3d.pack` do zip é o previsto de 23/11. Se o do SD do Gustavo tiver mais shaders coletados,
  troque-o antes de publicar.
- `mods/ptbr` são arquivos do jogo traduzidos (layouts com texturas em PT-BR, `eus.gmsg`). Não são
  iguais a nenhum original, mas são derivados, como o `mods/ptbr` do OoT3D.
- O zip não tem um LEIA-ME com a instalação acima.

## 30/11: rodou no console

- NRO 0c75fa8e (mm3d-tour ca9f92eb, Ryzen) com o SD montado como o jogador montaria: dump
  `mm3d-eur-rev1.3ds` (1 073 741 824 B), `mods/ptbr` (102 arquivos), `restoration/romfs` (HD HUD
  v1.5.9 extraído no PC) e `singlescreen/singlescreen_322.zip`; `game/`, `romfs-layer/` e
  `font_coverage.zip` antigos renomeados para `*.antes-importacao`.
- O Gustavo jogou: "rodou tudo certo o game". O console montou `game/` (`rom_import.json`, receita
  `mm3d-eur-rev1-6eec27b1`), `romfs-layer/` e `font_coverage.zip`.
- `game/code.bin` e `game/exheader.bin` têm o mesmo md5 dos montados no PC (44ff7562, 84e30ace);
  `romfs.bin` 664 428 544 B. O `font_coverage.zip` tem o mesmo tamanho (1 394 553 B) e md5
  diferente (9d0a9f17 contra 24e65a0b): não conferido se é só data dentro do zip.
- O dump fica no SD depois da importação (1 GiB que o jogador pode apagar).
