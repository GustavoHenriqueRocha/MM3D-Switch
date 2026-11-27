#!/usr/bin/env python3
"""Zip de instalação do Majora's Mask 3D no Switch (sdmc:/switch/mm3dre), sem arquivo do jogo.

    python3 -I tools/oot3d/mm3d_switch_release.py --nro <NRO do produto mm3d> \\
        --pack <deko3d.pack> --mods-ptbr <pasta do mod PT-BR (com romfs/)> \\
        --out <pasta> [--version 0.1.0]

Sai <out>/mm3dre-<versão>-switch.zip (extrair na raiz do SD) e <out>/SHA256SUMS.txt:

    switch/mm3dre/mm3d_native_game.nro     o NRO (NACP do MM3D, versão = --version)
    switch/mm3dre/shadercache/deko3d.pack  os shaders compilados para o deko3d
    switch/mm3dre/resources.o2r            o shader GLSL padrão (o mesmo do stage-mm3d.sh)
    switch/mm3dre/config/...               os padrões do stage-mm3d.sh (deko3d, escala, controles)
    switch/mm3dre/game_language.json       espanhol escolhido (o PT-BR fica no arquivo do espanhol)
    switch/mm3dre/mods/ptbr/romfs/...      os arquivos do PT-BR (tools/oot3d/ptbr/romfs_mod.py)

O jogador põe o dump decriptado do próprio cartucho (EUR Rev 1) em switch/mm3dre/ e o NRO monta o
game/ no primeiro início (oot3d_switch_rom_import.cpp); com o HD HUD do Restoration em restoration/
e o zip do Single Screen Experience em singlescreen/, monta também romfs-layer/ e font_coverage.zip
(mm3d_switch_console_assets.h). Nada disso vem no zip: game/, dump, RomFS, code.bin, exheader,
romfs-layer/, restoration/, singlescreen/, font_coverage.zip, saves, logs e tokens são recusados.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import struct
import sys
import zipfile

REPO = Path(__file__).resolve().parents[2]
ROOT = "switch/mm3dre/"
NRO_NAME = "mm3d_native_game.nro"
NACP_NAME = "The Legend of Zelda: Majora's Mask 3D Recompiled"
# Pastas e nomes que nunca vão: dados do jogo (ou derivados que o console monta), saves, logs, tokens.
FORBIDDEN_DIRS = {"game", "import", "romfs-layer", "restoration", "singlescreen", "savedata",
                  "savedata-backups", "savestates", "logs", "lab", "bench", "update", "mesacache"}
FORBIDDEN_NAMES = {"code.bin", "exheader.bin", "romfs.bin", "romfs-ptbr.bin", "font_coverage.zip",
                   "oot3d_native_process_manifest.json", "no_rom_import", "update_token", "ltn16.qbf"}
FORBIDDEN_SUFFIXES = (".3ds", ".cci", ".cia", ".cxi", ".7z", ".partial")
# Os mesmos padrões do scripts/switch/stage-mm3d.sh (ajustes de apresentação do SD do OoT3D, 17/11).
CONFIG = {
    "renderer": b"deko3d",
    "resolution_scale": b"3.00\n",
    "resolution_scale_docked": b"2.50\n",
    "deko3d_swapchain_images": b"4\n",
    "early_frame_slot": b"1",
    **{flag: b"" for flag in ("deko3d_present_mailbox", "deko3d_present_thread", "pacer_vsync",
                              "parallel_presentation", "dynamic_resolution", "frame_spikes")},
}
# O runtime só lê "format" e "selected" e reescreve a lista de idiomas (oot3d_game_language.cpp).
GAME_LANGUAGE = {"format": "triaevum_game_language_v1", "selected": "es"}
FIXED_TIME = (2026, 1, 1, 0, 0, 0)  # zip reproduzível


def nacp_of(nro: bytes) -> tuple[str, str, str]:
    """(nome, autor, versão) da NACP embutida no NRO (o mesmo leitor do switch_release.py do OoT3D)."""
    if nro[0x10:0x14] != b"NRO0":
        raise ValueError("não é um NRO")
    size = struct.unpack_from("<I", nro, 0x18)[0]
    if nro[size:size + 4] != b"ASET":
        raise ValueError("NRO sem assets (NACP)")
    offset, length = struct.unpack_from("<QQ", nro, size + 0x18)
    nacp = nro[size + offset:size + offset + length]
    if len(nacp) < 0x3070:
        raise ValueError("NACP curta")
    text = lambda b: b.split(b"\0", 1)[0].decode("utf-8")
    return text(nacp[0:0x200]), text(nacp[0x200:0x300]), text(nacp[0x3060:0x3070])


def check_path(rel: str) -> None:
    parts = PurePosixPath(rel).parts
    if not parts or any(p in ("", ".", "..") for p in parts) or rel.startswith("/"):
        raise ValueError(f"caminho inválido: {rel}")
    name = parts[-1].lower()
    if parts[0] in FORBIDDEN_DIRS or name in FORBIDDEN_NAMES or name.endswith(FORBIDDEN_SUFFIXES):
        raise ValueError(f"{rel} não pode ir no zip (dado do jogo, do console ou pessoal)")


def resources_o2r() -> bytes:
    shader = REPO / "runtime/three_ds_recomp/src/fast/shaders/opengl/default.shader.glsl"
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as z:
        for folder in ("shaders/", "shaders/opengl/"):
            z.writestr(zipfile.ZipInfo(folder, FIXED_TIME), b"")
        info = zipfile.ZipInfo("shaders/opengl/default.shader.glsl", FIXED_TIME)
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, shader.read_bytes())
    return data.getvalue()


def mod_files(mod: Path) -> dict[str, bytes]:
    romfs = mod / "romfs"
    if not romfs.is_dir() or romfs.is_symlink():
        raise ValueError(f"{mod} não tem a pasta romfs/")
    files = {}
    for path in sorted(romfs.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"link simbólico no mod: {path}")
        if path.is_file():
            files["mods/ptbr/" + path.relative_to(mod).as_posix()] = path.read_bytes()
    if not files:
        raise ValueError(f"mod vazio: {mod}")
    return files


def build(nro: Path, pack: Path, mod: Path, out: Path, version: str) -> tuple[Path, list[tuple[str, int, str]]]:
    nro_bytes = nro.read_bytes()
    name, _, nro_version = nacp_of(nro_bytes)
    if name != NACP_NAME:
        raise ValueError(f"o NRO é de {name!r}, não do MM3D (build com TRIAEVUM_SWITCH_PRODUCT=mm3d?)")
    if nro_version != version:
        raise ValueError(f"o NRO é da versão {nro_version}, não {version}")
    if pack.stat().st_size == 0:
        raise ValueError(f"pack vazio: {pack}")
    entries = {
        NRO_NAME: nro_bytes,
        "shadercache/deko3d.pack": pack.read_bytes(),
        "resources.o2r": resources_o2r(),
        **{"config/" + k: v for k, v in CONFIG.items()},
        "config/oot3d_controls.json": (REPO / "config/oot3d_controls.switch.json").read_bytes(),
        "game_language.json": (json.dumps(GAME_LANGUAGE, indent=2) + "\n").encode(),
        **mod_files(mod),
    }
    for rel in entries:
        check_path(rel)
    out.mkdir(parents=True, exist_ok=True)
    archive = out / f"mm3dre-{version}-switch.zip"
    partial = archive.with_name(archive.name + ".partial")
    listing = []
    with zipfile.ZipFile(partial, "w", zipfile.ZIP_DEFLATED) as z:
        for rel in sorted(entries):
            info = zipfile.ZipInfo(ROOT + rel, FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, entries[rel])
            listing.append((ROOT + rel, len(entries[rel]), hashlib.sha256(entries[rel]).hexdigest()))
    partial.replace(archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / "SHA256SUMS.txt").write_text(f"{digest}  {archive.name}\n")
    return archive, listing


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--nro", type=Path, required=True)
    parser.add_argument("--pack", type=Path, required=True)
    parser.add_argument("--mods-ptbr", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--version", default="0.1.0")
    args = parser.parse_args()
    try:
        archive, listing = build(args.nro, args.pack, args.mods_ptbr, args.out, args.version)
    except (ValueError, OSError) as error:
        print(f"mm3d_switch_release: {error}", file=sys.stderr)
        return 1
    print(json.dumps({"zip": str(archive), "arquivos": len(listing),
                      "bytes": sum(size for _, size, _ in listing)}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
