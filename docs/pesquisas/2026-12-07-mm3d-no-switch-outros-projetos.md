# Alguém já rodou o MM3D nativo no Switch? (07/12/2026)

## Pergunta

Existe outro port nativo (recompilado, sem emulador) do Majora's Mask 3D para o Switch, além deste?

## Fontes (lidas em 07/12/2026)

- Busca web "Majora's Mask 3D native Switch port homebrew recompilation NRO" e busca de código no GitHub
  (`repo:<r> mm3d switch`) nos ports de referência do catálogo (guia-port-switch, capítulo 14).
- [azselim/majora-nx](https://github.com/azselim/majora-nx): criado em 28/11/2026, último push 30/11, versão
  0.1.0. O README diz: "It is not a new emulator or a native port". É o mod DekUI sobre o Dekopon (port de
  Switch do emulador Azahar). O KNOWN_ISSUES diz: 30 fps por padrão; cenas cheias ainda caem; a interpolação
  60 fps por CPU desliga os shaders de hardware e cai a ~8 fps. O autor diz que não pretende manter.
- [2 Ship 2 Harkinian Switch](https://www.gamebrew.org/wiki/2_Ship_2_Harkinian_Switch) e
  [tópico no GBAtemp](https://gbatemp.net/threads/majoras-mask-switch-port-2ship-2harkinian.667996/): port
  nativo, mas do Majora's Mask de **N64** (decompilação), não do 3DS.
- coccofresco/TriAevum: tem `titles/mm3d/` e sondas de Switch (`ports/switch_gl_probe`,
  `ports/switch_vulkan_probe`, `docs/OOT3D_SWITCH_WHOLE_AOT_PORT.md`), mas o port de Switch documentado é só
  do OoT3D. JohnUzoka/TriAevum-Switch e OTPR26/Ocarina-ReTuned: 0 resultados para "mm3d switch" (só OoT3D).
  Volpe34/MM3D-PC: só PC.

## Conclusão

Não há outro MM3D (3DS) recompilado nativo no Switch: este é o único achado. Os outros jeitos de jogar Majora
no Switch são: o majora-nx (emulação do 3DS, 30 fps, cai em cena cheia) e o 2Ship (versão de N64).

## Alternativas rejeitadas

- Copiar algo do majora-nx para o desempenho: roda o jogo emulado (Azahar/Dekopon), e o gargalo dele é outro.
  Só a interface (DekUI) é comum, e ela já está no catálogo.

## Em aberto

- Medir o majora-nx no mesmo console e no mesmo trecho para comparar o fps com este port. Ainda não foi feito.
