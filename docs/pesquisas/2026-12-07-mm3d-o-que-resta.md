# O que resta para cortar no MM3D depois da luz desenrolada (07/12/2026)

## Pergunta

Depois do pacote v11 (GPU das 12 pesadas: 24,23 → 19,35 ms a 3x), o Gustavo pediu para "aplicar o máximo de uma
vez". Antes de medir ou mexer, o que já existe pronto, aqui ou fora, para os itens que sobraram: o resto da
iluminação, a textura, Pinnacle Rock, a captura PICA e o romfs?

## Fontes

- Azahar, `src/video_core/shader/generator/glsl_fs_shader_gen.cpp` (master, baixado em 07/12; o checkout em
  `~/oot3d-work/ref/azahar` não tem o `video_core`): `WriteLighting` (l. 497–810), `getLod` (l. 1421), amostragem
  (l. 1714–1790).
- Nosso: `pica_lighting_program.h`, `oot3d_native_pica_fragment_lighting_gen.cpp`, `deko3d_shader_pack.py`;
  pesquisas de 27/11 (captura), 04/12 (levantamento, natives, travadas) e de hoje (limitador e diagnóstico).
- Forks: `john/english` 54ef853c (03/12, já lido em 04/12), `origin/main` 672d13f1 (12/11). Nada novo.
- Web: buscas sobre a iluminação do Azahar, a água do MM3D no Citra e a leitura de romfs no libnx. Nada aproveitável:
  só a documentação da API do libnx e páginas sem relação.
- Compilação com o uam (`/opt/devkitpro/tools/bin/uam -r`), em fragments reais de
  `~/oot3d-work/conv/mm3d-shaders-v3/v8glsl`.

## Conclusão

| item | o que achei | número | aplicável já? |
|---|---|---|---|
| Iluminação desenrolada | o Azahar faz igual: um bloco por luz, gerado em C++ (`for (u32 light_index ...)`, l. 647) | v11: −4,9 ms (medido) | feito |
| `precise` na iluminação | o Azahar não usa. Aqui ele existe para o programa especializado e o uber darem os mesmos bits; nos tours `uber=0` | amostra de 25: 4227 → 4132 bytes (−2%) | sim, no pacote; ganho provável pequeno |
| Resto da iluminação (v11 19,35 contra 17,76 sem luz) | o que sobra são as leituras de LUT; o Azahar lê do mesmo jeito (`texelFetch` + interpolação, l. 1438) | 1,6 ms de teto | nada pronto |
| LOD de textura calculado à mão | o Azahar usa a mesma fórmula (`getLod`, l. 1421): é o LOD do PICA, não é desperdício | trocar pelo do hardware: −4% de código, muda a imagem | não (rejeitado) |
| Mesma textura lida 2 vezes | o Azahar também chama `sampleTexUnitN()` a cada uso | juntar: 4736 → 4672 bytes (−1%) | não vale um tour |
| `byteround` em todo estágio | o Azahar faz igual | — | é exatidão, fica |
| Pinnacle Rock (30,66 ms) | sem fonte externa. As imagens de feedback são pequenas (768x819), e as cópias pela banda dão ~1–2 ms | — | não: falta o tempo por passe (o `gpu_timing` só dá o total; base em `gfx_deko3d_device.cpp:482-532`) |
| Captura PICA (4,8 ms/quadro) | as 6 chaves do John já medidas: −0,26 e −0,16 ms, abaixo do critério | — | não: falta perfil por função |
| romfs na thread do jogo | o John fez o save fora da thread (e054eb71), mas não o romfs; a web não tem nada pronto | 17 travadas, 1431 ms no tour de diagnóstico | não: precisa de desenho (fila em outra thread ou cache) |

- **Pronto para aplicar só há uma coisa: tirar o `precise` da iluminação no pacote.** O ganho provável é pequeno
  (−2% de código). Quebra a igualdade de bits com o programa uber, que só entra quando falta um shader no pacote.
- **O resto precisa de medida antes**: tempo por passe (Pinnacle Rock), perfil da captura e registro das leituras
  do romfs. As três cabem numa NRO e num tour só.

## Alternativas rejeitadas

- LOD de textura pelo hardware: muda a imagem, e o Azahar confirma que a fórmula manual é a do PICA.
- Juntar as leituras de textura repetidas: −1% de código, não paga um tour.
- Modo produto agora: exige auditoria do código traduzido e troca o despacho; invalida o PGO (pesquisa de 23/11).

## Em aberto

- Se tirar o `precise` muda a imagem de forma visível (só os bits finais deveriam mudar).
- Se a iluminação gera código quando o combinador não a lê: o `pica_fs_config` do Azahar não foi baixado.
