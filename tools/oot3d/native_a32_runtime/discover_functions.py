#!/usr/bin/env python3
"""Discover a title's A32 functions from code.bin + ExHeader alone (no manual inventory).

The whole-AOT flow analysis already follows direct calls, tail calls and code
addresses it finds in literal pools; seeded with just the ExHeader entry point
it reaches every instruction the reviewed OoT3D inventory reaches. Code
pointers stored in .rodata/.data (vtables, callback tables) and addresses built
position-independently in .text (ldr literal + add pc) are added as extra roots
where the flow decoded a block. The output CSV is a report (functions
the flow leaves unbounded have empty end/size). --program-output and
--selection-output write what generate_whole_aot_cpp.py reads: the program
manifest and a selection with every closed-CFG function (direct-call targets
left open become external functions).

  discover_functions.py --code code.bin --exheader exheader.bin --output inventory.csv
      [--compare reviewed_inventory.csv --profile eur_rev0]
      [--program-output aot_program.json --selection-output functions.json]

OoT3D EUR (2026-11-05): 14580 functions, 924525 instructions (same as the
reviewed inventory), 0 unclaimed blocks, 0 unresolved edges; 10307 of the
10388 reviewed entries are roots (the other 81 are never referenced).
"""
from __future__ import annotations

import argparse
import csv
import json
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bisect  # noqa: E402

import whole_aot_program as program  # noqa: E402
import whole_aot_thumb as thumb  # noqa: E402
from whole_aot_cpp import SELECTION_FORMAT  # noqa: E402

PAGE = 0x1000
MIN_SELF_RELATIVE_TABLE = 4
INVENTORY_FIELDS = ("profile", "entry", "end", "size", "name", "status")
AUDIT_FIELDS = ("entry", "size", "name", "boundary_kind", "body_status", "abi_status",
                "classification", "evidence", "notes")


def code_segments(exheader: bytes) -> dict[str, tuple[int, int, int]]:
    """(address, file offset in the decompressed code.bin, size) of text, ro and data."""
    segments, offset = {}, 0
    for name, at in (("text", 0x10), ("ro", 0x20), ("data", 0x30)):
        address, pages, size = struct.unpack_from("<3I", exheader, at)
        segments[name] = (address, offset, size)
        offset += pages * PAGE
    return segments


def data_code_pointers(code: bytes, segments: dict[str, tuple[int, int, int]]) -> set[int]:
    text_address, _, text_size = segments["text"]
    pointers = set()
    for name in ("ro", "data"):
        _, offset, size = segments[name]
        for at in range(offset, min(offset + size, len(code)) - 3, 4):
            value = struct.unpack_from("<I", code, at)[0]
            if text_address <= value < text_address + text_size and value % 4 == 0:
                pointers.add(value)
    return pointers


def _pc_relative_use(code: bytes, offset: int, end: int, register: int) -> str | None:
    """How the next instructions use an address built in ``register``.

    "code" when it is stored (callback field), passed in r0-r3 to a call or
    branched to; "data" when it is a load/store base or compared (table walks);
    None when unknown.
    """
    for at in range(offset + 4, min(offset + 4 * 8, end), 4):
        word = struct.unpack_from("<I", code, at)[0]
        rn, rd, rm = (word >> 16) & 15, (word >> 12) & 15, word & 15
        if (word & 0x0C000000) == 0x04000000:  # LDR/STR single
            if not word & (1 << 20) and rd == register:
                return "code"
            if rn == register:
                return "data"
        if (word & 0x0E000090) == 0x00000090 and (word & 0x60) and rn == register:  # LDRH/STRH/...
            return "data"
        if (word & 0x0E000000) == 0x08000000 and rn == register:  # LDM/STM
            return "data"
        if (word & 0x0FFFFFD0) == 0x012FFF10 and rm == register:  # BX/BLX
            return "code"
        if (word & 0x0FFFFFF0) == 0x01A0F000 and rm == register:  # MOV pc, rM
            return "code"
        if (word & 0x0FF0F000) == 0x01500000 and register in (rn, rm):  # CMP
            return "data"
        if (word & 0x0E000000) == 0x0A000000:  # B/BL
            return "code" if word & (1 << 24) and register <= 3 else None
        if (word & 0x0C000000) == 0x00000000 and rd == register:  # overwritten
            return None
    return None


