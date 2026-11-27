"""Testes do romfs_mod.py com RomFS nível 3 montadas à mão (sem arquivo do jogo).

    python -I tools/oot3d/ptbr/test_romfs_mod.py
"""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import romfs_mod  # noqa: E402


def nivel3(arquivos, ivfc=False):
    """RomFS nível 3 com {caminho: bytes}; sem tabelas de hash (o leitor não as usa)."""
    pastas = {'': None}
    for nome in arquivos:
        partes = nome.split('/')[:-1]
        for i in range(len(partes)):
            pastas.setdefault('/'.join(partes[:i + 1]), None)
    ordem = sorted(pastas, key=lambda p: (p.count('/'), p))
    offsets, meta_d = {}, bytearray()
    for p in ordem:  # posições primeiro (pai antes do filho)
        offsets[p] = len(meta_d)
        nome = p.split('/')[-1].encode('utf-16le') if p else b''
        meta_d += bytes(24) + nome + bytes(-len(nome) % 4)
    for p in ordem:
        pai = offsets[p.rsplit('/', 1)[0] if '/' in p else ''] if p else 0
        nome = p.split('/')[-1].encode('utf-16le') if p else b''
        struct.pack_into('<6I', meta_d, offsets[p], pai, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, len(nome))
    meta_f, dados = bytearray(), bytearray()
    for nome, conteudo in sorted(arquivos.items()):
        pasta = nome.rsplit('/', 1)[0] if '/' in nome else ''
        n = nome.split('/')[-1].encode('utf-16le')
        meta_f += struct.pack('<IIQQII', offsets[pasta], 0xFFFFFFFF, len(dados), len(conteudo), 0xFFFFFFFF,
                              len(n)) + n + bytes(-len(n) % 4)
        dados += conteudo + bytes(-len(conteudo) % 16)
    h_d = bytes(4)
    h_f = bytes(4)
    corpo = bytearray(40)
    partes = [h_d, bytes(meta_d), h_f, bytes(meta_f)]
    pos, campos = 40, []
    for parte in partes:
        campos += [pos, len(parte)]
        corpo += parte
        pos += len(parte)
    pos = (pos + 15) & ~15
    corpo += bytes(pos - len(corpo))
    struct.pack_into('<10I', corpo, 0, 40, *campos, pos)
    corpo += dados
    return (b'IVFC' + bytes(0xFFC) + bytes(corpo)) if ivfc else bytes(corpo)


ORIGINAL = {
    'message/eu/eus.gmsg': b'espanhol' * 4,
    'message/eu/eue.gmsg': b'english' * 3,
    'layout/EU_Spanish/menu.gar': b'menu es',
    'layout/Joker.gar': b'joker',
    'scene/a.zar': b'cena',
}


class RomFsMod(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())

    def tearDown(self):
        import shutil
        shutil.rmtree(self.dir, ignore_errors=True)

    def imagens(self, alterada, ivfc=True):
        a, b = self.dir / 'orig.bin', self.dir / 'alt.bin'
        a.write_bytes(nivel3(ORIGINAL, ivfc))
        b.write_bytes(nivel3(alterada, ivfc))
        return a, b

    def test_indice_le_os_caminhos(self):
        a, _ = self.imagens(ORIGINAL)
        indice = romfs_mod.indice(a)
        self.assertEqual(sorted(indice), sorted(ORIGINAL))
        with open(a, 'rb') as f:
            for nome, (offset, tamanho) in indice.items():
                f.seek(offset)
                self.assertEqual(f.read(tamanho), ORIGINAL[nome])

    def test_so_os_arquivos_trocados_vao_para_o_mod(self):
        alterada = dict(ORIGINAL)
        alterada['message/eu/eus.gmsg'] = b'portugues' * 3  # menor, no mesmo espaço
        alterada['layout/EU_Spanish/menu.gar'] = b'menu pt'
        for ivfc in (True, False):
            with self.subTest(ivfc=ivfc):
                a, b = self.imagens(alterada, ivfc)
                pasta = self.dir / f'mod-{ivfc}'
                manifesto = romfs_mod.gravar(a, b, pasta)
                self.assertEqual(sorted(manifesto), ['layout/EU_Spanish/menu.gar', 'message/eu/eus.gmsg'])
                gravados = sorted(p.relative_to(pasta).as_posix() for p in pasta.rglob('*') if p.is_file())
                self.assertEqual(gravados, ['romfs/layout/EU_Spanish/menu.gar', 'romfs/message/eu/eus.gmsg'])
                self.assertEqual((pasta / 'romfs/message/eu/eus.gmsg').read_bytes(), b'portugues' * 3)
                self.assertEqual(manifesto['layout/EU_Spanish/menu.gar'], hashlib.sha256(b'menu pt').hexdigest())

    def test_lista_de_arquivos_diferente_e_recusada(self):
        alterada = dict(ORIGINAL)
        alterada['novo.bin'] = b'x'
        a, b = self.imagens(alterada)
        with self.assertRaisesRegex(ValueError, 'arquivos diferentes'):
            romfs_mod.gravar(a, b, self.dir / 'mod')
        self.assertFalse((self.dir / 'mod').exists())

    def test_iguais_ou_pasta_existente_recusa(self):
        a, b = self.imagens(ORIGINAL)
        with self.assertRaisesRegex(ValueError, 'iguais'):
            romfs_mod.gravar(a, b, self.dir / 'mod')
        alterada = dict(ORIGINAL, **{'scene/a.zar': b'outra'})
        a, b = self.imagens(alterada)
        (self.dir / 'mod').mkdir()
        with self.assertRaisesRegex(ValueError, 'já existe'):
            romfs_mod.gravar(a, b, self.dir / 'mod')

    def test_nome_com_ponto_ponto_e_recusado(self):
        a = self.dir / 'ruim.bin'
        a.write_bytes(nivel3({'x/../fora.bin': b'a'}))
        with self.assertRaisesRegex(ValueError, 'inválido'):
            romfs_mod.indice(a)


if __name__ == '__main__':
    unittest.main()
