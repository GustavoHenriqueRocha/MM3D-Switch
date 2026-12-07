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


def iluminado(luzes: int, cauda: str = "    pica_color = primary_fragment_color;\n") -> bytes:
    constante = (f"    const PicaLightingProgram pica_lighting_constant_program = PicaLightingProgram(uvec4({luzes}u, 0u, 0u, 0u), "
                 "uvec4[8](uvec4(3u, 1u, 0u, 0u), uvec4(1u, 0u, 0u, 0u)));\n")
    corpo = LUZ.replace("    PicaLightingProgram lp", constante + "    PicaLightingProgram lp")
    corpo = corpo.replace("        pica_diffuse_sum.rgb += vec3(1.0);\n",
                          "        uint i = lp.lights[slot].x;\n"
                          "        if ((lp.lights[slot].y & 1u) == 0u) {\n"
                          "            pica_diffuse_sum.rgb += vec3(float(i));\n"
                          "        }\n")
    return (CABECA + corpo + PONTO + cauda + "}\n").encode()


class LuzDesenrolada(unittest.TestCase):
    """O laço de luzes do programa especializado vira uma cópia por luz, com `slot` constante (07/12, MM3D):
    o uam não desenrola o laço, e o laço de luzes custa 6,5 ms de GPU por passo nas 12 pesadas."""

    def test_uma_copia_por_luz_com_slot_constante(self):
        texto = iluminado(2)
        aberto = pack.unroll_lighting(texto)
        self.assertNotIn(b"for (uint slot", aberto)
        self.assertEqual(aberto.count(b"const uint slot = 0u;"), 1)
        self.assertEqual(aberto.count(b"const uint slot = 1u;"), 1)
        self.assertEqual(aberto.count(b"uint i = lp.lights[slot].x;"), 2)
        self.assertIn(b"            pica_diffuse_sum.rgb += vec3(float(i));\n        }\n", aberto)
        antes, depois = texto.split(pack.LIGHTING_LOOP_LINE)
        self.assertTrue(aberto.startswith(antes))
        self.assertTrue(aberto.endswith(depois[depois.index(b"\n    }\n") + len(b"\n    }\n"):]))

    def test_sem_luz_nenhuma_o_laco_some(self):
        aberto = pack.unroll_lighting(iluminado(0))
        self.assertNotIn(b"for (uint slot", aberto)
        self.assertNotIn(b"lp.lights[slot]", aberto)

    def test_programa_do_uniforme_fica_como_esta(self):
        texto = iluminado(2).replace(b"PicaLightingProgram lp = pica_lighting_constant_program",
                                     b"PicaLightingProgram lp = fragment_uniforms.lighting_program")
        self.assertEqual(pack.unroll_lighting(texto), texto)

    def test_sem_laco_fica_como_esta(self):
        texto = shader("    pica_color = vec4(1.0);\n").replace(pack.LIGHTING_LOOP_LINE, b"    {\n")
        self.assertEqual(pack.unroll_lighting(texto), texto)

    def test_entrada_com_as_duas_opcoes(self):
        vivo = iluminado(1)
        chave, compilar = pack.fragment_entry(vivo, strip=True, unroll=True)
        self.assertEqual(chave, pack.shader_text_key(pack.FRAGMENT, vivo))
        self.assertEqual(compilar, pack.unroll_lighting(vivo))
        morto = iluminado(1, "    pica_color = vec4(1.0);\n")
        self.assertEqual(pack.fragment_entry(morto, strip=True, unroll=True)[1], pack.strip_dead_lighting(morto))
        self.assertEqual(pack.fragment_entry(vivo, strip=False, unroll=False)[1], vivo)


if __name__ == "__main__":
    unittest.main()