def pc_relative_code_pointers(code: bytes, segments: dict[str, tuple[int, int, int]]) -> set[int]:
    """Position-independent code addresses: ``ldr rT, [pc, #imm]`` then ``add rD, pc, rT``.

    Super Mario 3D Land builds callbacks this way (0x289EBC passes 0x289EA8 to
    its scanner), so the address never appears as a literal. The same pattern
    addresses data tables placed after a literal pool (0x3A0DAC), so only
    addresses that are then stored or branched to count. The literal of each
    register is forgotten at branches and when a later literal load replaces
    it; the target must be a 4-aligned .text address.
    """
    text_address, _, text_size = segments["text"]
    end = min(text_size, len(code))
    literals: dict[int, int] = {}
    pointers = set()
    for offset in range(0, end - 3, 4):
        word = struct.unpack_from("<I", code, offset)[0]
        address = text_address + offset
        if (word & 0x0F7F0000) == 0x051F0000:  # LDR rT, [pc, #+/-imm12]
            literal = address + 8 + ((word & 0xFFF) if word & (1 << 23) else -(word & 0xFFF))
            if text_address <= literal and literal + 4 <= text_address + len(code):
                literals[(word >> 12) & 15] = struct.unpack_from("<I", code, literal - text_address)[0]
            continue
        if (word & 0x0FE00FF0) == 0x00800000:  # ADD rD, rN, rM (no shift)
            rn, rm, rd = (word >> 16) & 15, word & 15, (word >> 12) & 15
            other = rm if rn == 15 else rn if rm == 15 else None
            if other is not None and other in literals:
                target = (address + 8 + literals[other]) & 0xFFFFFFFF
                if (text_address <= target < text_address + text_size and target % 4 == 0
                        and _pc_relative_use(code, offset, end, rd) == "code"):
                    pointers.add(target)
            literals.pop(rd, None)
            continue
        if (word & 0x0E000000) == 0x0A000000 or (word & 0x0FFFFFD0) == 0x012FFF10:  # B/BL, BX/BLX
            literals.clear()
    return pointers


def self_relative_code_pointers(code: bytes,
                                segments: dict[str, tuple[int, int, int]]) -> set[int]:
    """Entries of self-relative code tables (slot + word) bounded by a literal.

    Majora's Mask 3D runs its static constructors from the table
    0x64AAE8-0x64AD28: each word is the constructor's address minus the
    slot's own address (A32 even, Thumb odd), so no absolute pointer exists.
    Its end 0x64AD28 is a literal in .text (0x1042C0). A table is the run of
    words around a .text literal that names an .ro/.data address, read back
    from it (the literal is the end) and forward (the literal is the start),
    stopping at the first word whose target is not a 4-aligned .text
    address or an odd (Thumb) one, and kept when it has at least
    MIN_SELF_RELATIVE_TABLE entries: in MM3D the constructor table has 144
    and the other 41 runs next to a bound have 1 to 3 (words that happen to
    land in .text).
    """
    text_address, _, text_size = segments["text"]
    data = [segments[name] for name in ("ro", "data")]

    def word_at(address: int) -> int | None:
        for start, offset, size in data:
            if start <= address and address + 4 <= start + size and offset + address - start + 4 <= len(code):
                return struct.unpack_from("<I", code, offset + address - start)[0]
        return None

    def target(slot: int) -> int | None:
        word = word_at(slot)
        if word is None:
            return None
        value = (slot + word) & 0xFFFFFFFF
        if text_address <= (value & ~1) < text_address + text_size and (value & 1 or value % 4 == 0):
            return value
        return None

    bounds = set()
    for at in range(0, min(text_size, len(code)) - 3, 4):
        value = struct.unpack_from("<I", code, at)[0]
        if value % 4 == 0 and any(start <= value <= start + size for start, _, size in data):
            bounds.add(value)
    pointers: set[int] = set()
    for bound in sorted(bounds):
        for slot, step in ((bound - 4, -4), (bound, 4)):
            run = []
            while (value := target(slot)) is not None:
                run.append(value)
                slot += step
            if len(run) >= MIN_SELF_RELATIVE_TABLE:
                pointers.update(run)
    return pointers


