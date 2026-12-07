#!/usr/bin/env python3
"""Regressão: o índice de sintomas (docs/sintomas.md) não aponta para lugar nenhum.

Pedido (03/12/2026, ideia do Peanuts Native): ir da linha do log, ou do que se vê na
tela, até a pesquisa, a armadilha ou o commit que explicam. Um índice com link quebrado
ou entrada sem causa manda a pessoa para o lugar errado, então o teste confere:
- todo link relativo aponta para um arquivo do repo, e a âncora (#...) para um título dele;
- toda entrada tem o formato sintoma → causa → onde ver (duas setas e um link).

Só lê arquivos do repo; nenhum dado do jogo.
"""
from __future__ import annotations

import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
INDICE = REPO / "docs/sintomas.md"
LINK_RE = re.compile(r"\[[^\]]+\]\(([^)\s]+)\)")


def ancora(titulo: str) -> str:
    """Âncora no estilo do GitHub: minúsculas, sem pontuação, espaço vira hífen."""
    t = titulo.strip().lower()
    t = re.sub(r"[^\w\- ]", "", t)
    return t.replace(" ", "-")


def ancoras(arquivo: Path) -> set[str]:
    return {ancora(m.group(1)) for m in re.finditer(r"^#+ (.+)$", arquivo.read_text(encoding="utf-8"), re.M)}


def entradas(texto: str) -> list[str]:
    return [l for l in texto.splitlines() if l.startswith("- **")]


class TesteIndiceSintomas(unittest.TestCase):
    def test_existe(self) -> None:
        self.assertTrue(INDICE.is_file(), "docs/sintomas.md não existe")

    def test_links_existem(self) -> None:
        texto = INDICE.read_text(encoding="utf-8")
        for alvo in LINK_RE.findall(texto):
            if alvo.startswith(("http://", "https://")):
                continue
            caminho, _, frag = alvo.partition("#")
            arquivo = (INDICE.parent / caminho).resolve() if caminho else INDICE
            with self.subTest(link=alvo):
                self.assertTrue(arquivo.is_file(), f"link quebrado: {alvo}")
                if frag:
                    self.assertIn(frag, ancoras(arquivo), f"âncora inexistente: {alvo}")

    def test_entrada_tem_sintoma_causa_e_onde(self) -> None:
        linhas = entradas(INDICE.read_text(encoding="utf-8"))
        self.assertGreater(len(linhas), 0, "índice sem entradas")
        for linha in linhas:
            with self.subTest(entrada=linha[:60]):
                self.assertGreaterEqual(linha.count("→"), 2, "falta sintoma → causa → onde ver")
                self.assertRegex(linha, r"\]\(|commit [0-9a-f]{8}", "entrada sem link nem commit")

    def test_ancora_estilo_github(self) -> None:
        self.assertEqual(ancora("Armadilhas conhecidas"), "armadilhas-conhecidas")
        self.assertEqual(ancora("Console: trava, crash"), "console-trava-crash")


if __name__ == "__main__":
    unittest.main()
