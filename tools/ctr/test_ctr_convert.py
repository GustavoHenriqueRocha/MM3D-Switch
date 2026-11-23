"""ctr_convert repassa os fatos do título à descoberta (sem ROM: run é trocado)."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ctr_convert  # noqa: E402


class CtrConvertTest(unittest.TestCase):
    def test_supplemental_entries_reach_discovery(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            work, rom = Path(scratch) / "w", Path(scratch) / "jogo.3ds"
            extract = work / "extract"
            extract.mkdir(parents=True)
            for name in ("exheader.bin", "code.bin", "romfs.bin"):
                (extract / name).write_bytes(b"")
            rom.write_bytes(b"")
            supplemental = Path(scratch) / "sup.csv"
            supplemental.write_text("entry\n0x00100004\n")
            calls: list[tuple[str, list[str]]] = []
            argv = ["ctr_convert.py", "--work", str(work), "--supplemental-entries",
                    str(supplemental), str(rom)]
            with mock.patch.object(sys, "argv", argv), \
                    mock.patch.object(ctr_convert, "fresh", return_value=False), \
                    mock.patch.object(ctr_convert.ncch_extract, "extract",
                                      return_value={"product": "t", "program_id": 0, "code_size": 0}), \
                    mock.patch.object(ctr_convert, "run",
                                      side_effect=lambda step, cmd, **_: calls.append((step, list(map(str, cmd))))):
                ctr_convert.main()
        discover = next(cmd for step, cmd in calls if step == "discover")
        index = discover.index("--supplemental-entries")
        self.assertEqual(discover[index + 1], str(supplemental))


if __name__ == "__main__":
    unittest.main()
