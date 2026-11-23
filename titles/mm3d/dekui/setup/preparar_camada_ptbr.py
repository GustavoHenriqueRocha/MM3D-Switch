#!/usr/bin/env python3
# TriAevum: a camada de RomFS da tela única do MM3D em PT-BR.
# SPDX-License-Identifier: GPL-2.0-or-later
"""Camada de RomFS do MM3D: texturas PT-BR primeiro, dekui por cima.

Monta a pasta que a janela serve por cima do RomFS do título
(--title-romfs-layer; no Switch sdmc:/switch/mm3dre/romfs-layer):

  1. os arquivos da pasta de texturas PT-BR (--texturas-ptbr, espelhando os
     caminhos da RomFS) entram primeiro;
  2. as edições do dekui (prepare_romfs_layer.py, do upstream) vão por cima: o
     dekui lê cada layout pela visão "RomFS + texturas PT-BR", então um layout
     que as duas tocam é a versão PT-BR com as edições do dekui.

As impressões digitais são as nossas (--impressoes, padrão impressoes-ptbr.json):
as do dekui (setup-fingerprints.json) valem só para os arquivos do jogo, e uma
textura PT-BR muda a entrada e a saída. --gravar-impressoes as refaz a partir
das do dekui (mesmas entradas e saídas, hashes da base nova) e da lista das
texturas; sem ele, tudo é conferido antes de escrever e nada é escrito se um
hash não bate. O Hud2 fica no quadro nativo de 400 (sem o deslocamento 16:9
do dekui no Joker.Main.New.gar) até o renderer desenhar fora da tela;
--hud-16-9 volta ao do dekui. Nenhum arquivo do jogo, do Restoration ou das texturas entra no
git: só os hashes.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import prepare_romfs_layer  # noqa: E402
from prepare_romfs_layer import RomFs, digest, transform  # noqa: E402


def texture_files(directory):
    """{caminho na RomFS: bytes} da pasta PT-BR; recusa link e o que não é arquivo."""
    if directory is None:
        return {}
    files = {}
    for path in sorted(directory.rglob('*')):
        if path.is_symlink():
            raise ValueError(f'link simbólico nas texturas PT-BR: {path}')
        if path.is_dir():
            continue
        if not path.is_file():
            raise ValueError(f'não é arquivo comum: {path}')
        files[PurePosixPath(*path.relative_to(directory).parts).as_posix()] = path.read_bytes()
    return files


class PtbrRomFs:
    """A RomFS do título vista com as texturas PT-BR por cima."""

    def __init__(self, romfs, textures):
        self.romfs = romfs
        self.textures = textures

    def read(self, name):
        if name in self.textures:
            return self.textures[name]
        return self.romfs.read(name)


def record(base, view, restoration, textures, widescreen):
    """Nossas impressões: as entradas e saídas do dekui sobre a base nova."""
    files = []
    for entry in base['files']:
        if not entry['output'].startswith('romfs/'):
            continue
        relative = entry['input'][len('romfs/'):]
        data = (view.read(relative) if entry['input_root'] == 'original'
                else (restoration / 'romfs' / relative).read_bytes())
        if entry['input_root'] != 'original' and digest(data) != entry['input_sha256']:
            raise ValueError(f'Restoration diferente do que o dekui pede: {entry["input"]}')
        play = view.read('layout/Joker.Main.Play.gar')
        out = transform(PurePosixPath(entry['output']).name, data, play, widescreen)
        files.append({**entry, 'input_sha256': digest(data), 'output_sha256': digest(out),
                      'size': len(out)})
    return {
        'format': 'triaevum_mm3d_romfs_layer_ptbr_v1',
        'base': {'version': base.get('version'), 'description': 'setup-fingerprints.json do dekui'},
        'files': files,
        'original_action_sha256': digest(view.read('layout/Joker.Main.Play.gar')),
        'texturas_ptbr': {name: digest(data) for name, data in textures.items()},
        'hud_16_9': widescreen,
    }


def build(romfs, restoration, textures_dir, layer, sources, ours_path, base_path, rewrite, widescreen=False):
    textures = texture_files(textures_dir)
    view = PtbrRomFs(romfs, textures)
    if rewrite:
        ours = record(json.loads(base_path.read_text()), view, restoration, textures, widescreen)
    else:
        ours = json.loads(ours_path.read_text())
        if ours.get('hud_16_9', True) != widescreen:
            raise ValueError('as impressões são do outro quadro do Hud2 '
                             f'(hud_16_9={ours.get("hud_16_9", True)}); refaça com --gravar-impressoes')
        expected = ours.get('texturas_ptbr', {})
        if sorted(expected) != sorted(textures):
            raise ValueError('as texturas PT-BR não são as das impressões '
                             f'(a mais: {sorted(set(textures) - set(expected))}, '
                             f'faltam: {sorted(set(expected) - set(textures))})')
        for name, data in textures.items():
            if digest(data) != expected[name]:
                raise ValueError(f'textura PT-BR diferente das impressões: {name}')
    for target in (layer, sources):
        if target.exists():
            raise ValueError(f'{target} já existe; não sobrescrevo')
    layer.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix='.camada-ptbr-', dir=layer.parent))
    try:
        # 1. texturas PT-BR
        for name, data in textures.items():
            path = stage / 'layer' / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (stage / 'layer').mkdir(exist_ok=True)
        # 2. dekui por cima (confere entradas e saídas com as nossas impressões)
        count = prepare_romfs_layer.prepare(view, restoration, stage / 'dekui', stage / 'sources',
                                            manifest=ours, widescreen=widescreen)
        for path in sorted((stage / 'dekui').rglob('*')):
            if path.is_file():
                target = stage / 'layer' / path.relative_to(stage / 'dekui')
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)
        if rewrite:
            ours_path.write_text(json.dumps(ours, indent=1, sort_keys=True) + '\n')
        (stage / 'layer').rename(layer)
        if (stage / 'sources').exists():
            (stage / 'sources').rename(sources)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
    return len(textures), count


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--romfs', type=Path, required=True,
                        help='RomFS do título (imagem ou pasta extraída), já com o texto PT-BR')
    parser.add_argument('--romfs-offset', type=lambda v: int(v, 0), default=0x1000)
    parser.add_argument('--restoration', type=Path, required=True,
                        help='pasta com romfs/ do HD HUD do Project Restoration '
                             '(mm3d_big_screen_layout_779512b)')
    parser.add_argument('--texturas-ptbr', type=Path,
                        help='arquivos PT-BR nos caminhos da RomFS (entram primeiro)')
    parser.add_argument('--camada', type=Path, required=True, help='pasta da camada a criar')
    parser.add_argument('--fontes', type=Path, required=True,
                        help='originais que o dekui guarda para reeditar (fora da camada)')
    parser.add_argument('--impressoes', type=Path, default=HERE / 'impressoes-ptbr.json')
    parser.add_argument('--base-impressoes', type=Path, default=HERE / 'setup-fingerprints.json')
    parser.add_argument('--hud-16-9', action='store_true',
                        help='Hud2 nas margens do 16:9, como o dekui (o renderer precisa desenhar fora da '
                             'tela; sem isso, o Hud2 fica no quadro nativo de 400)')
    parser.add_argument('--gravar-impressoes', action='store_true',
                        help='refaz --impressoes com a base atual (texturas novas)')
    args = parser.parse_args(argv)
    try:
        textures, count = build(RomFs(args.romfs, args.romfs_offset), args.restoration,
                                args.texturas_ptbr, args.camada, args.fontes, args.impressoes,
                                args.base_impressoes, args.gravar_impressoes, args.hud_16_9)
    except (ValueError, OSError, KeyError) as error:
        print(f'preparar_camada_ptbr: {error}', file=sys.stderr)
        return 1
    print(f'preparar_camada_ptbr: {textures} texturas PT-BR + {count} arquivos do dekui conferidos')
    return 0


if __name__ == '__main__':
    sys.exit(main())
