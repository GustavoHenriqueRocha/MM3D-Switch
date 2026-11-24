# MM3D: o que de desempenho do OoT3D ainda não está aplicado (24/11)

## Pergunta

O Gustavo achou o MM3D ainda lento (NRO a925b78b, só com a saída restrita aos sítios). O que o build e o
SD do OoT3D têm de desempenho que o MM3D não tem?

## Fontes

- `CMakeCache.txt` dos builds no Ryzen: OoT3D `/root/agentes/deko3d/build`, MM3D
  `/root/agentes/conv/build-switch-mm3d`.
- Configs do SD: `~/oot3d-work/stage-1.0.2/switch/oot3dre/config` × `~/oot3d-work/conv/sd-mm3d/switch/mm3dre/config`.
- `perf.txt` do MM3D (`~/oot3d-work/bench/mm3d-hud-3`, `tools/oot3d/perf_report.py --session N`) e do OoT3D
  (`~/oot3d-work/bench/grama-metade/perf.txt`, última janela com `drs_min=`).
- `runtime/three_ds_recomp/src/fast/backends/gfx_deko3d_pica_targets.cpp:146` (elegibilidade da DRS),
  `tools/oot3d/native_a32_runtime/guest_overrides.json`.

## Conclusão

Sessões do MM3D no Switch (portátil, CPU 1785):

| Sessão | NRO | fps | guest ms | present ms | pica_submit ms |
|---|---|---|---|---|---|
| 9–10 | antes do HUD | 29,4–29,6 | 15,3–15,7 | 16,7–16,9 | 5,2–5,4 |
| 11 | antes do HUD (8,5 min) | 25,5 | 16,3 | 21,2 | 5,5 |
| 12 | 73ddd4f7 (saída por exceção) | 19,1 | 40,7 | 9,2 | 5,3 |
| 13 | a925b78b (saída só nos sítios) | 25,6 | 33,1 | 3,2 | 5,0 |
| 19 | a925b78b, tour de 45 áreas (mm3d-tour-1, 25,2 min) | 19,3 (p10 15,2, mín 6,0) | 45,4 | 4,3 | 5,7 |
| 20 | 4ef3d0e4, sítios compilados + DRS no 512 (mm3d-tour-2, 10,8 min, GPU 614) | 29,1 (p10 27,6, mín 24,9) | 28,6 | 3,8 | 6,3 |

GPU na última janela: MM3D 16,2 ms a 922 MHz; OoT3D 10,7 ms a 614 MHz.

O que o OoT3D tem e o MM3D não:

1. **Sítios sem exceção**: feito em 423531b0 (PC 34,21 ms contra 33,84 sem sítios); NRO em compilação.
2. **PGO** (`OOT3D_WHOLE_AOT_PROFILE_MODE=use`, perfil `pgo5`, coletado no tour de 49 áreas do lab): MM3D
   está em `none`. Exige NRO instrumentada, coleta no console e rebuild; o diretório de perfil no build do
   MM3D ainda aponta para `sdmc:/switch/oot3dre/pgo` (tem de ir para `mm3dre`, nunca tocar `oot3dre`).
3. **DRS sem efeito**: `config/dynamic_resolution` está no SD do MM3D, mas `drs_scale_avg=0` em todas as
   555 janelas: o deko3d só torna elegível o alvo de exatamente 480 de largura e o do MM3D tem 512
   (`DynamicEligible`, o mesmo motivo do 16:9 corrigido em 656df725). Com 16,2 ms de GPU a 922 MHz, é o
   que segura a GPU quando o guest deixar de ser o gargalo.
4. **Modo produto do whole-AOT** (`OOT3D_WHOLE_AOT_PRODUCT_MODE=ON` no OoT3D, `OFF` no MM3D): toda a cola da
   tela única está sob `!OOT3D_WHOLE_AOT_PRODUCT_MODE`; ligar exige portar a janela do MM3D para o
   despacho do produto (o upstream já tem `titles/mm3d/a32/whole_aot_product_manifest.json`). Maior trabalho.
5. **Substituições nativas** (`guest_overrides.json`: 24 funções quentes do OoT3D em C++ nativo, 20 shards):
   o MM3D não tem nenhuma. São endereços do OoT3D; as rotinas do motor (Memcpy, SinF, Mtx3x3_Multiply,
   upload de uniforms do PICA, amostragem de curvas) existem no MM3D em outros endereços e precisam ser
   achadas uma a uma, com teste diferencial.
6. Fora do desempenho do guest e não comparado aqui: `fps60`/interpolação, `skip_bottom_screen` (no
   MM3D a tela de baixo vai para a tela única), gerador com `--vfp-zero-aware`/`--lean-stack` (a conferir
   no C++ do MM3D).

## Decisão e alternativas

- Ordem proposta por ganho/custo: (1) NRO com sítios compilados; (3) DRS no alvo de 512 (pequeno, mesmo
  molde do 656df725); (2) PGO do MM3D com o tour do lab (depende do tour rodar); (5) substituições nativas
  das rotinas do motor mais quentes; (4) modo produto por último.
- Não foi medido aqui quanto cada item rende no MM3D; os números do OoT3D não se transferem.

## Em aberto

- Sessão 20: o mesmo tour (33355 quadros do guest) levou 10,8 min contra 25,2; `drs_scale_avg=3` (antes 0), `drs_changes=0`.

- O tour do lab do MM3D ainda não rodou (`acks.jsonl` vazio): sem ele, o PGO depende de jogo manual.
- Se o gerador do C++ do MM3D usou `--vfp-zero-aware` e `--lean-stack`.