def thumb_arm_targets(code: bytes, segments: dict[str, tuple[int, int, int]],
                      result: program.AotProgram,
                      thumb_entries: set[int] = frozenset()) -> set[int]:
    """A32 functions that only Thumb code calls (BLX imm from Thumb).

    The A32 flow stops at a BLX imm to Thumb (a ``thumb_call`` edge) and
    Thumb functions may also be reached only through a Thumb pointer
    (address|1) in .text/.ro/.data. From those entries the Thumb decoder
    (whole_aot_thumb.walk) follows Thumb BL and branches over the .text bytes
    no A32 block owns; an entry that does not decode as closed Thumb code is
    dropped (pointer-shaped data). Majora's Mask 3D: 0x103E08 is called only
    from the Thumb routine at 0x103DFE.
    """
    text_address, _, text_size = segments["text"]
    spans = sorted((block.pc, block.end_pc) for block in result.blocks)
    starts = [start for start, _ in spans]

    def owned(address: int) -> bool:
        index = bisect.bisect_right(starts, address) - 1
        return index >= 0 and spans[index][0] <= address < spans[index][1]

    def region(address: int) -> bool:
        return text_address <= address < text_address + text_size and not owned(address)

    entries = {edge.target for block in result.blocks for edge in block.successors
               if edge.kind == "thumb_call" and edge.target is not None}
    entries |= {entry for entry in thumb_entries if region(entry & ~1)}
    for name in ("text", "ro", "data"):
        _, offset, size = segments[name]
        for at in range(offset, min(offset + size, len(code)) - 3, 4):
            value = struct.unpack_from("<I", code, at)[0]
            if value & 1 and region(value & ~1):
                entries.add(value)
    targets: set[int] = set()
    for entry in sorted(entries):
        try:
            flow = thumb.walk(code, text_address, (), (entry & ~1,), region=region)
        except thumb.ThumbDecodeError:
            continue
        targets |= {target for target in flow.arm_call_targets
                    if text_address <= target < text_address + text_size and target % 4 == 0}
    return targets


def load_seed_entries(paths: list[Path]) -> set[int]:
    """Entries of reviewed title facts: a whole-AOT selection (``functions``),
    inline-argument facts (``callees``) or a CSV with an ``entry`` column
    (audited dispatch entries, guest patch sites)."""
    entries: set[int] = set()
    for path in paths:
        if path.suffix == ".csv":
            with path.open(newline="") as stream:
                entries |= {int(row["entry"], 0) for row in csv.DictReader(stream) if row.get("entry")}
            continue
        document = json.loads(path.read_text())
        for key in ("functions", "callees"):
            entries |= {int(str(item["entry"]), 0) for item in document.get(key, [])}
    return entries


def discover(code: bytes, exheader: bytes, profile: str,
             seed_functions: set[int] = frozenset(),
             inline_argument_calls: Path | None = None,
             supplemental_entries: set[int] = frozenset()) -> tuple[program.AotProgram, set[int]]:
    """``seed_functions``: entries of a reviewed selection (MM3D: the
    upstream's whole_aot_functions.json) forced as roots, A32 even and Thumb
    odd; one that does not close its CFG stays out of closed_selection.

    The flow's pointer search records only roots that extend what is already
    reachable, so a seed that reaches an address-taken function first would
    turn it into an internal block (MM3D lost 3507 entries this way). With
    seeds, the unseeded discovery runs first and its entries join the seed.

    ``supplemental_entries``: PCs that must start a block (guest patch sites:
    the runtime's Verify disables a site without a block at its PC). As in
    the upstream, where they join the inventory, they are roots too, so a site
    no static edge reaches still gets its block; one on data is refused.
    """
    if seed_functions or supplemental_entries:
        unseeded, _ = discover(code, exheader, profile, inline_argument_calls=inline_argument_calls)
        seed_functions = set(seed_functions) | {function.entry for function in unseeded.functions}
    seed_functions = set(seed_functions) | set(supplemental_entries)
    segments = code_segments(exheader)
    text_address, _, text_size = segments["text"]
    pointers = data_code_pointers(code, segments)
    seeds = pc_relative_code_pointers(code, segments)
    relative = self_relative_code_pointers(code, segments)
    in_text = {entry for entry in seed_functions
               if text_address <= (entry & ~1) < text_address + text_size}
    relative |= in_text
    seeds |= {entry for entry in relative if not entry & 1}
    relative_thumb = {entry for entry in relative if entry & 1}
    inline = program.load_inline_argument_calls(inline_argument_calls, code, base=text_address)
    thumb_seeds: set[int] = set()
    while True:
        result = _build(code, profile, segments, pointers, seeds | thumb_seeds, inline,
                        supplemental_entries)
        found = {function.entry for function in result.functions}
        new = thumb_arm_targets(code, segments, result, relative_thumb) - found - thumb_seeds
        if not new:
            return result, pointers | seeds | thumb_seeds
        thumb_seeds |= new


def _build(code: bytes, profile: str, segments: dict[str, tuple[int, int, int]],
           pointers: set[int], seeds: set[int], inline: dict[int, int],
           boundaries: set[int] = frozenset()) -> program.AotProgram:
    text_address, _, text_size = segments["text"]
    with tempfile.TemporaryDirectory() as scratch:
        seed, audit = Path(scratch) / "seed.csv", Path(scratch) / "audit.csv"
        with seed.open("w", newline="") as output:
            writer = csv.DictWriter(output, INVENTORY_FIELDS)
            writer.writeheader()
            # crt0 runs straight into the startup routines; the flow bounds it.
            writer.writerow({"profile": profile, "entry": f"0x{text_address:08X}",
                             "end": f"0x{text_address + 0x27:08X}", "size": "40",
                             "name": "ctr_entry", "status": "seed"})
        with audit.open("w", newline="") as output:
            csv.DictWriter(output, AUDIT_FIELDS).writeheader()
        result = program.build_program(code, seed, audit, base=text_address,
                                       executable_size=text_size, extra_roots=pointers,
                                       seed_roots=seeds, inline_argument_calls=inline or None,
                                       observed_sites=boundaries)
    return result


