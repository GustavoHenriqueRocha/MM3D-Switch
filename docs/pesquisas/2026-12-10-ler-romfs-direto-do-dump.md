# Ler a RomFS direto do dump, sem o game/romfs.bin

Data: 2026-12-10 · Títulos: MM3D (EUR Rev 1) e OoT3D · Base: MM3D-Switch f325e4e0

## Pergunta

O Longshot 4.0 baixou a saída do build de 26 GB para 1,6 GB lendo os dados direto do arquivo original
(guia-port-switch, catálogo, 26cc4ec). Isso vale para nós? O Gustavo pediu para verificar em 10/12.

## Fontes

- `oot3d_rom_import.cpp`: a importação no primeiro início (724de6e8, 08/11; MM3D em 2e0a9321).
  - Copia a RomFS do dump para `game/romfs.bin` em blocos (linhas 1480–1520).
  - O dump fica no SD por padrão (botão A); o Y apaga.
  - Receitas: OoT3D USA → EUR com `Adaptation::UsaToEur`, que aplica 5 tabelas de patch na RomFS (linhas 1056–1060).
    OoT3D EUR e MM3D EUR Rev 1 usam `Adaptation::None`, uma cópia byte a byte.
- `oot3d_native_a32_process_image.cpp:111–148`: o manifesto do processo já aponta a RomFS por caminho,
  tamanho do arquivo, deslocamento e tamanho (`romfs_image_path`, `romfs_image_file_size`,
  `romfs_service_offset`, `romfs_service_size`). O arquivo pode ser qualquer um, desde que o tamanho bata.
- `mm3d_switch_console_assets.cpp:73`: a camada do dekui e a fonte HD leem `game/romfs.bin` pelo caminho fixo.
- Tamanhos medidos no notebook:
  - dump do MM3D: 1 073 741 824 B;
  - `romfs.bin` do MM3D: 664 428 544 B (`conv/sd-mm3d`);
  - `romfs.bin` do OoT3D: 473 522 176 B (`sd/`).

## Conclusão

- Com o dump mantido (o padrão), o SD guarda a RomFS duas vezes: no MM3D são 664 MB a mais.
  O ganho possível é esse espaço e a cópia do primeiro início. O jogo lê a RomFS por deslocamento dos dois
  jeitos, então não se espera ganho de fps (inferência, não medido).
- Nas receitas `Adaptation::None` (MM3D EUR Rev 1 e OoT3D EUR), o runtime já aceita ler do dump:
  bastaria o manifesto apontar para o `.3ds`, com o deslocamento da RomFS no dump + 0x1000. Isso não foi testado.
- No OoT3D USA, que é o dump do Gustavo, não dá direto: a RomFS EUR é o dump com patches. Seria preciso uma
  camada que sobreponha os patches na leitura.
- Quem escolhe Y apaga o dump e já não tem duplicata: para essa pessoa, não há ganho.

## Decisão e alternativas

Nada foi implementado; a decisão é do Gustavo. Se for adiante, a ordem mais barata é:

1. MM3D EUR: importação grava só o manifesto apontando para o dump (code.bin e exheader continuam extraídos:
   ~6 MB) e o `mm3d_switch_console_assets` lê pelo manifesto.
2. Apagar o dump passa a apagar o jogo: a tela do Y precisa mudar ou sumir.
3. OoT3D USA só com a camada de patches.

## Em aberto

- Tempo de leitura do `.3ds` contra o `romfs.bin` no SD do Switch Lite: não medido.
- Se o dump renomeado ou trocado de lugar é detectado (hoje o recibo usa `Stamp(plan.Input)`).
