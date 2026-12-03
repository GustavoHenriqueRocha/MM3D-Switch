#!/usr/bin/env python3
"""Regressão: LTO do whole-AOT em etapas (scripts/switch/lto-em-etapas.sh).

Problema (03/12/2026): o link LTO do MM3D passa de 5 GB mesmo com -flto=1 (o WPA
precisa do programa inteiro na memória) e, com 6 GB num cgroup de WSL de 8 GB, o
Ryzen saiu do ar (Kernel-Power 41). Pedido do Gustavo: fazer por etapas. O script
regrava o arquivo .a de objetos LTO como N objetos comuns, cada um um LTO parcial
(-r -flinker-output=nolto-rel) de um grupo de membros; o link final fica sem LTO.

Dado sintético: quatro .c pequenos compilados com o gcc do PC (-flto
-fno-fat-lto-objects); nada do jogo nem do devkitA64.
"""
from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts/switch/lto-em-etapas.sh"
FONTES = {
    "a.c": "int b(int); int a(int x) { return b(x) + 1; }\n",
    "b.c": "int b(int x) { return x * 3; }\n",
    "c.c": "int d(int); int c(int x) { return d(x) - 2; }\n",
    "d.c": "int d(int x) { return x << 4; }\n",
}
MAIN = '#include <stdio.h>\nint a(int); int c(int);\nint main(void) { printf("%d %d\\n", a(5), c(5)); return 0; }\n'


def tem_lto(objeto: Path) -> bool:
    secoes = subprocess.run(["objdump", "-h", str(objeto)], capture_output=True, text=True, check=True).stdout
    return ".gnu.lto" in secoes


@unittest.skipUnless(shutil.which("gcc") and shutil.which("gcc-ar") and shutil.which("objdump"), "sem gcc/gcc-ar/objdump")
class LtoEmEtapasTest(unittest.TestCase):
    def setUp(self) -> None:
        self.dir = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.dir)
        objetos = []
        for nome, texto in FONTES.items():
            (self.dir / nome).write_text(texto)
            objeto = self.dir / nome.replace(".c", ".o")
            subprocess.run(["gcc", "-O2", "-flto", "-fno-fat-lto-objects", "-c", nome, "-o", objeto.name],
                           cwd=self.dir, check=True)
            objetos.append(objeto.name)
        self.arquivo = self.dir / "libshards.a"
        subprocess.run(["gcc-ar", "rcs", self.arquivo.name, *objetos], cwd=self.dir, check=True)

    def rodar(self, grupos: int) -> subprocess.CompletedProcess[str]:
        return subprocess.run(["bash", str(SCRIPT), str(self.arquivo), str(grupos), "gcc", "gcc-ar", "--", "-O2", "-flto=1"],
                              capture_output=True, text=True)

    def membros(self) -> list[str]:
        return subprocess.run(["gcc-ar", "t", str(self.arquivo)], capture_output=True, text=True, check=True).stdout.split()

    def test_dois_grupos_viram_objetos_comuns(self) -> None:
        r = self.rodar(2)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(self.membros()), ["grupo_1.o", "grupo_2.o"])
        saida = self.dir / "x"
        saida.mkdir()
        subprocess.run(["gcc-ar", "x", str(self.arquivo)], cwd=saida, check=True)
        for membro in self.membros():
            self.assertFalse(tem_lto(saida / membro), f"{membro} ainda tem LTO")

    def test_inline_dentro_do_grupo(self) -> None:
        self.assertEqual(self.rodar(2).returncode, 0)
        saida = self.dir / "x"
        saida.mkdir()
        subprocess.run(["gcc-ar", "x", str(self.arquivo)], cwd=saida, check=True)
        dis = subprocess.run(["objdump", "-d", str(saida / "grupo_1.o")], capture_output=True, text=True, check=True).stdout
        corpo_a = dis.split("<a>:", 1)[1].split("\n\n", 1)[0]
        self.assertNotIn("call", corpo_a, "a() devia ter absorvido b(), que está no mesmo grupo")

    def test_programa_liga_sem_lto_e_roda_igual(self) -> None:
        self.assertEqual(self.rodar(2).returncode, 0)
        (self.dir / "main.c").write_text(MAIN)
        subprocess.run(["gcc", "-O2", "main.c", self.arquivo.name, "-o", "prog"], cwd=self.dir, check=True)
        saida = subprocess.run([str(self.dir / "prog")], capture_output=True, text=True, check=True).stdout
        self.assertEqual(saida, "16 78\n")

    def test_grupos_invalidos_falham_sem_mexer_no_arquivo(self) -> None:
        antes = self.arquivo.read_bytes()
        for grupos in ("0", "5", "x"):
            with self.subTest(grupos=grupos):
                r = subprocess.run(["bash", str(SCRIPT), str(self.arquivo), grupos, "gcc", "gcc-ar", "--", "-O2"],
                                   capture_output=True, text=True)
                self.assertNotEqual(r.returncode, 0)
                self.assertEqual(self.arquivo.read_bytes(), antes)

    def test_falha_no_link_parcial_mantem_o_arquivo(self) -> None:
        antes = self.arquivo.read_bytes()
        r = subprocess.run(["bash", str(SCRIPT), str(self.arquivo), "2", "gcc", "gcc-ar", "--", "-flag-que-nao-existe"],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(self.arquivo.read_bytes(), antes)


if __name__ == "__main__":
    unittest.main()