def closed_selection(manifest: dict) -> dict:
    """Every closed-CFG function; open direct-call targets become external."""
    records = {int(item["entry"]): item for item in manifest["functions"]}
    selected = {entry for entry, record in records.items() if record.get("closed_static_cfg")}
    external = {int(call["target"]) for entry in selected
                for call in records[entry].get("direct_calls", [])} - selected
    return {"format": SELECTION_FORMAT, "selection_mode": "all_lowerable",
            "functions": [{"entry": entry, "name": records[entry]["name"],
                           "reason": "discovered closed CFG"} for entry in sorted(selected)],
            "external_functions": [{"entry": entry, "reason": "open CFG"} for entry in sorted(external)],
            "performance_exclusions": [], "selection_conflicts": [], "closure_groups": []}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--code", type=Path, required=True)
    parser.add_argument("--exheader", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--profile", default="title")
    parser.add_argument("--compare", type=Path, help="reviewed inventory to measure recall against")
    parser.add_argument("--program-output", type=Path, help="whole-AOT program manifest (JSON)")
    parser.add_argument("--selection-output", type=Path, help="whole-AOT function selection (JSON)")
    parser.add_argument("--seed-functions", type=Path, action="append", default=[],
                        help="reviewed title facts whose entries are forced as roots (selection JSON, "
                             "inline-argument JSON or CSV with an entry column); repeatable")
    parser.add_argument("--inline-argument-calls", type=Path,
                        help="title fact: callees that read argument words placed after each BL")
    parser.add_argument("--supplemental-entries", type=Path, action="append", default=[],
                        help="CSV with an entry column: PCs that must start a block "
                             "(guest patch sites); repeatable")
    args = parser.parse_args()
    code = args.code.read_bytes()
    seed_functions = load_seed_entries(args.seed_functions)
    supplemental = load_seed_entries(args.supplemental_entries)
    result, pointers = discover(code, args.exheader.read_bytes(), args.profile, seed_functions,
                                args.inline_argument_calls, supplemental)
    if supplemental:
        print(f"fronteiras suplementares: {len(supplemental)} PCs, todos início de bloco")
    with args.output.open("w", newline="") as output:
        writer = csv.DictWriter(output, INVENTORY_FIELDS)
        writer.writeheader()
        for function in sorted(result.functions, key=lambda f: f.entry):
            bounded = function.end is not None
            writer.writerow({"profile": args.profile, "entry": f"0x{function.entry:08X}",
                             "end": f"0x{function.end:08X}" if bounded else "",
                             "size": str(function.end - function.entry + 1) if bounded else "",
                             "name": function.name, "status": function.origin})
    manifest = result.to_manifest(False)
    counts = manifest["counts"]
    if args.program_output:
        args.program_output.write_text(json.dumps(manifest, sort_keys=True, separators=(",", ":")) + "\n")
    if args.selection_output:
        selection = closed_selection(manifest)
        args.selection_output.write_text(json.dumps(selection, indent=2) + "\n")
        print(f"seleção: {len(selection['functions'])} funções com CFG fechado, "
              f"{len(selection['external_functions'])} externas")
        if seed_functions:
            closed = {item["entry"] for item in selection["functions"]}
            found = {function.entry for function in result.functions}
            print(f"semente: {len(seed_functions)} entradas; {len(seed_functions & closed)} com CFG "
                  f"fechado, {len(seed_functions & found - closed)} abertas (fora da seleção), "
                  f"{len(seed_functions - found)} não viraram função")
    print(f"{counts['functions']} funções, {counts['instructions']} instruções, "
          f"{counts['unclaimed_blocks']} blocos sem dono, {counts['unresolved_static_edges']} arestas "
          f"sem destino; {len(pointers)} ponteiros de código no ro/data -> {args.output}")
    if args.compare:
        reviewed = {int(row["entry"], 0) for row in csv.DictReader(args.compare.open())
                    if row.get("profile", args.profile) == args.profile}
        found = {function.entry for function in result.functions}
        print(f"inventário revisado: {len(reviewed & found)} de {len(reviewed)} entradas encontradas")
    return 0


if __name__ == "__main__":
    sys.exit(main())
