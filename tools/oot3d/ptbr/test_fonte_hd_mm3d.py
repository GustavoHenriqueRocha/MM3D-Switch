"""Regressões do pacote de fonte HD do MM3D (dados sintéticos, sem nada do jogo): python -I test_fonte_hd_mm3d.py"""
import io, json, struct, sys, unittest, zipfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from fonte_hd_mm3d import DENSIDADE, ler, escrever, preparar


def gzfx(glifos):
    """GZFX mínima: 1 folha A4 16x16 com células 8x8; glifos = {código: (célula, tinta 0-15)}."""
    cabecalho, ps, cs = 48, 8, 12
    chars = cabecalho + ps
    offset = chars + len(glifos) * cs
    folha = bytearray(16 * 16 // 2)
    for celula, tinta in glifos.values():
        esquerda, topo = (celula & 255) * 8, (celula >> 8) * 8
        for y in range(1, 7):  # tinta nas linhas 1-6, colunas 2-5
            for x in range(2, 6):
                escrever(folha, esquerda + x, topo + y, 16, tinta)
    d = bytearray(offset) + folha
    d[0:4] = b'GZFX'
    struct.pack_into('<HHH', d, 8, cabecalho, ps, cs)
    struct.pack_into('<II', d, 16, 1, len(glifos))
    struct.pack_into('<H', d, 28, 2)
    struct.pack_into('<HH', d, 38, 8, 8)
    struct.pack_into('<IHH', d, cabecalho, offset, 16, 16)
    for i, (codigo, (celula, _)) in enumerate(sorted(glifos.items())):
        struct.pack_into('<IHHHH', d, chars + i * cs, codigo, 8, 0, 8, celula)
    return bytes(d)


class Morton(unittest.TestCase):
    def test_ida_e_volta(self):
        a = bytearray(128)
        for y in range(16):
            for x in range(16):
                escrever(a, x, y, 16, (x + y) % 16)
        for y in range(16):
            for x in range(16):
                self.assertEqual(ler(a, x, y, 16), (x + y) % 16)


class Pacote(unittest.TestCase):
    def test_fonte_invalida(self):
        with self.assertRaises(ValueError):
            preparar(b'', b'')

    def test_celula_trocada_e_resto_ampliado(self):
        nativa = gzfx({ord('A'): (0, 3), ord('B'): (1, 3)})
        fonte_hd = self.qbf_valido()
        pacote, manifesto = preparar(nativa, fonte_hd)
        self.assertEqual(manifesto['format'], 'triaevum_static_font_coverage_v1')
        self.assertEqual(manifesto['replaced_cells'], 1)  # só o 'A' existe na fonte HD
        folha = manifesto['sheets'][0]
        self.assertEqual((folha['width'], folha['height'], folha['density']), (16, 16, DENSIDADE))
        with zipfile.ZipFile(io.BytesIO(pacote)) as z:
            self.assertEqual(z.read(folha['native_file']), nativa[-128:])
            cobertura = z.read(folha['coverage_file'])
        lado = 16 * DENSIDADE
        self.assertEqual(len(cobertura), lado * lado // 2)
        # 'B' (célula 1) fica nativo ampliado: tinta 3 no centro dele
        self.assertEqual(ler(cobertura, (8 + 3) * DENSIDADE, 3 * DENSIDADE, lado), 3)
        # 'A' (célula 0) vem da fonte HD cheia: tinta 15 no centro
        self.assertEqual(ler(cobertura, 3 * DENSIDADE, 3 * DENSIDADE, lado), 15)
        json.dumps(manifesto)

    def qbf_valido(self):
        """QBF de um glifo cheio (código 'A') no formato que o parse_qbf aceita."""
        from qbf_font import parse_qbf
        tamanho = 32
        d = bytearray(24 + tamanho * tamanho // 2)
        d[0:4] = b'QBF1'
        d[4:24] = bytes([1, 0, 1, 0, ord('A'), 0, 0, 0, 4, tamanho, tamanho, 2, ord('A'), 0, 0, 0, 0, 0, 0, 0])
        d[24:] = b'\xff' * (tamanho * tamanho // 2)
        parse_qbf(bytes(d))
        return bytes(d)


if __name__ == '__main__':
    unittest.main()
