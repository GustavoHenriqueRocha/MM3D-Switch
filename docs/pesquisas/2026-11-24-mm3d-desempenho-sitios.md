# Desempenho do MM3D com os sítios do Restoration/dekui ligados (24/11)

## Pergunta

Depois de 82196ac5 (o whole-AOT passa a voltar ao despachante nos sítios, e o HUD funciona), o Gustavo
viu o jogo mais lento no Switch. Quanto custou, e de onde vem?

## Fontes

- `perf.txt` do console (`~/oot3d-work/bench/mm3d-hud-1/`), `tools/oot3d/perf_report.py --session N`:
  sessão 12 (NRO 73ddd4f7, com as saídas) contra as sessões 8 a 11 (NROs anteriores).
- Janela de PC no Ryzen (`build_title_window.sh`, demo da tela-título sem entrada, 240 s, llvmpipe),
  métrica `benchmark_window.pre_backend_cpu.guest_seconds / run_frames` do `summary.json`.
- Medidas temporárias (não commitadas): tempo do lançamento até a consulta do despachante
  (`steady_clock` no gancho e em `Mm3dGuestPatches::Execute`) e contagem de saídas por PC.
- Código: `Oot3dAotEnterBlock`/`Oot3dAotEnterBlockSlow` (`oot3d_native_whole_aot_runtime.h`), o C++
  gerado (`/root/agentes/conv/mm3d/cpp`, shard 222 em volta de `block_00106740`), `Mm3dGuestPatchSite`
  (`Observer`, `ProductPcs`), `apply_guest_overrides.py` (prólogo de bloco do OoT3D).

## Conclusão

- Switch: guest de ~16 ms para **40,7 ms/quadro**, fps de ~29 para **19,1** (sessão 12, 19,5 min).
- PC, três rodadas iguais: A sem saídas **33,84 ms**; B com saídas **38,84**; C com saídas e todo sítio
  recusando sem rodar nada **38,62**. O custo é a saída, não a lógica do Restoration/dekui.
- Por saída: lançar e pegar a exceção **4,6 µs** (média de 640 mil); o resto (~16 µs no PC) é a pilha
  C++ das funções que chamaram, descartada e retomada uma a uma pelo despachante.
- **~232 saídas por quadro** (640 mil em 2755 quadros), não ~10. Por PC (200 mil saídas): `0x5EDC48`
  35% e `0x5EDC0C` 6% (dekui `native_startup`, construtor de matrizes de esqueleto, roda em todo osso de
  todo modelo e só age no logo da tela-título); botões `0x134DE4` 6,7%; distância de desenho `0x1754D8`
  5,7%; escala de diálogo `0x161B54/5C` 8,8%; inventário nativo ~6,7%; e ~19% em **PC + 4 e alvos**
  declarados (`0x1696C8`, `0x1DF978`, `0x192984`, `0x17EAFC`, `0x1E806C`, `0x60AEE8`, `0x1619A0`...),
  que só precisam ser início de bloco.
- Corrigido (69decb3e): saída só nos sítios (`ExitPcs`). PC: **37,12 ms** (um terço da perda de volta).
- Sítios compilados nos blocos (`apply_title_sites.py`, 2566 blocos em 253 shards): PC **34,21 ms** (sem sítios: 33,84), 0 crash, `TRIAEVUM_MM3D_COMPILED_SITES shards=253`; o rastro `rst.LoadPackages` mostra `replaced` e `skip_once_resume` (o HUD depende dele).

## Decisão e alternativas

- **Feito: prólogo no C++ gerado.** Todo bloco começa com `Oot3dAotEnterBlock(...)`; logo
  depois dele, nos blocos de sítio, um prólogo chama o mesmo callback do despachante
  (`Mm3dGuestPatches::Execute`, com `commitState`/`Flush` antes e `Reload`/`reloadState` depois): recusou
  → segue o bloco; continuou num PC que é rótulo da função (PC + 4, alvo) → `goto block_<PC>`; senão →
  `return {Branch, pc}` (sai por valor, sem exceção). Os sítios do dekui (SVC no lugar da instrução)
  continuam em PC + 4 e não saem mais. O despachante deixa de consultar os sítios em código do guest
  (senão rodariam duas vezes). Custo: 253 dos 260 shards têm rótulo de sítio (2566 ocorrências), ~40 s por
  shard no build do Switch, ~1h30 por alvo.
- Rejeitado: **rodar o handler no gancho de entrada** sem sair. O handler do dekui substitui a instrução
  inteira (faz o trabalho e a própria instrução, e pode mudar o fluxo); o código compilado executaria a
  instrução de novo. Só seria igual sítio a sítio.
- Rejeitado: **fazer o gancho pedir saída por valor** pelo `EnterBlock`. Ele devolve `false` só pelo
  orçamento, antes do gancho, e o gancho não tem retorno; mudar isso também exige recompilar os shards.
- Rejeitado por enquanto: **condição por sítio** (sair só quando o handler agiria, como o
  `NeedsExecution` do OoT3D). Resolveria o `native_startup` (só o logo), mas é regra à mão por sítio do
  dekui, longe do upstream; o prólogo resolve todos de uma vez.
- O upstream não tem esse custo: o produto dele despacha o módulo do título por bloco, então sair num
  sítio é barato. O comentário de `Observer` já cita "an exit per hit (F07)".

## Em aberto

- Quanto o prólogo devolve no Switch (alvo: perto dos ~16 ms de antes); segunda rodada no PC.
- O `+` (Start) só abre o Caderno dos Bombers depois de tê-lo (Restoration); o `−` abre Itens.
