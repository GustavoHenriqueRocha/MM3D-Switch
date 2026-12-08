#!/usr/bin/env python3
"""Compila os shaders do backend deko3d (GLSL -> DKSH com o uam do devkitPro)
e grava o pacote que o jogo lê em sdmc:/switch/oot3dre/shadercache/deko3d.pack.

Entradas (qualquer combinação, repetíveis):
  --src DIR     arquivos .src (PGS1) do cache de shaders do GL: cada um traz o
                vertex e o fragment já traduzidos para GL 4.3 (o mesmo texto que
                o backend deko3d compila);
  --glsl DIR    textos que o jogo registrou por faltar no pacote
                (logs/deko3d_shaders/{vert,frag}_<chave>.glsl);
  --pack FILE   um pacote anterior (as entradas dele são mantidas).

O formato e a chave (FNV-1a 64 do byte do estágio + texto) estão em
runtime/three_ds_recomp/include/fast/backends/gfx_deko3d_shader_pack.h.

  tools/oot3d/deko3d_shader_pack.py --src shadercache --glsl logs/deko3d_shaders \\
      --pack deko3d.pack -o deko3d.pack [--uam /opt/devkitpro/tools/bin/uam] [-j 8]
--sem-luz-morta: fragment com iluminação que nenhum estágio do combinador lê é compilado sem ela (a chave
continua a do texto original, a que o jogo procura) e substitui a entrada que já estava no pacote.
--sem-estagio-passagem: estágio do combinador que só repassa a saída anterior, já na grade k/255 (escala 1),
sai, e o byteround final também quando nada muda a saída depois; os mesmos bits.
--luz-desenrolada: o laço de luzes do programa especializado vira uma cópia por luz, com `slot` constante; as
mesmas operações `precise`, na mesma ordem, então o resultado não muda. Também substitui a entrada antiga.
"""
import argparse
import concurrent.futures
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PACK_MAGIC = 0x31504B44   # "DKP1"
PACK_VERSION = 1
DKSH_MAGIC = 0x48534B44   # "DKSH"
PGS1_MAGIC = 0x31534750   # "PGS1"
VERTEX, FRAGMENT = 0, 1
STAGE_NAMES = {VERTEX: "vert", FRAGMENT: "frag"}


