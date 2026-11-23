#!/usr/bin/env python3
# TriAevum: camada de RomFS do MM3D em PT-BR, com dado sintético.
#
# RomFS e Restoration são pastas montadas à mão; a base de impressões tem só os
# dois arquivos cujas edições do dekui são números soltos (Joker.gar e
# Joker.Main.gar), para a transformação de verdade rodar sem GAR real.
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import preparar_camada_ptbr as camada  # noqa: E402
import prepare_romfs_layer  # noqa: E402


def sha(data):
    return hashlib.sha256(data).hexdigest()


def blob(size, seed):
    return bytes((i * 7 + seed) & 0xFF for i in range(size))


class Fixture:
    def __init__(self, root):
        self.root = root
        self.romfs = root / 'romfs'
        self.restoration = root / 'restoration'
        self.ptbr = root / 'ptbr'
        self.files = {
            'layout/Joker.gar': blob(0x600, 1),
            'layout/Joker.Main.gar': blob(0xD100, 2),
            'layout/Joker.Main.Play.gar': blob(0x80, 3),
        }
        for name, data in self.files.items():
            path = self.romfs / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (self.restoration / 'romfs').mkdir(parents=True)
        entries = []
        for name, outputs in (('layout/Joker.gar', ('', '.mm3d-fade-source')),
                              ('layout/Joker.Main.gar', ('', '.mm3d-header-source'))):
            for suffix in outputs:
                out = prepare_romfs_layer.transform(Path(name + suffix).name, self.files[name], None)
                entries.append({'input_root': 'original', 'input': 'romfs/' + name,
                                'input_sha256': sha(self.files[name]),
                                'output': 'romfs/' + name + suffix, 'output_sha256': sha(out),
                                'size': len(out)})
        self.base = root / 'setup-fingerprints.json'
        self.base.write_text(json.dumps({
            'version': 1, 'files': entries,
            'original_action_sha256': sha(self.files['layout/Joker.Main.Play.gar'])}))
        self.ours = root / 'impressoes-ptbr.json'

    def ptbr_file(self, name, data):
        path = self.ptbr / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def run(self, out, record=False, ptbr=True, ours=None):
        return camada.main([
            '--romfs', str(self.romfs), '--restoration', str(self.restoration),
            *(['--texturas-ptbr', str(self.ptbr)] if ptbr and self.ptbr.exists() else []),
            '--camada', str(out / 'layer'), '--fontes', str(out / 'sources'),
            '--impressoes', str(ours or self.ours), '--base-impressoes', str(self.base),
            *(['--gravar-impressoes'] if record else [])])


class CamadaPtbr(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.f = Fixture(self.root)

    def tearDown(self):
        self.tmp.cleanup()

    def test_sem_texturas_reproduz_o_dekui(self):
        self.assertEqual(self.f.run(self.root / 'a', record=True), 0)
        self.assertEqual(self.f.run(self.root / 'b'), 0)
        layer = self.root / 'b' / 'layer'
        expected = prepare_romfs_layer.transform('Joker.gar', self.f.files['layout/Joker.gar'], None)
        self.assertEqual((layer / 'layout/Joker.gar').read_bytes(), expected)
        self.assertTrue((self.root / 'b' / 'sources/layout/Joker.gar.mm3d-fade-source').exists())
        self.assertFalse((layer / 'layout/Joker.gar.mm3d-fade-source').exists())
        ours = json.loads(self.f.ours.read_text())
        self.assertEqual([e['output_sha256'] for e in ours['files']],
                         [e['output_sha256'] for e in json.loads(self.f.base.read_text())['files']])

    def test_texturas_primeiro_dekui_por_cima(self):
        spanish = blob(0x40, 9)
        ptbr_main = bytearray(self.f.files['layout/Joker.Main.gar'])
        ptbr_main[0x20:0x24] = b'PTBR'
        self.f.ptbr_file('layout/EU_Spanish/Joker.Main.gar', spanish)
        self.f.ptbr_file('layout/Joker.Main.gar', bytes(ptbr_main))
        self.assertEqual(self.f.run(self.root / 'a', record=True), 0)
        self.assertEqual(self.f.run(self.root / 'b'), 0)
        layer = self.root / 'b' / 'layer'
        self.assertEqual((layer / 'layout/EU_Spanish/Joker.Main.gar').read_bytes(), spanish)
        # O dekui edita a versão PT-BR, não a do jogo.
        self.assertEqual((layer / 'layout/Joker.Main.gar').read_bytes(),
                         prepare_romfs_layer.transform('Joker.Main.gar', bytes(ptbr_main), None))
        self.assertEqual((self.root / 'b' / 'sources/layout/Joker.Main.gar.mm3d-header-source').read_bytes(),
                         prepare_romfs_layer.transform('Joker.Main.gar.mm3d-header-source', bytes(ptbr_main), None))
        ours = json.loads(self.f.ours.read_text())
        self.assertEqual(ours['texturas_ptbr']['layout/EU_Spanish/Joker.Main.gar'], sha(spanish))

    def test_textura_mudada_depois_das_impressoes_e_recusada(self):
        self.f.ptbr_file('layout/EU_Spanish/Joker.Main.gar', blob(0x40, 9))
        self.assertEqual(self.f.run(self.root / 'a', record=True), 0)
        self.f.ptbr_file('layout/EU_Spanish/Joker.Main.gar', blob(0x40, 10))
        self.assertEqual(self.f.run(self.root / 'b'), 1)
        self.assertFalse((self.root / 'b').exists() and any((self.root / 'b').iterdir()))

    def test_textura_a_mais_ou_a_menos_e_recusada(self):
        self.f.ptbr_file('layout/EU_Spanish/Joker.Main.gar', blob(0x40, 9))
        self.assertEqual(self.f.run(self.root / 'a', record=True), 0)
        self.f.ptbr_file('layout/EU_Spanish/Joker.gar', blob(0x40, 11))
        self.assertEqual(self.f.run(self.root / 'b'), 1)
        self.assertEqual(self.f.run(self.root / 'c', ptbr=False), 1)

    def test_impressoes_do_dekui_nao_servem_com_texturas_por_baixo(self):
        ptbr_main = bytearray(self.f.files['layout/Joker.Main.gar'])
        ptbr_main[0x20] ^= 0xFF
        self.f.ptbr_file('layout/Joker.Main.gar', bytes(ptbr_main))
        self.assertEqual(self.f.run(self.root / 'b', ours=self.f.base), 1)

    def test_nao_sobrescreve_camada(self):
        self.assertEqual(self.f.run(self.root / 'a', record=True), 0)
        self.assertEqual(self.f.run(self.root / 'b'), 0)
        self.assertEqual(self.f.run(self.root / 'b'), 1)

    def test_link_simbolico_nas_texturas_e_recusado(self):
        # A pasta PT-BR só pode trazer arquivos dela: um link para fora não entra na camada.
        outside = self.root / 'fora.bin'
        outside.write_bytes(b'segredo')
        (self.f.ptbr / 'layout').mkdir(parents=True)
        (self.f.ptbr / 'layout/Joker.Main.Play.SubMenu.gar').symlink_to(outside)
        self.assertEqual(self.f.run(self.root / 'a', record=True), 1)
        self.assertFalse(self.f.ours.exists())


if __name__ == '__main__':
    unittest.main()
