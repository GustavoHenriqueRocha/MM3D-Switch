"""Regressão da descoberta de funções sem inventário (discover_functions.py).

Super Mario 3D Land (05/11/2026): 0x289EBC monta o callback 0x289EA8 com
"ldr r1, [pc, #imm]; add r1, pc, r1", sem o endereço aparecer como literal;
o boot parou com MissingBlock nele (e em 0x10CA24, que vem logo depois de um
literal). O mesmo padrão aponta para uma tabela de dados depois do literal
pool em 0x3A0DAC, que semeada como código derrubava 600 funções.

Majora's Mask 3D (23/11/2026): o boot parou com MissingBlock em 0x103E08, uma
função ARM chamada só por BLX de dentro de código Thumb (0x103DFE); a
descoberta não decodificava Thumb e nunca chegava a ela. Depois dela parou em
0x61A9B0, um construtor estático: a tabela 0x64AAE8-0x64AD28 guarda cada
entrada relativa ao próprio endereço (slot + palavra), sem nenhum ponteiro
absoluto, e o fim 0x64AD28 aparece como literal no .text (0x1042C0).
"""
from __future__ import annotations

import json
import struct
import tempfile
import unittest
from pathlib import Path

import discover_functions as discover

BASE = 0x100000


def image(words: list[int]) -> tuple[bytes, bytes]:
    code = struct.pack(f"<{len(words)}I", *words).ljust(0x1000, b"\0")
    exheader = bytearray(0x40)
    struct.pack_into("<3I", exheader, 0x10, BASE, 1, len(words) * 4)
    struct.pack_into("<3I", exheader, 0x20, BASE + 0x1000, 0, 0)
    struct.pack_into("<3I", exheader, 0x30, BASE + 0x1000, 0, 0)
    return code, bytes(exheader)


# 0x100000 entrada: guarda em [r0] um callback montado relativo ao PC (logo
# depois de um literal, como 0x10CA24) e salta (sem retorno) para 0x10001C,
# que lê uma tabela de dados endereçada do mesmo jeito.
WORDS = [
    0xE59F1008,  # 0x100000 ldr r1, [pc, #8]      ; literal 0x100010
    0xE08F1001,  # 0x100004 add r1, pc, r1        ; 0x10000C + 8 = 0x100014
    0xE5801000,  # 0x100008 str r1, [r0]
    0xEA000002,  # 0x10000C b 0x10001C
    0x00000008,  # 0x100010 literal
    0xE3A00001,  # 0x100014 callback: mov r0, #1
    0xE12FFF1E,  # 0x100018 bx lr
    0xE59F4008,  # 0x10001C ldr r4, [pc, #8]      ; literal 0x10002C
    0xE08F4004,  # 0x100020 add r4, pc, r4        ; 0x100028 + 8 = 0x100030
    0xE5940000,  # 0x100024 ldr r0, [r4]
    0xE12FFF1E,  # 0x100028 bx lr
    0x00000008,  # 0x10002C literal
    0x12345678,  # 0x100030 tabela de dados
    0x9ABCDEF0,
    # 0x100038: callback passado como argumento (r3) a uma chamada, como o
    # 0x10A470 que 0x10922C passa ao scanner 0x289EBC.
    0xE59F3008,  # 0x100038 ldr r3, [pc, #8]      ; literal 0x100048
    0xE08F3003,  # 0x10003C add r3, pc, r3        ; 0x100044 + 8 = 0x10004C
    0xEBFFFFF4,  # 0x100040 bl 0x100018
    0xE12FFF1E,  # 0x100044 bx lr
    0x00000008,  # 0x100048 literal
    0xE3A00002,  # 0x10004C callback: mov r0, #2
    0xE12FFF1E,  # 0x100050 bx lr
]


