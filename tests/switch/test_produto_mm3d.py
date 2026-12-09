#!/usr/bin/env python3
"""Produto Switch do MM3D, sem ROM nem devkitPro.

- CMake/oot3d/switch_product.cmake: o OoT3D (padrão) não ganha definição de
  compilação nenhuma e fica na pasta oot3dre; o mm3d define a pasta mm3dre,
  TRIAEVUM_SWITCH_PRODUCT_MM3D, NACP e ícone próprios; valor errado para.
- scripts/switch/stage-mm3d.sh: monta sdmc:/switch/mm3dre a partir de dados
  sintéticos (exheader/code.bin/RomFS/NRO feitos à mão), com manifesto de
  caminhos relativos, e recusa exheader que não é do MM3D EUR e NRO do OoT3D.

Uso: python3 tests/switch/test_produto_mm3d.py
"""
import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(os.environ.get("TRIAEVUM_REPO", Path(__file__).resolve().parents[2]))
MM3D_EUR = 0x0004000000125600
OOT3D_EUR = 0x0004000000033600
PAGE = 0x1000


def cmake_product(work: Path, product: str | None) -> subprocess.CompletedProcess:
    (work / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.20)\n"
        "project(produto VERSION 9.8.7 LANGUAGES NONE)\n"
        f'include("{ROOT}/CMake/oot3d/switch_product.cmake")\n'
        "get_directory_property(defs COMPILE_DEFINITIONS)\n"
        'message(STATUS "DEFS=[${defs}]")\n'
        'message(STATUS "DIR=[${TRIAEVUM_SWITCH_SD_DIR}]")\n'
        'message(STATUS "NACP=[${TRIAEVUM_SWITCH_NACP_NAME}]")\n'
        'message(STATUS "NACP_VERSAO=[${TRIAEVUM_SWITCH_NACP_VERSION}]")\n'
        'message(STATUS "ICON=[${TRIAEVUM_SWITCH_ICON}]")\n'
        'message(STATUS "TELA_UNICA=[${TRIAEVUM_MM3D_SINGLE_SCREEN}]")\n',
        encoding="utf-8")
    command = ["cmake", "-S", str(work), "-B", str(work / "build")]
    if product is not None:
        command.append(f"-DTRIAEVUM_SWITCH_PRODUCT={product}")
    return subprocess.run(command, capture_output=True, text=True)


def field(output: str, name: str) -> str:
    start = output.index(f"{name}=[") + len(name) + 2
    return output[start:output.index("]", start)]


