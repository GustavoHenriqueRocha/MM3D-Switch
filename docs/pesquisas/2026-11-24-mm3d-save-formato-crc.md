# MM3D: formato do save0.bin e o CRC (24/11)

## Pergunta

O Gustavo pediu um save do MM3D já na Cidade do Relógio (para testar desempenho sem passar pela
introdução). Dá para editar o `savedata/save0.bin` do port, e o que o jogo confere?

## Fontes

- Save do console (backup `~/Documentos/backup-switch-mm3d-2026-11-24-1352/save0.bin`, arquivo novo, nome
  "Link") e o da janela de PC (`/root/agentes/conv/mm3d/window/savedata/save0.bin`, outro arquivo novo).
- Layout: `titles/mm3d/restoration/layout.h` (`CommonData`), e o `SaveData` do Project Restoration
  (`leoetlino/project-restoration`, `source/game/common_data.h`).
- CRC: `yellows8/mm3d_re`, `mm3d_savetool.c` (ferramenta de atualizar o CRC do save do MM3D).
- `code.bin` do MM3D: `z_sram.cpp` e a tabela `data:/save0.bin..save2.bin` em 0x6A09A4; a criação de arquivo
  novo em 0x15E728 (zera o campo 0x776C60 = CommonData + 0x1A88 com a constante de 0x6A0164 = 0 e copia a
  cópia 1 para a cópia 2); a tarefa de gravação em 0x18D8F4 (tamanho 0x13618).

## Conclusão

- O arquivo (0x13618 bytes) é o começo do `CommonData` do jogo: `"MJR"` + versão 8 em 0x0, tamanho em 0x4,
  `SaveData` (0x1A88 bytes) em 0x8, uma segunda cópia em 0x1A90, e o `CommonDataSub1` em 0x3518 (entrada
  em 0x3518, data/hora da última gravação em 0x3521).
- Campos do `SaveData` (offset no arquivo): `has_completed_intro` 0x09, dia 0x14, hora 0x20 (0x3FFF = 6h),
  forma 0x26 (4 = humano).
- **CRC**: CRC-16/ARC refletido (polinômio 0xA001), **semente 0x1017**, sobre o arquivo inteiro com o
  `u16` de 0x1A88 zerado; o resultado vai em 0x1A88. Confere nos dois saves conhecidos (0xBF09 e 0x34DA).
  CRC errado: o jogo diz "dados corrompidos" e descarta o arquivo (aconteceu no console às 14:05).
- Só trocar a entrada não basta: com `has_completed_intro` = 0 o jogo vai para a cutscene da abertura.
- Save na cidade: `has_completed_intro` = 1, dia = 1, entrada = 0xD800 (South Clock Town) e o CRC
  recalculado (0x3DF1 para o arquivo do Gustavo).

## Decisão e alternativas

- Editar o save com o CRC certo, mantendo o backup. A cópia 2 (0x1A90) fica como está (no arquivo novo ela
  não é igual à cópia 1: nome em katakana e campo 0x1A88 zerado).
- Rejeitado: força bruta de CRC-16 com sementes 0/0xFFFF e somas/XOR de palavras (nada bateu nos dois
  saves; a semente 0x1017 estava fora da busca). Rejeitado: warp do lab no meio da cutscene da abertura
  (a detecção de "em jogo" aceita a cena de Lost Woods; risco de levar o estado da cutscene).

## Em aberto

- Se o save editado carrega no console sem efeito colateral (o estado "introdução pulada" não existe no jogo
  normal: Link humano, sem ocarina).