class DiscoverFunctionsTest(unittest.TestCase):
    def test_pc_relative_pattern_is_found(self) -> None:
        code, exheader = image(WORDS)
        pointers = discover.pc_relative_code_pointers(code, discover.code_segments(exheader))
        self.assertEqual(pointers, {0x100014, 0x10004C})

    def test_pc_relative_callback_becomes_function_but_data_table_does_not(self) -> None:
        code, exheader = image(WORDS)
        result, _ = discover.discover(code, exheader, "teste")
        entries = {function.entry: function.origin for function in result.functions}
        self.assertEqual(entries.get(0x100014), "pc_relative")
        self.assertNotIn(0x100030, entries)
        self.assertEqual(result.to_manifest(False)["counts"]["unclaimed_blocks"], 0)

    def test_manual_call_with_halfword_load_keeps_its_return(self) -> None:
        # 0x10C9E4 no Mario: "add lr, pc, #8", argumento via LDRH, "mov pc, r2".
        code, exheader = image([
            0xE28FE004,  # 0x100000 add lr, pc, #4    ; lr = 0x10000C
            0xE1DD00B8,  # 0x100004 ldrh r0, [sp, #8]
            0xE1A0F002,  # 0x100008 mov pc, r2
            0xE3A00003,  # 0x10000C retorno: mov r0, #3
            0xE12FFF1E,  # 0x100010 bx lr
        ])
        result, _ = discover.discover(code, exheader, "teste")
        blocks = result.to_manifest(False)["blocks"]
        self.assertIn(0x10000C, {int(block["pc"]) for block in blocks})


    def test_arm_function_reached_only_from_thumb_is_found(self) -> None:
        # ARM 0x100000 chama Thumb 0x100010 (BLX imm), que chama a função ARM
        # 0x100020 (BLX imm do Thumb); nenhum código ARM chega a 0x100020.
        code, exheader = image([
            0xFA000002,  # 0x100000 blx 0x100010 (Thumb)
            0xE12FFF1E,  # 0x100004 bx lr
            0, 0,
            0xF000B500,  # 0x100010 push {lr}; 0x100012 blx 0x100020 (1ª metade)
            0xBD00E806,  # 0x100014 (2ª metade); 0x100016 pop {pc}
            0, 0,
            0xE3A00001,  # 0x100020 mov r0, #1
            0xE12FFF1E,  # 0x100024 bx lr
        ])
        result, _ = discover.discover(code, exheader, "teste")
        self.assertIn(0x100020, {function.entry for function in result.functions})
        self.assertEqual(result.to_manifest(False)["counts"]["unclaimed_blocks"], 0)

    def test_thumb_pointer_in_data_reaches_its_arm_callee(self) -> None:
        # Ponteiro Thumb (0x100011) no .ro: a função Thumb só é alcançada por
        # ele, e a função ARM 0x100020 só por ela.
        code, exheader = image([
            0xE12FFF1E,  # 0x100000 bx lr
            0, 0, 0,
            0xF000B500,  # 0x100010 push {lr}; blx 0x100020
            0xBD00E806,  # 0x100014 pop {pc}
            0, 0,
            0xE3A00001,  # 0x100020 mov r0, #1
            0xE12FFF1E,  # 0x100024 bx lr
        ])
        code += struct.pack("<I", 0x100011)  # .ro na página seguinte ao .text
        exheader = bytearray(exheader)
        struct.pack_into("<3I", exheader, 0x20, BASE + 0x1000, 1, 4)
        result, _ = discover.discover(code, bytes(exheader), "teste")
        self.assertIn(0x100020, {function.entry for function in result.functions})

    @staticmethod
    def self_relative_image(bound_literal: int) -> tuple[bytes, bytes]:
        code, exheader = image([
            0xE59F0004,  # 0x100000 ldr r0, [pc, #4]  ; literal 0x10000C
            0xE12FFF1E,  # 0x100004 bx lr
            0,
            bound_literal,  # 0x10000C fim da tabela (0x101010) ou palavra qualquer
            0xE3A00001,  # 0x100010 construtor ARM: mov r0, #1
            0xE12FFF1E,  # 0x100014 bx lr
            0xF000B500,  # 0x100018 construtor Thumb: push {lr}; blx 0x100028
            0xBD00E806,  # 0x10001C pop {pc}
            0, 0,
            0xE3A00002,  # 0x100028 chamado só pelo construtor Thumb
            0xE12FFF1E,  # 0x10002C bx lr
        ])
        # Quatro entradas (o mínimo de uma tabela): ARM, Thumb, ARM, Thumb.
        table = struct.pack("<4I", (0x100010 - 0x101000) & 0xFFFFFFFF,
                            (0x100019 - 0x101004) & 0xFFFFFFFF,
                            (0x100010 - 0x101008) & 0xFFFFFFFF,
                            (0x100019 - 0x10100C) & 0xFFFFFFFF)
        exheader = bytearray(exheader)
        struct.pack_into("<3I", exheader, 0x20, BASE + 0x1000, 1, len(table))
        return code + table, bytes(exheader)

    def test_self_relative_table_bounded_by_a_literal_is_code(self) -> None:
        code, exheader = self.self_relative_image(0x101010)
        result, _ = discover.discover(code, exheader, "teste")
        entries = {function.entry for function in result.functions}
        self.assertIn(0x100010, entries)
        self.assertIn(0x100028, entries)

    def test_short_self_relative_run_is_not_code(self) -> None:
        # Fim 0x101004: só uma palavra antes dele, abaixo do mínimo de tabela.
        code, exheader = self.self_relative_image(0x101004)
        result, _ = discover.discover(code, exheader, "teste")
        self.assertNotIn(0x100010, {function.entry for function in result.functions})

    def test_self_relative_words_without_a_bound_are_not_code(self) -> None:
        code, exheader = self.self_relative_image(0x12345678)
        result, _ = discover.discover(code, exheader, "teste")
        self.assertNotIn(0x100010, {function.entry for function in result.functions})

    def test_seed_functions_enter_and_open_seeds_stay_out_of_the_selection(self) -> None:
        # Semente de uma seleção revisada (MM3D: a do upstream): 0x100010 não é
        # alcançada por nada; 0x100018 cai num desvio para fora da imagem e
        # não fecha CFG, então fica fora da seleção.
        code, exheader = image([
            0xE12FFF1E,  # 0x100000 bx lr
            0, 0, 0,
            0xE3A00001,  # 0x100010 mov r0, #1
            0xE12FFF1E,  # 0x100014 bx lr
            0xEA0FFFFE,  # 0x100018 b 0x500018 (fora do .text)
        ])
        result, _ = discover.discover(code, exheader, "teste", seed_functions={0x100010, 0x100018})
        entries = {function.entry for function in result.functions}
        self.assertIn(0x100010, entries)
        selection = discover.closed_selection(result.to_manifest(False))
        selected = {item["entry"] for item in selection["functions"]}
        self.assertIn(0x100010, selected)
        self.assertNotIn(0x100018, selected)

    def test_inline_argument_calls_skip_the_word_after_bl(self) -> None:
        # MM3D 0x1D8764 (comparação de float do RVCT): "ldr r4, [lr], #4" lê
        # uma palavra de flags posta logo depois de cada BL e volta depois dela.
        code, exheader = image([
            0xEB000006,  # 0x100000 bl 0x100020
            0x00000004,  # 0x100004 palavra de argumento (não é instrução)
            0xE12FFF1E,  # 0x100008 bx lr
            0, 0, 0, 0, 0,
            0xE49E4004,  # 0x100020 ldr r4, [lr], #4
            0xE12FFF1E,  # 0x100024 bx lr
        ])
        facts = {"format": "a32_inline_argument_calls_v1", "callees": [
            {"entry": "0x00100020", "guard_word": "0xE49E4004", "inline_words": 1}]}
        with tempfile.TemporaryDirectory() as scratch:
            path = Path(scratch) / "inline.json"
            path.write_text(json.dumps(facts))
            result, _ = discover.discover(code, exheader, "teste", inline_argument_calls=path)
        blocks = {int(block["pc"]) for block in result.to_manifest(False)["blocks"]}
        self.assertIn(0x100008, blocks)
        self.assertNotIn(0x100004, blocks)

    def test_seed_entries_are_read_from_selection_csv_and_inline_facts(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            selection = Path(scratch) / "sel.json"
            selection.write_text(json.dumps({"functions": [{"entry": 0x100010}]}))
            table = Path(scratch) / "tab.csv"
            table.write_text("entry,classification\n0x00100020,switch_owned_case\n")
            facts = Path(scratch) / "inline.json"
            facts.write_text(json.dumps({"format": "a32_inline_argument_calls_v1",
                                         "callees": [{"entry": "0x00100030"}]}))
            self.assertEqual(discover.load_seed_entries([selection, table, facts]),
                             {0x100010, 0x100020, 0x100030})

    def test_seed_keeps_every_entry_the_unseeded_discovery_finds(self) -> None:
        # MM3D com a seleção do upstream: 3507 entradas address_taken sumiram,
        # porque a semente já alcançava o endereço antes da busca de
        # ponteiros, que só registra raízes que ampliam o alcance. Aqui a
        # semente 0x10000C cai em 0x100010, que um literal nomeia.
        code, exheader = image([
            0xE59F0000,  # 0x100000 ldr r0, [pc, #0]  ; literal 0x100008
            0xE12FFF1E,  # 0x100004 bx lr
            0x00100010,  # 0x100008 literal: ponteiro para 0x100010
            0xE3A00002,  # 0x10000C semente: mov r0, #2 (cai em 0x100010)
            0xE3A00001,  # 0x100010 mov r0, #1
            0xE12FFF1E,  # 0x100014 bx lr
        ])
        unseeded, _ = discover.discover(code, exheader, "teste")
        seeded, _ = discover.discover(code, exheader, "teste", seed_functions={0x10000C})
        found = {function.entry for function in seeded.functions}
        self.assertLessEqual({function.entry for function in unseeded.functions}, found)
        self.assertIn(0x10000C, found)

    def test_supplemental_entries_become_block_starts(self) -> None:
        # Tela única do MM3D: um sítio de patch só roda se o registro tiver
        # bloco começando no PC dele (o Verify desliga com MissingBlock).
        code, exheader = image([0xE3A00001, 0xE3A01002, 0xE12FFF1E])
        plain, _ = discover.discover(code, exheader, "teste")
        self.assertNotIn(0x100004, {block.pc for block in plain.blocks})
        result, _ = discover.discover(code, exheader, "teste", supplemental_entries={0x100004})
        self.assertIn(0x100004, {block.pc for block in result.blocks})

    def test_supplemental_entry_no_edge_reaches_is_a_root(self) -> None:
        # MM3D: 11 sítios (ex.: 0x112D44) que nenhuma aresta estática alcança;
        # como no upstream (entradas suplementares entram no inventário), o
        # PC também é raiz, com ou sem semente.
        code, exheader = image([0xE3A00001, 0xE12FFF1E, 0xE3A00002, 0xE12FFF1E])
        for seed in (frozenset(), {0x100000}):
            result, _ = discover.discover(code, exheader, "teste", seed_functions=seed,
                                          supplemental_entries={0x100008})
            self.assertIn(0x100008, {block.pc for block in result.blocks})

    def test_supplemental_entry_on_literal_is_refused(self) -> None:
        code, exheader = image([0xE59F0000, 0xE12FFF1E, 0x12345678])
        with self.assertRaisesRegex(ValueError, "0x00100008"):
            discover.discover(code, exheader, "teste", supplemental_entries={0x100008})


if __name__ == "__main__":
    unittest.main()