def shader_text_key(stage: int, text: bytes) -> int:
    value = 1469598103934665603
    value ^= stage
    value = (value * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    for byte in text:
        value ^= byte
        value = (value * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return value


# Iluminação por fragmento do gerador (oot3d_native_pica_fragment_lighting_gen.cpp): o trecho vai da soma
# difusa até o ponto de extensão; depois dele, o combinador só a vê por primary/secondary_fragment_color.
LIGHTING_START = b"    precise vec4 pica_diffuse_sum"
LIGHTING_END = b"    // OOT3D_PICA_LIGHTING_EXTENSION_POINT"
LIGHTING_LOOP = b"for (uint slot = 0u; slot < lp.control.x"
# Nomes declarados no trecho: se a cauda usar algum, o trecho fica.
LIGHTING_NAMES = (b"primary_fragment_color", b"secondary_fragment_color", b"pica_diffuse_sum",
                  b"pica_specular_sum", b"pica_surface_normal", b"pica_surface_tangent", b"pica_shadow_factor",
                  b"pica_normal_quaternion", b"pica_lighting_normal", b"pica_lighting_tangent",
                  b"pica_normalized_view", b"lp.")


LIGHTING_LOOP_LINE = b"    for (uint slot = 0u; slot < lp.control.x; ++slot) {\n"
LIGHTING_LOOP_CLOSE = b"\n    }\n"
CONSTANT_PROGRAM = re.compile(rb"const PicaLightingProgram pica_lighting_constant_program = "
                              rb"PicaLightingProgram\(uvec4\((\d+)u")


def unroll_lighting(text: bytes) -> bytes:
    """O laço de luzes do programa constante desenrolado; senão, o próprio texto.
    O uam não desenrola sozinho, e o laço custa 6,5 ms de GPU por passo no MM3D (07/12)."""
    count = CONSTANT_PROGRAM.search(text)
    start = text.find(LIGHTING_LOOP_LINE)
    if count is None or start < 0 or b"lp = pica_lighting_constant_program;" not in text[:start]:
        return text
    body_start = start + len(LIGHTING_LOOP_LINE)
    end = text.find(LIGHTING_LOOP_CLOSE, body_start)
    if end < 0:
        return text
    body = text[body_start:end + 1]
    copies = b"".join(b"    {\n        const uint slot = %du;\n" % slot + body + b"    }\n"
                      for slot in range(int(count.group(1))))
    return text[:start] + copies + text[end + len(LIGHTING_LOOP_CLOSE):]


def strip_dead_lighting(text: bytes) -> bytes:
    """O texto sem a iluminação quando o resto do shader não a lê; senão, o próprio texto.
    O uam não corta esse trecho sozinho (07/12, MM3D)."""
    start = text.find(LIGHTING_START)
    end = text.find(LIGHTING_END)
    if start < 0 or end < start or LIGHTING_LOOP not in text[start:end]:
        return text
    tail = text[end + len(LIGHTING_END):]
    if any(name in tail for name in LIGHTING_NAMES):
        return text
    if re.search(rb"\b(normal|tangent)\b", tail):
        return text
    return text[:start] + text[end:]


# Um estágio do combinador do gerador (oot3d_native_pica_fragment_shader_gen.cpp).
COMBINER_STAGE = re.compile(
    rb"    precise vec3 color_output_(\d+) = (.*?);\n"
    rb"    precise float alpha_output_\1 = (.*?);\n"
    rb"    combiner_output = vec4\(clamp\(color_output_\1 \* ([0-9.]+), vec3\(0\.0\), vec3\(1\.0\)\), "
    rb"clamp\(alpha_output_\1 \* ([0-9.]+), 0\.0, 1\.0\)\);\n"
    rb"    combiner_buffer = next_combiner_buffer;\n")
PASSTHROUGH_COLOR = b"byteround3(clamp(combiner_output.rgb, vec3(0.0), vec3(1.0)))"
PASSTHROUGH_ALPHA = b"byteround1(clamp(combiner_output.a, 0.0, 1.0))"
FINAL_ROUND = b"    pica_color = vec4(byteround3(combiner_output.rgb), byteround1(combiner_output.a));\n"
READS_BUFFER = re.compile(rb"(?<![\w.])combiner_buffer\b(?! = next_combiner_buffer;)(?! = vec4\(0\.0\);)")
WRITES_OUTPUT = re.compile(rb"combiner_output(\.\w+)? =")


def strip_passthrough_stages(text: bytes) -> bytes:
    """Sem os estágios que só repassam uma saída já na grade k/255; senão, o próprio texto.
    byteround(k/255) devolve k/255 bit a bit, e o `precise` impede o uam de ver isso (08/12)."""
    if READS_BUFFER.search(text):
        return text
    parts = []
    position = 0
    on_grid = False
    changed = False
    for stage in COMBINER_STAGE.finditer(text):
        parts.append(text[position:stage.start()])
        scale_one = stage.group(4) == b"1.0" and stage.group(5) == b"1.0"
        if (on_grid and scale_one and stage.group(2) == PASSTHROUGH_COLOR and
                stage.group(3) == PASSTHROUGH_ALPHA):
            changed = True
        else:
            parts.append(stage.group(0))
            on_grid = scale_one
        position = stage.end()
    tail = text[position:]
    if on_grid and FINAL_ROUND in tail and not WRITES_OUTPUT.search(tail):
        tail = tail.replace(FINAL_ROUND, b"    pica_color = combiner_output;\n", 1)
        changed = True
    parts.append(tail)
    return b"".join(parts) if changed else text


def fragment_entry(text: bytes, strip: bool, unroll: bool = False, passthrough: bool = False):
    """(chave do texto original, texto que o uam compila)."""
    compiled = strip_dead_lighting(text) if strip else text
    if unroll and compiled is text:
        compiled = unroll_lighting(text)
    if passthrough:
        cut = strip_passthrough_stages(compiled)
        if cut is not compiled:
            compiled = cut
    return shader_text_key(FRAGMENT, text), compiled


def read_pgs1(path: Path):
    data = path.read_bytes()
    if len(data) < 12:
        return None
    magic, vsize, fsize = struct.unpack_from("<III", data, 0)
    if magic != PGS1_MAGIC or 12 + vsize + fsize > len(data):
        return None
    return data[12:12 + vsize], data[12 + vsize:12 + vsize + fsize]


def read_pack(path: Path) -> dict:
    data = path.read_bytes()
    magic, version, count, _ = struct.unpack_from("<IIII", data, 0)
    if magic != PACK_MAGIC or version != PACK_VERSION:
        raise SystemExit(f"{path}: não é um pacote DKP1 v1")
    entries = {}
    for index in range(count):
        key, offset, size, stage, _ = struct.unpack_from("<QIIII", data, 16 + 24 * index)
        entries[key] = (stage, data[offset:offset + size])
    return entries


def write_pack(path: Path, entries: dict) -> None:
    keys = sorted(entries)
    header = struct.pack("<IIII", PACK_MAGIC, PACK_VERSION, len(keys), 0)
    offset = len(header) + 24 * len(keys)
    table = bytearray()
    blobs = bytearray()
    for key in keys:
        stage, blob = entries[key]
        pad = (-(offset + len(blobs))) % 256
        blobs += b"\0" * pad
        table += struct.pack("<QIIII", key, offset + len(blobs), len(blob), stage, 0)
        blobs += blob
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_bytes(header + table + blobs)
    tmp.replace(path)


def compile_stage(uam: str, stage: int, text: bytes):
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / f"s.{STAGE_NAMES[stage]}.glsl"
        output = Path(work) / "s.dksh"
        source.write_bytes(text)
        result = subprocess.run([uam, "-s", STAGE_NAMES[stage], "-o", str(output), str(source)],
                                capture_output=True, text=True)
        if result.returncode != 0 or not output.exists():
            return None, (result.stdout + result.stderr).strip()
        blob = output.read_bytes()
        if len(blob) < 4 or struct.unpack_from("<I", blob, 0)[0] != DKSH_MAGIC:
            return None, "uam não gerou DKSH"
        return blob, ""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--src", action="append", default=[], type=Path)
    parser.add_argument("--glsl", action="append", default=[], type=Path)
    parser.add_argument("--pack", action="append", default=[], type=Path)
    parser.add_argument("-o", "--output", type=Path)
    parser.add_argument("--uam", default="/opt/devkitpro/tools/bin/uam")
    parser.add_argument("-j", "--jobs", type=int, default=min(8, os.cpu_count() or 1))
    parser.add_argument("--sem-luz-morta", action="store_true",
                        help="compila os fragment sem a iluminação que o combinador não lê")
    parser.add_argument("--luz-desenrolada", action="store_true",
                        help="compila os fragment com o laço de luzes desenrolado")
    parser.add_argument("--sem-estagio-passagem", action="store_true",
                        help="compila os fragment sem os estágios do combinador que só repassam a saída")
    parser.add_argument("--selftest", action="store_true", help="confere a chave com o valor do teste C++")
    args = parser.parse_args()

    if args.selftest:
        # Mesmo vetor de oot3d_deko3d_backend_tests (TestShaderPack).
        assert shader_text_key(FRAGMENT, b"abc") == 0x593522965D44E8B2, hex(shader_text_key(FRAGMENT, b"abc"))
        print("deko3d_shader_pack: selftest ok")
        return 0
    if args.output is None:
        parser.error("-o é obrigatório")

    entries = {}
    for pack in args.pack:
        if pack.exists():
            entries.update(read_pack(pack))
    texts = {}
    for directory in args.src:
        for path in sorted(directory.glob("*.src")):
            pair = read_pgs1(path)
            if pair is None:
                print(f"aviso: {path} não é PGS1", file=sys.stderr)
                continue
            for stage, text in ((VERTEX, pair[0]), (FRAGMENT, pair[1])):
                texts[shader_text_key(stage, text)] = (stage, text)
    for directory in args.glsl:
        for path in sorted(directory.glob("*.glsl")):
            name = path.stem
            stage = VERTEX if name.startswith("vert_") else FRAGMENT if name.startswith("frag_") else None
            if stage is None:
                continue
            text = path.read_bytes()
            key = shader_text_key(stage, text)
            if name.endswith(f"{key:016x}") is False:
                print(f"aviso: {path}: chave do nome difere do texto ({key:016x})", file=sys.stderr)
            texts[key] = (stage, text)
    pending = {key: value for key, value in texts.items() if key not in entries}
    if args.sem_luz_morta or args.luz_desenrolada or args.sem_estagio_passagem:
        changed = 0
        for key, (stage, text) in texts.items():
            if stage != FRAGMENT:
                continue
            _, compiled = fragment_entry(text, strip=args.sem_luz_morta, unroll=args.luz_desenrolada,
                                         passthrough=args.sem_estagio_passagem)
            if compiled is not text:
                pending[key] = (stage, compiled)
                changed += 1
        print(f"transformações: {changed} fragment recompilados (sem luz morta={args.sem_luz_morta}, "
              f"desenrolada={args.luz_desenrolada}, sem estágio de passagem={args.sem_estagio_passagem})")
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futures = {pool.submit(compile_stage, args.uam, stage, text): (key, stage)
                   for key, (stage, text) in pending.items()}
        for future in concurrent.futures.as_completed(futures):
            key, stage = futures[future]
            blob, error = future.result()
            if blob is None:
                failed += 1
                print(f"FALHA {STAGE_NAMES[stage]} {key:016x}: {error[:400]}", file=sys.stderr)
                continue
            entries[key] = (stage, blob)
    write_pack(args.output, entries)
    vertex = sum(1 for stage, _ in entries.values() if stage == VERTEX)
    print(f"{args.output}: {len(entries)} shaders ({vertex} vertex, {len(entries) - vertex} fragment), "
          f"{len(pending) - failed} compilados agora, {failed} falhas, {args.output.stat().st_size // 1024} KiB")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
