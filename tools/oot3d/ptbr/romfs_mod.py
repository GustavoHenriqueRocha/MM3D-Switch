"""Mod de RomFS a partir de duas RomFS: os arquivos que a alterada mudou, nos caminhos da RomFS.

    python -I romfs_mod.py <romfs original> <romfs alterada> <pasta do mod>

Grava <pasta do mod>/romfs/<caminho> de cada arquivo cujo conteúdo difere (no MM3D, o PT-BR:
~/oot3d-work/conv/mm3d/extract/romfs.bin × ~/oot3d-work/conv/mm3d-ptbr/romfs-ptbr.bin → mods/ptbr/,
que o NRO põe por cima do game/romfs.bin importado do cartucho; oot3d_romfs_mod_layers.h).
As duas RomFS precisam ter a mesma lista de arquivos (o PT-BR troca no lugar). A pasta do mod
não pode existir: nada é sobrescrito. Aceita imagem IVFC (nível 3 em 0x1000) ou nível 3 puro.
"""
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import struct
import sys
import tempfile


def _u32(b, p):
    return struct.unpack_from('<I', b, p)[0]


def indice(caminho):
    """→ {caminho na RomFS: (offset absoluto, tamanho)}."""
    with open(caminho, 'rb') as f:
        base = 0x1000 if f.read(4) == b'IVFC' else 0
        f.seek(base)
        h = f.read(40)
        if len(h) != 40 or _u32(h, 0) != 40:
            raise ValueError(f'{caminho}: cabeçalho do nível 3 da RomFS inválido')
        f.seek(base + _u32(h, 12))
        dirs = f.read(_u32(h, 16))
        f.seek(base + _u32(h, 28))
        files = f.read(_u32(h, 32))
        dados = base + _u32(h, 36)
    pastas, p = {}, 0
    while p < len(dirs):
        n = _u32(dirs, p + 20)
        pastas[p] = (_u32(dirs, p), dirs[p + 24:p + 24 + n].decode('utf-16le'))
        p += (24 + n + 3) & ~3

    def caminho_de(d):
        partes = []
        while d != 0:
            if d not in pastas:
                raise ValueError(f'{caminho}: pasta {d:#x} fora da tabela')
            partes.append(pastas[d][1])
            d = pastas[d][0]
        return '/'.join(reversed(partes))

    saida, p = {}, 0
    while p < len(files):
        pai, _, offset, tamanho, _, n = struct.unpack_from('<IIQQII', files, p)
        nome = files[p + 32:p + 32 + n].decode('utf-16le')
        alvo = (caminho_de(pai) + '/' + nome).lstrip('/')
        partes = PurePosixPath(alvo).parts
        if not nome or any(x in ('', '.', '..') or '\\' in x for x in partes) or alvo in saida:
            raise ValueError(f'{caminho}: nome de arquivo inválido ou repetido: {alvo!r}')
        saida[alvo] = (dados + offset, tamanho)
        p += (32 + n + 3) & ~3
    return saida


def _ler(f, onde):
    f.seek(onde[0])
    dados = f.read(onde[1])
    if len(dados) != onde[1]:
        raise ValueError('RomFS cortada')
    return dados


def diferencas(original, alterada):
    """→ [(caminho, bytes da alterada)] dos arquivos que mudaram, em ordem de caminho."""
    a, b = indice(original), indice(alterada)
    if sorted(a) != sorted(b):
        raise ValueError(f'as RomFS têm arquivos diferentes (a mais: {sorted(set(b) - set(a))[:5]}, '
                         f'faltam: {sorted(set(a) - set(b))[:5]})')
    saida = []
    with open(original, 'rb') as fa, open(alterada, 'rb') as fb:
        for nome in sorted(a):
            novo = _ler(fb, b[nome])
            if a[nome][1] != b[nome][1] or _ler(fa, a[nome]) != novo:
                saida.append((nome, novo))
    return saida


def gravar(original, alterada, pasta):
    """Grava <pasta>/romfs/... → manifesto {caminho: sha256}; nada é escrito se falhar."""
    pasta = Path(pasta)
    if pasta.exists():
        raise ValueError(f'{pasta} já existe; não sobrescrevo')
    trocados = diferencas(original, alterada)
    if not trocados:
        raise ValueError('as duas RomFS são iguais: o mod ficaria vazio')
    pasta.parent.mkdir(parents=True, exist_ok=True)
    etapa = Path(tempfile.mkdtemp(prefix='.romfs-mod-', dir=pasta.parent))
    try:
        for nome, dados in trocados:
            destino = etapa / 'romfs' / nome
            destino.parent.mkdir(parents=True, exist_ok=True)
            destino.write_bytes(dados)
        etapa.rename(pasta)
    finally:
        shutil.rmtree(etapa, ignore_errors=True)
    return {nome: hashlib.sha256(dados).hexdigest() for nome, dados in trocados}


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    try:
        manifesto = gravar(*sys.argv[1:])
    except (ValueError, OSError) as erro:
        sys.exit(f'romfs_mod: {erro}')
    total = sum((Path(sys.argv[3]) / 'romfs' / n).stat().st_size for n in manifesto)
    print(json.dumps({'arquivos': len(manifesto), 'bytes': total}))
