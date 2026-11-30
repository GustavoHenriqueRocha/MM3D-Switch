"""Testes do mm3d_switch_release.py com NRO, pack e mod sintéticos (sem arquivo do jogo).

    python3 -I tools/oot3d/test_mm3d_switch_release.py
"""
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mm3d_switch_release as release  # noqa: E402


def fake_nro(name=release.NACP_NAME, version="0.1.0"):
    """Cabeçalho NRO0 + ASET com uma NACP (nome, autor, versão)."""
    size = 0x80
    body = bytearray(size)
    body[0x10:0x14] = b"NRO0"
    struct.pack_into("<I", body, 0x18, size)
    nacp = bytearray(0x4000)
    nacp[0:len(name.encode())] = name.encode()
    nacp[0x200:0x200 + 6] = b"autor\0"
    nacp[0x3060:0x3060 + len(version)] = version.encode()
    aset = bytearray(0x38)
    aset[0:4] = b"ASET"
    struct.pack_into("<QQ", aset, 0x18, len(aset), len(nacp))
    return bytes(body + aset + nacp)


class Release(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())
        self.nro = self.dir / "nro.nro"
        self.nro.write_bytes(fake_nro())
        self.pack = self.dir / "deko3d.pack"
        self.pack.write_bytes(b"pack")
        self.mod = self.dir / "mod"
        (self.mod / "romfs/message/eu").mkdir(parents=True)
        (self.mod / "romfs/message/eu/eus.gmsg").write_bytes(b"texto pt")
        (self.mod / "romfs/layout/map").mkdir(parents=True)
        (self.mod / "romfs/layout/map/a.gar").write_bytes(b"mapa")

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def build(self, **kw):
        args = dict(nro=self.nro, pack=self.pack, mod=self.mod, out=self.dir / "out", version="0.1.0")
        args.update(kw)
        return release.build(**args)

    def test_layout_do_zip(self):
        archive, listing = self.build()
        with zipfile.ZipFile(archive) as z:
            names = z.namelist()
            self.assertEqual(names, sorted(names))
            self.assertTrue(all(n.startswith("switch/mm3dre/") for n in names))
            for wanted in ("mm3d_native_game.nro", "shadercache/deko3d.pack", "resources.o2r",
                           "config/renderer", "config/oot3d_controls.json", "game_language.json",
                           "mods/ptbr/romfs/message/eu/eus.gmsg", "mods/ptbr/romfs/layout/map/a.gar"):
                self.assertIn("switch/mm3dre/" + wanted, names)
            self.assertEqual(z.read("switch/mm3dre/config/renderer"), b"deko3d")
            self.assertIn(b'"selected": "es"', z.read("switch/mm3dre/game_language.json"))
            with zipfile.ZipFile(__import__("io").BytesIO(z.read("switch/mm3dre/resources.o2r"))) as o2r:
                self.assertIn("shaders/opengl/default.shader.glsl", o2r.namelist())
            self.assertFalse([n for n in names if "/game/" in n or n.endswith(("romfs.bin", "code.bin"))])
        self.assertEqual(len(listing), len(names))
        sums = (self.dir / "out/SHA256SUMS.txt").read_text()
        self.assertTrue(sums.endswith("  mm3dre-0.1.0-switch.zip\n"))

    def test_reproduzivel(self):
        a = self.build()[0].read_bytes()
        b = self.build()[0].read_bytes()
        self.assertEqual(a, b)

    def test_nro_de_outro_produto_ou_versao_recusado(self):
        self.nro.write_bytes(fake_nro("The Legend of Zelda: Ocarina of Time 3D Recompiled"))
        with self.assertRaisesRegex(ValueError, "não do MM3D"):
            self.build()
        self.nro.write_bytes(fake_nro(version="0.2.0"))
        with self.assertRaisesRegex(ValueError, "versão 0.2.0"):
            self.build()
        self.nro.write_bytes(b"x" * 64)
        with self.assertRaisesRegex(ValueError, "não é um NRO"):
            self.build()

    def test_arquivo_do_jogo_no_mod_recusado(self):
        for name in ("romfs.bin", "code.bin", "dump.3ds", "font_coverage.zip", "x.partial"):
            with self.subTest(name=name):
                bad = self.mod / "romfs" / name
                bad.write_bytes(b"x")
                with self.assertRaisesRegex(ValueError, "não pode ir no zip"):
                    self.build()
                bad.unlink()
        self.assertFalse((self.dir / "out/mm3dre-0.1.0-switch.zip.partial").exists())

    def test_link_no_mod_recusado(self):
        (self.mod / "romfs/link.bin").symlink_to(self.pack)
        with self.assertRaisesRegex(ValueError, "link simbólico"):
            self.build()

    def test_pastas_proibidas(self):
        for rel in ("game/romfs.bin", "game/x", "romfs-layer/layout/Joker.gar", "restoration/a",
                    "singlescreen/a.zip", "savedata/x", "logs/perf.txt", "config/update_token",
                    "import/code.bin", "../fora"):
            with self.subTest(rel=rel):
                with self.assertRaises(ValueError):
                    release.check_path(rel)
        release.check_path("mods/ptbr/romfs/message/eu/eus.gmsg")


if __name__ == "__main__":
    unittest.main()
