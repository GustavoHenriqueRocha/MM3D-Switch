# MM3D: o que aproveitar do upstream e de outros ports (24/11)

## Pergunta

O Gustavo perguntou se alguém mais faz um port como o nosso e pediu para ver o que serve para cá. Problemas
nossos abertos: desempenho no Switch, tela-título sem 16:9, UI cortada fora do quadro nativo, Tael escura.

## Fontes

Agente de pesquisa (só leitura, `gh api` e `git` no remoto `origin` = coccofresco/TriAevum), conferido:
cada SHA do upstream existe (`git log -1`), e `git grep 'PlanPicaTiledTransferResult\|RenderTargetCapture\|uiFrameExtensionY\|clip_scale_delta\|TRIAEVUM_A32_SPIKE_BLOCKS' HEAD -- ':!docs'`
no nosso 5a18bd38 volta vazio. Repos: Volpe34/MM3D-PC, tgacquin/mm3d-dekui, OTPR26/Ocarina-ReTuned,
OTPR26/DekUI-Fork, JohnUzoka/TriAevum-Switch.

## Conclusão

Quem mais porta: Volpe34/MM3D-PC (MM3D no runtime do TriAevum, só PC, desde 13/10); Ocarina-ReTuned (fork do
TriAevum, OoT3D, Switch "testado só em emulação" no README, v0.7.2 de 20/11); o fork do John (OoT3D no Switch,
0.2.8-test.4 de 21/11). MM3D no Switch: nenhum outro encontrado (dekui #35: o autor não vai portar).

Úteis e que não temos (CONFIRMADO = commit lido e símbolo ausente aqui):
1. Tael/rastro escuro: upstream 1757f77c (09/10) "GPU-produced surfaces for tiled transfers and sampled
   colour targets": a abertura do MM3D faz DisplayTransfer para textura e bloom em ping-pong; sem isso a
   leitura pega memória que a GPU não escreveu ("no trail, no glow"). Complemento b43f76a2. É Vulkan: para
   nós é portar a ideia para o deko3d. CONFIRMADO.
2. UI cortada: upstream d37c62fb, lado do renderer (`uiFrameExtensionY`, `clip_scale_delta` no uniform,
   tesoura remapeada). Temos só o lado do guest (`mm3d_ui_composition.h`). CONFIRMADO.
3. Tela-título: o dekui não alarga pelo frustum; comprime o clip Y por 15/16 em todo desenho de viewport de
   cima, com exceções por hash de shader (`TransitionOverlay`, lentes). Hipótese (não verificada): por isso a
   tela-título alarga lá. PARCIAL.
4. Desempenho: `TRIAEVUM_A32_SPIKE_BLOCKS` (8c28694b, blocos mais quentes de um quadro com pico). A correção
   que ele achou (free list do heap no host, 3fcb27ca) foi revertida em 5cd7a9d1: não refazer. CONFIRMADO.
5. Modo produto: 892d6656 e a3f82701 (despacho de produto do MM3D, inclui MainScreen_Init 0x00599E90 pela
   vtable) são a referência para ligar o nosso. cc98b269 (saída retomável) resolvemos por outro caminho
   (423531b0). CONFIRMADO.
6. MM3D-PC fc4d8f6d (v0.1.9): ReadFast/WriteFast raros em `noinline,cold`; VFP com float do host quando
   exato (só x86); thread de lógica opcional. Sem números na fonte. CONFIRMADO (commit), ganho SEM SUPORTE.
7. Tour: catálogo de warp do MM3D do upstream (dc869883, 3a1fa0ea, e7d5ed9b, a311832e, ccf4cba5), com 15
   destinos que derrubam o MM3D recusados. CONFIRMADO, não temos.

Sem novidade: mm3d-dekui desde 20/11 só mudou README; DekUI-Fork é emulador (Azahar); o hash de conteúdo de
textura do Ocarina-ReTuned (184 → 33 ms em emulador) já temos (`NativeContentHashAvailable`).

## Decisão e alternativas

- Nada aplicado ainda. Candidatos por problema: Tael → 1757f77c; UI → d37c62fb; modo produto → 892d6656.
- Rejeitado: free list do heap no host (revertido no upstream).

## Em aberto

- Não lidos: thread de lógica e a32_memory.cpp do MM3D-PC; diff completo de 892d6656; backend deko do
  Ocarina-ReTuned por inteiro.
