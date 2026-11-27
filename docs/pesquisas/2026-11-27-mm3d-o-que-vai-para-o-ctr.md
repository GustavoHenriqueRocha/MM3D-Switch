# O que do MM3D pode voltar para o lado genérico (ctr-recomp / branch deko3d) (27/11)

## Pergunta
Do trabalho do MM3D (branch `mm3d-tour`, repo MM3D-Switch), o que serve para qualquer título de 3DS e deveria entrar
no lado genérico, que hoje é a branch `deko3d` (produto OoT3D + `tools/ctr`)? Pedido do Gustavo, 27/11.

## Fontes
- `git log deko3d..mm3d-tour` sem `titles/mm3d`, `docs` e arquivos `*mm3d*`: 86 commits; `git cherry deko3d HEAD`: só
  2 equivalentes já estão lá. Base comum 4a7e4a24; o MM3D nasceu de 80ca0c24 (12/11).
- Sete commits de outubro (59643b3c, d1e0470a, cb944faf, 9d0c19d1, 179f8239, 37559d9c, e8669e8a) são do coccofresco
  (upstream do MM3D) e não estão no `deko3d`.

## Candidatos (só leitura; nada portado)

**Correções que valem para todo título (prioridade):**
- 6b5ef9c9: fila de uniform do PICA fecha com `>=` (escrita fora do vetor na troca float32 → float24).
- 174c9a76: alvos do deko3d na ordem da chave do GL (a limpeza da profundidade ia para o alvo errado).
- 93627fa4, 43ebee55, b2aa70c6: textura lida de endereço que a GPU escreveu (render-to-texture: preto transparente
  antes; Tael no MM3D).
- 37559d9c (upstream): a saída de uma thread do guest não encerra o jogo.

**Desempenho:**
- e630327b: percurso rápido da lista PICA (`config/list_walk_fast`), medido no MM3D: frontend −19%.
- b91bd21d: pack de shaders lido do SD, só o índice na memória.
- Futuro: o fill só na GPU (`2026-11-27-mm3d-proximos-passos.md`, item 1), se medir bem.

**Ferramentas de medição:**
- b1fdaefd, a672ec36, 63098937: `config/svc_profile` (tempo de host por SVC, por comando GSP e leitura × frontend).
- 675b5969: perfilador do guest com a faixa de texto vinda do manifesto.
- deaa047c, 0d31b0b6: censo de draws/cópias/fills e diagnóstico da névoa do deko3d.
- e8669e8a (upstream): linha do erro fatal com registradores e as últimas transições do despacho.

**Conversor (tools/ctr):**
- discover: 95a8d737, fbeb35bb, 6dd980bf, 9d5bd4da/16c9df4c, 25cea7c9, bbed0722, dc50b5ac (sementes, tabelas
  autorrelativas, Thumb → ARM, fronteiras suplementares).
- 28340382: shards por faixa de endereço com acréscimo; 8694ef81/7933ad71: `ctr_convert` repassa as opções do gerador.
- f1b06387, 82196ac5, 69decb3e, 423531b0: sítios de patch de guest compilados nos blocos (base para mods como o dekui).
- 2ce3ebdc, 81954ead: boot probe (HID por VBlank, sem lm-sensors).

**Serviços do 3DS (upstream):** 59643b3c (kernel/APT), d1e0470a (Circle Pad Pro, ptm:u), cb944faf (ir:USER, esperas),
9d0c19d1 (OpenLinkFile, prioridade), 179f8239 (teclado de software). 06b5acd7: idioma pelo CFG em título que não é o
OoT3D.

**Fica no MM3D:** tela única, dekui, PT-BR, fonte HD, quadro 16:9 da UI e alvo 512x400, warp do tour, perfil de título.

## Como entraria
Cherry-pick em levas sobre o `deko3d`, cada leva com os testes de host, as guardas e um tour do OoT3D. A regra do
repo: o comportamento do OoT3D não muda por acidente; o que for de título passa pelo perfil de título. Conflitos não
medidos: o `deko3d` andou de 12/11 a 23/11 depois da base do MM3D.

## Em aberto
- Quantos conflitos cada leva tem (nenhum cherry-pick foi tentado).
- Se as correções de render-to-texture mudam alguma cena do OoT3D (precisa do tour).
