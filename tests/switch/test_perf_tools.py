#!/usr/bin/env python3
"""Regressão das ferramentas de análise do perf.txt (sem build)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "oot3d"))
import perf_window_summary as summary  # noqa: E402
import spike_report  # noqa: E402


def check(name, condition):
    print(("ok   " if condition else "FAIL ") + name)
    return condition


def main():
    # tour22 (23/10): o perf.txt tinha o tour21 lento antes; a média do arquivo
    # inteiro deu 48 refresh perdidos por janela, a sessão certa dava 4.
    lines = [
        "host_frames=150 fps=30 missed_refresh=90 guest=39.5\n",
        "host_frames=300 fps=30 missed_refresh=90 guest=39.5\n",
        "outra linha qualquer\n",
        "host_frames=150 fps=59 missed_refresh=4 guest=8.5\n",
        "host_frames=300 fps=60 missed_refresh=2 guest=8.0\n",
        "host_frames=450 fps=58 missed_refresh=6 guest=9.0\n",
    ]
    ok = True
    count, avg = summary.summarize(lines, ["fps", "missed_refresh", "guest"])
    ok &= check("só a última sessão entra na média (perf.txt acumulado)",
                count == 3 and abs(avg["missed_refresh"] - 4.0) < 1e-9)
    count, avg = summary.summarize(lines, ["missed_refresh"], first=2)
    ok &= check("--first conta janelas da última sessão",
                count == 2 and abs(avg["missed_refresh"] - 3.0) < 1e-9)
    ok &= check("campo ausente não quebra", "x" not in summary.summarize(lines, ["x"])[1])
    # tour21: limite de 14 ms com a instrumentação ligada (39,5 ms/quadro).
    header = ["# limite_ms=14.00 corte_carregamento_ms=50.00 quadros=13051 picos=12659 picos_carregamento=728\n"]
    ratio = summary.guest_spike_saturation(header)
    ok &= check("perfil de picos saturado é detectado (tour21)", ratio is not None and ratio > 0.5)
    ok &= check("perfil útil não é marcado",
                summary.guest_spike_saturation(["quadros=1000 picos=40\n"]) < 0.5)
    # 24/10: spikes.txt acumula sessões (tour20: 591 linhas, 428 do tour19).
    spikes = [
        "session_start pacer_vsync=0\n",
        "spike host=500 guest=500 expected=1 stage=guest guest_ms=30 game_ms=40 ctx=-\n",
        "session_start pacer_vsync=0\n",
        "spike host=10 guest=10 expected=1 stage=guest guest_ms=20 game_ms=25 ctx=-\n",
        "spike host=700 guest=700 expected=1 stage=guest guest_ms=17 game_ms=18 ctx=-\n",
        "spike host=900 guest=900 expected=1 stage=render guest_ms=5 game_ms=6 ctx=load,tex\n",
        "spike host=1200 guest=1200 expected=1 stage=guest guest_ms=22 game_ms=26 ctx=-\n",
        "spike host=1201 guest=1201 expected=1 stage=guest guest_ms=22 game_ms=27 ctx=-\n",
    ]
    rows = spike_report.last_session(spikes)
    ok &= check("picos: só a última sessão do spikes.txt", len(rows) == 5)
    out = spike_report.outside_load(rows)
    ok &= check("picos: ctx=load fica de fora", len(out) == 4)
    iso, seq = spike_report.split_isolated(out)
    ok &= check("picos: boot fora, isolado vs sequência",
                [int(r["host"]) for r in iso] == [700] and len(seq) == 2)
    # som/DSP noutro núcleo (~1,7 ms) só salva estouro pequeno (3/95 no tour20+22).
    ok &= check("picos: redução necessária por pico de guest",
                spike_report.fixed_by(out, 1.7) == 1 and spike_report.fixed_by(out, 10) == 3)
    acks = [{"id": 6, "frame": 600}, {"id": "m6", "frame": 800}]
    spans = spike_report.area_spans(acks)
    ok &= check("picos: área pelo quadro do guest (acks)",
                spike_report.area_of(out[1], spans) == 6 and spike_report.area_of(out[2], spans) is None)
    # 08/12: a coluna "perdidas" do lab_tour_report vem de janelas de 10 s do
    # perf.txt, que pegam o carregamento do warp; o tour do MM3D a 60 mostrou
    # 7,2 na Great Bay Coast sem dizer quanto era carregamento. A coluna
    # "picos" conta os vsync perdidos do spikes.txt (última sessão) dentro da
    # área, sem o primeiro segundo depois do warp.
    import subprocess, tempfile
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "areas.cpp").write_text('kAreas[] = {\n    {0x0001, "Area A"},\n};\n')
        (t / "acks.jsonl").write_text(
            '{"id":"inicio","op":"gameplay","frame":10}\n'
            '{"id":0,"op":"warp","frame":100}\n'
            '{"id":"m0","op":"wait","frame":400}\n')
        (t / "perf.txt").write_text(
            "host_frames=150 fps=30 guest_fps=30 guest=20 total_ms=33 hold_2=5\n"
            "host_frames=300 fps=30 guest_fps=30 guest=20 total_ms=33 hold_2=5\n")
        spike = "spike host=1 guest={} kind=step refreshes=2 expected=1 stage=guest\n"
        (t / "spikes.txt").write_text(
            "session_start vsync_clock=1\n" + spike.format(250) +
            "session_start vsync_clock=1\n" +
            "".join(spike.format(g) for g in (120, 250, 300, 450)))
        out = subprocess.run([sys.executable, str(Path(__file__).resolve().parents[2] / "tools/oot3d/lab_tour_report.py"),
                              str(t), str(t / "areas.cpp")], capture_output=True, text=True).stdout
        row = next((l for l in out.splitlines() if "Area A" in l), "")
        ok &= check("lab_tour_report: picos do spikes.txt só dentro da área, sem o carregamento e sem sessão velha",
                    "picos" in out and row.split()[-1:] == ["2"])
    # 08/12: Great Bay Coast a 60 perde quadros pela lógica (26-31 ms por passo
    # contra 23,4 a 30). guest_spike_compare compara o perfil por função das
    # duas rodadas, só depois do último carregamento (load=1, o warp).
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        def spikes(name, rows):
            (t / name).mkdir()
            (t / name / "guest_spikes.txt").write_text("".join(rows))
        def spike(frame, ms, load, fns):
            return ([f"spike host_frame={frame} guest_ms={ms} entries=1000 blocks=9 functions=2 load={load} overflow=0\n"] +
                    [f"  fn=0x{pc:08X} ms={v} pct=1.0 name={n}\n" for pc, v, n in fns])
        spikes("a60", spike(5, 80, 1, [(0x100, 70, "carga")]) + spike(100, 30, 0, [(0x200, 10, "Actor_Update"), (0x300, 5, "Draw")]) +
               spike(102, 28, 0, [(0x200, 12, "Actor_Update"), (0x300, 5, "Draw")]))
        spikes("b30", spike(7, 90, 1, [(0x100, 80, "carga")]) + spike(200, 23, 0, [(0x200, 6, "Actor_Update"), (0x300, 5, "Draw")]))
        out = subprocess.run([sys.executable, str(Path(__file__).resolve().parents[2] / "tools/oot3d/guest_spike_compare.py"),
                              str(t / "a60"), str(t / "b30")], capture_output=True, text=True).stdout
        first = next((l for l in out.splitlines() if "name=" in l or "Actor_Update" in l or "Draw" in l or "carga" in l), "")
        ok &= check("guest_spike_compare: maior diferença por função primeiro, sem o carregamento",
                    "Actor_Update" in first and "+5.00" in first and "carga" not in out)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
