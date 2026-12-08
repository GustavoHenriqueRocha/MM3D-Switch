#!/usr/bin/env python3
"""Compara o perfil de pico do guest (logs/guest_spikes.txt) de duas rodadas na mesma área.

Uso: guest_spike_compare.py <pasta A> <pasta B> [--quadros-a N] [--quadros-b N] [--top N]
Cada pasta tem o guest_spikes.txt de uma sessão (config/guest_spike_ms ligado, arquivo apagado antes).
Só entram os picos depois do último carregamento (load=1, o warp) mais 60 quadros do host. Por função:
ms médio por pico em A e em B (só as 10 mais caras de cada pico são gravadas; fora delas conta 0) e a
diferença A - B, a maior primeiro. --quadros-a/-b: quadros do host por passo da lógica (2 no MM3D a 60, 1 a 30),
para os ms saírem por passo. Com limite baixo (config/guest_spike_ms "1 60") todo quadro vira pico; o anel de
128 por janela perde alguns (overflow), por isso a média é por pico gravado. Feito para a Great Bay Coast a 60 (A) contra 30 (B), 08/12."""
import argparse
import re
from collections import defaultdict


def read(folder):
    spikes = []
    for line in open(f"{folder}/guest_spikes.txt"):
        if line.startswith("spike "):
            kv = dict(re.findall(r'(\w+)=(\S+)', line))
            spikes.append({"frame": int(kv["host_frame"]), "ms": float(kv["guest_ms"]),
                           "entries": int(kv["entries"]), "load": kv["load"] == "1",
                           "overflow": kv.get("overflow") == "1", "fns": {}})
        elif line.startswith("  fn=") and spikes:
            kv = dict(re.findall(r'(\w+)=(\S+)', line))
            spikes[-1]["fns"][(kv["fn"], kv["name"])] = float(kv["ms"])
    loads = [s["frame"] for s in spikes if s["load"]]
    start = (loads[-1] + 60) if loads else 0
    return [s for s in spikes if not s["load"] and s["frame"] >= start]


def summarize(spikes):
    per_fn = defaultdict(float)
    for s in spikes:
        for key, ms in s["fns"].items():
            per_fn[key] += ms
    n = max(len(spikes), 1)
    return {key: ms / n for key, ms in per_fn.items()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("a"); parser.add_argument("b")
    parser.add_argument("--quadros-a", type=float, default=1.0)
    parser.add_argument("--quadros-b", type=float, default=1.0)
    parser.add_argument("--top", type=int, default=25)
    args = parser.parse_args()
    a, b = read(args.a), read(args.b)
    top = args.top
    for label, spikes, scale in (("A", a, args.quadros_a), ("B", b, args.quadros_b)):
        n = max(len(spikes), 1)
        print(f"{label}: {len(spikes)} picos, guest por passo {scale * sum(s['ms'] for s in spikes) / n:.2f} ms, "
              f"entradas por passo {scale * sum(s['entries'] for s in spikes) / n:.0f}, overflow {sum(s['overflow'] for s in spikes)}")
    fa = {k: v * args.quadros_a for k, v in summarize(a).items()}
    fb = {k: v * args.quadros_b for k, v in summarize(b).items()}
    rows = sorted(set(fa) | set(fb), key=lambda k: fa.get(k, 0.0) - fb.get(k, 0.0), reverse=True)
    print(f"{'função':<12} {'A ms':>7} {'B ms':>7} {'A-B':>7}  nome")
    for key in rows[:top]:
        va, vb = fa.get(key, 0.0), fb.get(key, 0.0)
        print(f"{key[0]:<12} {va:7.2f} {vb:7.2f} {va - vb:+7.2f}  {key[1]}")


if __name__ == "__main__":
    main()
