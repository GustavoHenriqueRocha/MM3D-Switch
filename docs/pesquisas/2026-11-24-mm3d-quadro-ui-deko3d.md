# Quadro 16:9 da UI do MM3D no deko3d (lado do renderer do d37c62fb)

Data: 2026-11-24 · Título(s): MM3D (OoT3D sem mudança) · Commits: 39ba4ad2 (matemática + teste), o seguinte (backend + guardas)

## Pergunta
Em 16:9 a interface do MM3D sai cortada fora do quadro nativo ("elect File", "ems"). O upstream resolveu no
d37c62fb, no Vulkan. Como portar o lado do renderer para o deko3d sem invalidar o `deko3d.pack` (a chave é o hash
do texto GLSL; o pack do MM3D tem 41 919 estágios)?

## Fontes
- `git show d37c62fb`: `uiFrameExtensionY` no `ResolvePicaRasterCanvas`, `PicaUiFrameContentCanvas`,
  `clip_scale_delta` (offset 8 do bloco de vértice) e `pica_position.xy *= vec2(1.0) + uniforms.clip_scale_delta;`
  no gerador; o adaptador põe o fator 16/15 só em draw cujo viewport é a tela de cima inteira (`IsMm3dTopScreenCanvas`).
- Deko3d hoje: `gfx_deko3d_pica_draw.cpp` usa a política widescreen do GL (`ResolveWidescreenPlacement` +
  `ResolveGlWidescreenPresentedAxis`): UI vai para o quadro nativo centralizado (`Canvas`), recorte preso a ele.
- Pack: `~/oot3d-work/conv/mm3d-shaders-completo/deko3d.mm3d-completo.pack` = 41 919 entradas, 6 vertex e 41 913
  fragment; `~/oot3d-work/bench/mm3d-hud-2/deko3d.pack` = 41 984 (6 vertex). Contado lendo a tabela de entradas
  (campo stage). A chave é por estágio (`ShaderStore::Find(stage, text)`): mudar só o vertex não toca os fragment.
- O texto traduzido (GL 4.3) mantém as linhas âncora: `vert_ec5498476104c169.glsl` (bench oot3d-faltantes) tem
  `    int flip_viewport;` e `    if (uniforms.flip_viewport != 0) pica_position.y = -pica_position.y;`.
- Os 8 bytes depois de `flip_viewport` já saem em zero (`PackVertexUniforms`, `oot3d_native_pica_vulkan_bridge.cpp`).

## Conclusão
- O viewport da UI da tela inteira ganha uma margem inteira de cada lado do quadro nativo de hoje (alvo 512x400
  alargado para 1280x720, escala 2: quadro nativo 26..826, quadro 16:9 -1..853, clip Y 800/854); com o clip Y
  encolhido pela mesma razão a tela nativa cai exatamente nos pixels de hoje e as margens do dekui aparecem.
  Na escala 1,5 e 3 o clip é 15/16 exato (margens 20 e 40 px).
- Recorte parcial do jogo limita conteúdo, que fica nos pixels de hoje: o `PicaUiFrameContentCanvas` do upstream
  vira o recorte de sempre. Recorte ausente ou da tela inteira (no eixo largo) vira o quadro, preso ao alvo.

## Decisão
- Variante do vertex shader só para os draws no quadro (`AddPicaClipScaleDelta`: as duas linhas do gerador do
  upstream, texto igual ao dele), resolvido por identidade do canônico. O vertex de sempre e todos os fragment
  continuam com o mesmo texto: nenhuma das 41 919 entradas do pack muda; entram no máximo 6 entradas novas (os
  variantes dos vertex que a UI usa). Sem o variante no pack o draw volta ao quadro nativo de hoje (nunca fica
  sem vertex) e o texto vai para `logs/deko3d_shaders/vert_<chave>.glsl`, para o `deko3d_shader_pack.py --pack
  <atual> --glsl <faltantes>`.
- O delta vai num segundo upload do bloco de vértice depois do `Prepare` (o reuso de bloco dos outros draws fica
  com o bloco de sempre).
- Liga pelo produto: `ProductPicaUiFrameExtensionY()` = 16/15 com `TRIAEVUM_SWITCH_PRODUCT_MM3D` (o NRO do MM3D
  roda sempre com `--mm3d-single-screen`), 1 no OoT3D, onde nenhum draw resolve o quadro.
- Draw no quadro: domínio Ui, colocação `Canvas` sem `FillTarget`/`CompensateWidening`, viewport 0,0 240|480x400.

## Alternativas rejeitadas
- Linhas no gerador (como o upstream): muda o texto de todo vertex do OoT3D e do MM3D (o pack inteiro de vertex
  refeito e um NRO novo com pack velho fica sem nenhum vertex: tela preta).
- Escalar a projeção nos uniforms `f[]`: depende de achar a matriz em cada programa (heurística).
- Só viewport maior, sem mexer no clip: a geometria das margens está além de |y| = 1 e o clip a corta antes do
  viewport; o deko3d não expõe desligar o clip em x/y (nem o swizzle do viewport escala).
- Ajustar o quadro à saída (o `FitUiPresentation` do upstream, encolhendo a tela em saída mais estreita que 16:9):
  o Switch apresenta sempre em 16:9; fora disso as margens só saem cortadas pelo alvo.
- Ligar pelo plano do adaptador (`plan.UiFrameExtensionY` como o upstream): no Switch os planos são adiados
  (`config/offload_plan` ligado por padrão) e o plano montado substitui o placeholder; o backend decide pelo viewport.

## Em aberto
- Só o console mostra o HUD nas margens e se o variante compila no uam (o host só testa a conta e o texto).
- A camada de RomFS ainda leva o `Joker.Main.New.gar` sem o deslocamento 16:9 (decisão C de 23/11); para ver o
  HUD nas margens é preciso montar a camada com `--hud-16-9`.
- Draws de UI com viewport parcial (fora da tela inteira) continuam no quadro nativo, como no upstream.

## Camada com o HUD em 16:9 (24/11, pedido do Gustavo)

- `preparar_camada_ptbr.py --romfs ~/oot3d-work/conv/mm3d-ptbr/romfs-ptbr.bin --restoration
  ~/oot3d-work/conv/mm3d-ptbr/restoration-v1.5.9-hdhud/layout-x --hud-16-9 --gravar-impressoes
  --impressoes titles/mm3d/dekui/setup/impressoes-ptbr-hud169.json` (impressões próprias; as de
  `impressoes-ptbr.json`, quadro nativo, ficam): 11 arquivos do dekui conferidos; contra a camada do SD só o
  `layout/Joker.Main.New.gar` muda, bbc0f662… → e08af793…, igual ao `output_sha256` do dekui em
  `setup-fingerprints.json`.
- Camada em `~/oot3d-work/conv/mm3d-ptbr/romfs-layer-hud169`. Vai ao SD só com uma NRO que tenha o quadro da UI
  (06aeadaf em diante): com a NRO 4ef3d0e4 a parte do HUD nas margens seria cortada pelo clip.
- `stage-mm3d.sh` não muda: ele já monta qualquer pasta com `--romfs-layer`.
