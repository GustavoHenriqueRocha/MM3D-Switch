#!/usr/bin/env python3
"""Testes do deko3d_shader_pack.py com GLSL sintético (sem jogo, sem uam).

  python3 tools/oot3d/test_deko3d_shader_pack.py

Iluminação morta (07/12, MM3D): o gerador emite a iluminação por fragmento sempre que o registro do PICA a
liga, mesmo quando nenhum estágio do combinador lê primary/secondary_fragment_color. O uam não corta esse
trecho (4736 contra 2112 bytes de Maxwell no frag_6f627dda91701622). O pacote compila o texto sem ele e guarda
com a chave do texto original, que é a que o jogo procura.
"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import deko3d_shader_pack as pack  # noqa: E402

CABECA = "#version 430\nlayout(location=0) out vec4 pica_color;\nvoid main() {\n"
LUZ = ("    precise vec4 pica_diffuse_sum = vec4(0.0, 0.0, 0.0, 1.0);\n"
       "    precise vec4 pica_specular_sum = vec4(0.0, 0.0, 0.0, 1.0);\n"
       "    vec3 pica_surface_normal, pica_surface_tangent;\n"
       "    precise vec3 pica_lighting_normal = vec3(0.0);\n"
       "    vec3 normal = pica_lighting_normal;\n"
       "    PicaLightingProgram lp = pica_lighting_constant_program;\n"
       "    for (uint slot = 0u; slot < lp.control.x; ++slot) {\n"
       "        pica_diffuse_sum.rgb += vec3(1.0);\n"
       "    }\n"
       "    primary_fragment_color = clamp(pica_diffuse_sum, vec4(0.0), vec4(1.0));\n"
       "    secondary_fragment_color = clamp(pica_specular_sum, vec4(0.0), vec4(1.0));\n")
PONTO = "    // OOT3D_PICA_LIGHTING_EXTENSION_POINT\n"


def shader(cauda: str) -> bytes:
    return (CABECA + LUZ + PONTO + cauda + "}\n").encode()


class IluminacaoMorta(unittest.TestCase):
    def test_corta_quando_o_combinador_nao_le_a_luz(self):
        texto = shader("    pica_color = texture(pica_texture0, vec2(0.0));\n")
        cortado = pack.strip_dead_lighting(texto)
        self.assertNotIn(b"for (uint slot", cortado)
        self.assertNotIn(b"pica_diffuse_sum", cortado)
        self.assertIn(PONTO.encode(), cortado)
        self.assertTrue(cortado.startswith(CABECA.encode()))
        self.assertTrue(cortado.endswith(b"vec2(0.0));\n}\n"))

    def test_mantem_quando_o_combinador_le_a_cor_primaria(self):
        texto = shader("    pica_color = primary_fragment_color;\n")
        self.assertEqual(pack.strip_dead_lighting(texto), texto)

    def test_mantem_quando_o_combinador_le_a_cor_secundaria(self):
        texto = shader("    pica_color = secondary_fragment_color;\n")
        self.assertEqual(pack.strip_dead_lighting(texto), texto)

    def test_mantem_quando_a_cauda_usa_algo_declarado_no_trecho(self):
        for nome in ("pica_lighting_normal", "normal", "pica_diffuse_sum", "pica_surface_normal", "lp."):
            with self.subTest(nome=nome):
                texto = shader(f"    pica_color = vec4({nome} == {nome} ? 1.0 : 0.0);\n")
                self.assertEqual(pack.strip_dead_lighting(texto), texto)

    def test_mantem_sem_os_marcadores(self):
        sem_luz = (CABECA + "    pica_color = vec4(1.0);\n}\n").encode()
        self.assertEqual(pack.strip_dead_lighting(sem_luz), sem_luz)
        sem_ponto = (CABECA + LUZ + "    pica_color = vec4(1.0);\n}\n").encode()
        self.assertEqual(pack.strip_dead_lighting(sem_ponto), sem_ponto)

    def test_chave_e_a_do_texto_original(self):
        texto = shader("    pica_color = vec4(1.0);\n")
        chave, compilar = pack.fragment_entry(texto, strip=True)
        self.assertEqual(chave, pack.shader_text_key(pack.FRAGMENT, texto))
        self.assertEqual(compilar, pack.strip_dead_lighting(texto))
        self.assertNotEqual(compilar, texto)
        chave, compilar = pack.fragment_entry(texto, strip=False)
        self.assertEqual(compilar, texto)


if __name__ == "__main__":
    unittest.main()
