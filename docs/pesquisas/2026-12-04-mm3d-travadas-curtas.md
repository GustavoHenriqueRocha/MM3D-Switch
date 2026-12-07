# Travadas curtas do MM3D: onde a thread do jogo está nos picos (logs/stalls.txt)

## Pergunta

Nos tours do MM3D os picos acima de 33,3 ms vêm da lógica (Pinnacle Rock, Snowhead, Stone Tower,
Ikana Canyon). Onde a thread do jogo está nesses picos? A resposta decide se vale tirar o save da
thread (John, e054eb71) e/ou ler o romfs de forma assíncrona.

## Fontes

- Commit do John f548fec1 ("Stall diagnostics: host stall lines and short-stall samples").
- `~/oot3d-work/bench/mm3d-lto-pesadas-2/hitches.txt`: nos últimos 400 engasgos, `dt_ms` fica quase
  todo entre 50 e 150 ms, `cause=logica`, `guest_ms` ≈ `game_ms` (ex.: `dt_ms=117.0 guest_ms=76.1
  game_ms=78.1`).
- Código: `oot3d_hang_watchdog.{h,cpp}`; o progresso da thread do jogo é um `Advance()` por
  `RunFrame` (`oot3d_native_a32_window_frame.cpp`), a mesma contagem do `host_frames` do perf.txt.

## Conclusão / decisão

- Entrou a amostragem de travadas curtas do John (PC, LR, cadeia de frame pointers, etapa do
  watchdog), com um bloco por travada em `logs/stalls.txt`.
- A política do John (amostra a partir de 150 ms, olhando a cada 50 ms) não pega os picos do MM3D
  (50–150 ms). Com `config/stall_samples` a política é: olha e amostra a cada 10 ms a partir de
  40 ms sem progresso (o número no arquivo, 20 a 1000, troca os 40), 12 amostras por travada,
  256 blocos por execução. Quadros de 33,3 ms nunca são amostrados (teste
  `TestShortStallsCatchMm3dSpikes`).
- Desligado por padrão: sem o arquivo o watchdog segue em fatias de 100 ms e nada muda. Ligado, o
  custo no quadro normal é uma thread de serviço (núcleos 1|2) acordando a cada 10 ms para ler
  alguns atômicos (estimativa, não medida); dentro de um pico cada amostra pausa a thread do jogo
  por um instante (svcSetThreadActivity + svcGetThreadContext3 + cadeia da pilha), e o bloco é
  gravado no SD pelo watchdog quando o pico acaba, o que pode concorrer com leituras do romfs.
- `perf.txt` ganhou `stall_reports=` ao lado de `hang_reports=`.

## Formato

```
=== stall thread=game ms=100 progress=5187 t=1796324599.153 uptime_ms=123456 nro_text=0x... (addr2line ...)
  at_ms=40 stage=guest_refresh pc=0x...(+0x...) lr=0x...(+0x...) chain: 0x...(+0x...) ...
```

`ms` = quanto a thread ficou sem progresso (resolução de 10 ms); `progress` = quadro de host da
thread do jogo (≈ `host_frames` do perf.txt; na render thread conta comandos); `t` = mesmo relógio
do `t=` do hitches.txt (casa o bloco com a linha do engasgo); `at_ms` = quando a amostra saiu,
contado do início da travada. Os offsets `(+0x...)` vão no `addr2line -f -C -e` do ELF do NRO.

## Alternativas rejeitadas

- Parte "host stall" do John (`oot3d_host_stall_scope.h`: linhas no game log para UI
  ahead/build/prepare/queue, SariaUI, resolve de textura de UI): este código não tem game log
  (`oot3d_game_log.h`), nem SariaUI, nem o `uiSplit`; e os picos do MM3D são de lógica, não de UI.
- Deixar sempre ligado: o custo de leitura é baixo, mas as pausas e a escrita no SD caem justamente
  nos picos que se quer medir; fica atrás do arquivo, como `config/svc_profile`.

## Em aberto

- Não compilado nem rodado no console ainda (testes de host vão para o Ryzen:
  `~/oot3d-work/stalls-testes-ryzen.sh`).
- Se o NRO for ligado sem frame pointers, a `chain` sai curta; PC e LR ainda localizam a função.
- Custo real da pausa por amostra não medido.