@unittest.skipUnless(shutil.which("cmake"), "sem cmake")
class SwitchProductCMake(unittest.TestCase):
    def test_mm3d_nacp_usa_a_versao_do_projeto(self):
        # 08/12: a v0.2.0 mudou só o project() e a NRO saiu com NACP 0.1.0.
        with tempfile.TemporaryDirectory() as tmp:
            result = cmake_product(Path(tmp), "mm3d")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(field(result.stdout, "NACP_VERSAO"), "9.8.7")

    def test_oot3d_padrao_nao_muda_nada(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = cmake_product(Path(tmp), None)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(field(result.stdout, "DEFS"), "")
            self.assertEqual(field(result.stdout, "DIR"), "/switch/oot3dre")
            self.assertEqual(field(result.stdout, "NACP"),
                             "The Legend of Zelda: Ocarina of Time 3D Recompiled")
            self.assertTrue(field(result.stdout, "ICON").endswith("res/switch/icon.jpg"))
            # A cola da tela única do MM3D não entra no build do OoT3D.
            self.assertEqual(field(result.stdout, "TELA_UNICA"), "OFF")

    def test_mm3d_pasta_nacp_e_icone_proprios(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = cmake_product(Path(tmp), "mm3d")
            self.assertEqual(result.returncode, 0, result.stderr)
            definitions = field(result.stdout, "DEFS").split(";")
            self.assertIn('TRIAEVUM_SWITCH_SD_DIR="/switch/mm3dre"', definitions)
            self.assertIn("TRIAEVUM_SWITCH_PRODUCT_MM3D=1", definitions)
            # RomFS PT-BR no arquivo do espanhol: os rótulos do dekui (tela única) seguem o PT-BR.
            self.assertIn("TRIAEVUM_MM3D_SPANISH_ARCHIVE_PTBR=1", definitions)
            self.assertEqual(field(result.stdout, "DIR"), "/switch/mm3dre")
            self.assertIn("Majora's Mask 3D", field(result.stdout, "NACP"))
            icon = Path(field(result.stdout, "ICON"))
            self.assertEqual(icon.parent.name, "mm3d")
            self.assertTrue((ROOT / "res/switch/mm3d/icon.jpg").is_file())
            # O produto MM3D compila a tela única (ligada pelo argv do NRO).
            self.assertEqual(field(result.stdout, "TELA_UNICA"), "ON")

    def test_produto_desconhecido_para(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = cmake_product(Path(tmp), "sm3dl")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("use oot3d ou mm3d", result.stderr)


def synthetic_exheader(title_id: int) -> bytes:
    data = bytearray(0x400)
    data[0:5] = b"Joker"
    for offset, address in ((0x10, 0x00100000), (0x20, 0x00101000), (0x30, 0x00102000)):
        struct.pack_into("<III", data, offset, address, 1, 0x800)
    struct.pack_into("<I", data, 0x1C, 0x4000)      # pilha
    struct.pack_into("<I", data, 0x3C, 0x100)       # BSS
    struct.pack_into("<Q", data, 0x200, title_id)
    return bytes(data)


def synthetic_nro(name: str) -> bytes:
    data = bytearray(0x40)
    data[16:20] = b"NRO0"
    return bytes(data) + name.encode() + b"\0" * 16


class StageMm3d(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.work = base / "conv" / "mm3d"
        extract = self.work / "extract"
        (extract / "exefs").mkdir(parents=True)
        (extract / "exheader.bin").write_bytes(synthetic_exheader(MM3D_EUR))
        (extract / "code.bin").write_bytes(b"\xAA" * 3 * PAGE)
        (extract / "romfs.bin").write_bytes(struct.pack("<I", 0x28) + b"\0" * 0x1FC)
        (extract / "exefs" / "icon").write_bytes(b"SMDH")
        self.romfs_ptbr = base / "romfs-ptbr.bin"
        self.romfs_ptbr.write_bytes(struct.pack("<I", 0x28) + b"PT" * 0xFE)
        self.pack = base / "deko3d.mm3d-previsto.pack"
        self.pack.write_bytes(b"DKPK")
        self.nro = base / "oot3d_native_game.nro"
        self.nro.write_bytes(synthetic_nro("The Legend of Zelda: Majora's Mask 3D Recompiled"))
        self.sd = base / "sd"

    def tearDown(self):
        self.tmp.cleanup()

    def stage(self, *extra: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            ["bash", str(ROOT / "scripts/switch/stage-mm3d.sh"), "--nro", str(self.nro),
             "--work", str(self.work), "--sd", str(self.sd), *extra],
            capture_output=True, text=True)

    def test_monta_a_pasta_do_mm3d(self):
        result = self.stage("--romfs", str(self.romfs_ptbr), "--pack", str(self.pack))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        dest = self.sd / "switch" / "mm3dre"
        self.assertFalse((self.sd / "switch" / "oot3dre").exists())
        self.assertEqual((dest / "mm3d_native_game.nro").read_bytes(), self.nro.read_bytes())
        self.assertEqual((dest / "game" / "romfs.bin").read_bytes(), self.romfs_ptbr.read_bytes())
        self.assertEqual((dest / "shadercache" / "deko3d.pack").read_bytes(), b"DKPK")
        self.assertEqual((dest / "game" / "exefs" / "icon").read_bytes(), b"SMDH")
        self.assertEqual((dest / "config" / "renderer").read_text(), "deko3d")
        self.assertTrue((dest / "config" / "oot3d_controls.json").is_file())
        self.assertTrue((dest / "resources.o2r").is_file())
        self.assertTrue((dest / "savedata").is_dir())
        for only_oot3d in ("grass", "lighting", "fps60", "unlock_master_quest",
                           "topscreen_ui.json", "atlas_overrides.o3tu", "texture_pack"):
            self.assertFalse((dest / "config" / only_oot3d).exists(), only_oot3d)
        manifest = json.loads((dest / "game" / "oot3d_native_process_manifest.json").read_text())
        self.assertEqual(manifest["process"]["title_id"], MM3D_EUR)
        source = manifest["source"]
        self.assertEqual((source["code_bin_path"], source["exheader_path"],
                          source["romfs_image_path"], source["exefs_directory"]),
                         ("code.bin", "exheader.bin", "romfs.bin", "exefs"))
        self.assertEqual(source["romfs_image_file_size"], self.romfs_ptbr.stat().st_size)

    def layer(self) -> Path:
        layer = Path(self.tmp.name) / "romfs-layer"
        (layer / "layout").mkdir(parents=True)
        (layer / "layout" / "Joker.Main.New.gar").write_bytes(b"GAR\x02hud")
        return layer

    def test_monta_a_camada_de_romfs(self):
        # Camada da tela única (preparar_camada_ptbr.py) em sdmc:/switch/mm3dre/romfs-layer,
        # trocada inteira: um arquivo de uma camada velha não sobra.
        layer = self.layer()
        stale = self.sd / "switch" / "mm3dre" / "romfs-layer" / "layout" / "velho.gar"
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b"velho")
        result = self.stage("--romfs-layer", str(layer))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        dest = self.sd / "switch" / "mm3dre" / "romfs-layer"
        self.assertEqual((dest / "layout" / "Joker.Main.New.gar").read_bytes(), b"GAR\x02hud")
        self.assertFalse(stale.exists())

    def test_sem_camada_nao_cria_a_pasta(self):
        result = self.stage()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse((self.sd / "switch" / "mm3dre" / "romfs-layer").exists())

    def test_recusa_camada_com_link_simbolico(self):
        layer = self.layer()
        (layer / "layout" / "fora.gar").symlink_to(self.nro)
        result = self.stage("--romfs-layer", str(layer))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("link simbólico", result.stderr)
        self.assertFalse((self.sd / "switch").exists())

    def test_recusa_exheader_que_nao_e_do_mm3d(self):
        (self.work / "extract" / "exheader.bin").write_bytes(synthetic_exheader(OOT3D_EUR))
        result = self.stage()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("não é do MM3D EUR", result.stderr)
        self.assertFalse((self.sd / "switch").exists())

    def test_recusa_nro_do_oot3d(self):
        self.nro.write_bytes(synthetic_nro("The Legend of Zelda: Ocarina of Time 3D Recompiled"))
        result = self.stage()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("NACP do NRO não é o do MM3D", result.stderr)
        self.assertFalse((self.sd / "switch").exists())


if __name__ == "__main__":
    unittest.main()
