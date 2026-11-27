"""A tabela de impressões da camada do dekui em mm3d_console_assets.cpp é a do impressoes-ptbr.json.

    python3 -I tests/switch/test_mm3d_console_assets.py

O console monta a camada (romfs-layer/) com os arquivos do jogador e confere entrada e saída por
esta tabela; o JSON é a fonte (gerado pelo preparar_camada_ptbr.py no PC). Fica de fora só o que
não vai para a camada: as fontes de reedição do dekui (*.mm3d-*-source).
"""
import json
from pathlib import Path
import re
import unittest

REPO = Path(__file__).resolve().parents[2]
CPP = REPO / 'tools/oot3d/native_game_runtime/mm3d_console_assets.cpp'
JSON = REPO / 'titles/mm3d/dekui/setup/impressoes-ptbr.json'
LINHA = re.compile(r'\{"([^"]+)", (true|false), "([^"]+)", "([0-9a-f]{64})", "([0-9a-f]{64})", (\d+)\},')


def tabela(texto):
    corpo = texto.split('constexpr LayerFile kDekuiLayerFiles[] = {', 1)[1].split('};', 1)[0]
    return [(m[0], m[1] == 'true', m[2], m[3], m[4], int(m[5])) for m in LINHA.findall(corpo)]


def esperado(doc):
    saida = []
    for e in doc['files']:
        if '.mm3d-' in e['output']:
            continue
        saida.append((e['output'].removeprefix('romfs/'), e['input_root'] == 'restoration',
                      e['input'].removeprefix('romfs/'), e['input_sha256'], e['output_sha256'], e['size']))
    return saida


class Impressoes(unittest.TestCase):
    def test_tabela_igual_ao_json(self):
        doc = json.loads(JSON.read_text())
        texto = CPP.read_text()
        self.assertFalse(doc['hud_16_9'], 'o console monta o Hud2 no quadro nativo (hud_16_9 = false)')
        self.assertEqual(tabela(texto), esperado(doc))
        acao = re.search(r'kOriginalActionSha256 = "([0-9a-f]{64})"', texto)[1]
        self.assertEqual(acao, doc['original_action_sha256'])

    def test_tabela_trocada_e_detectada(self):
        doc = json.loads(JSON.read_text())
        texto = CPP.read_text().replace(esperado(doc)[0][4], '0' * 64, 1)
        self.assertNotEqual(tabela(texto), esperado(doc))


if __name__ == '__main__':
    unittest.main()
