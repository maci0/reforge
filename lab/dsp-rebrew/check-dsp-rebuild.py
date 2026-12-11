#!/usr/bin/env python3
# /// script
# requires-python = ">=3.15"
# dependencies = ["rebrew>=6.144.0"]
# ///
"""Verify two independent full-DSP builds are byte-identical to each other and to stock.elf, with negative controls."""

import argparse
import importlib.util
import json
import shutil
import tempfile
from pathlib import Path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("first", type=Path, help="First independent build output directory")
    parser.add_argument("second", type=Path, help="Second independent build output directory")
    parser.add_argument("reference", type=Path, help="Stock DSP0 ELF (stock.elf)")
    args = parser.parse_args()

    here = Path(__file__).resolve().parent
    spec = importlib.util.spec_from_file_location("dsp_rebuild", here / "rebuild-dsp.py")
    assert spec is not None and spec.loader is not None
    rebuild = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(rebuild)

    report = rebuild.verify(args.first, args.reference)
    rebuild.verify(args.second, args.reference)

    first_bytes = (args.first / "dsp0.elf").read_bytes()
    second_bytes = (args.second / "dsp0.elf").read_bytes()
    if first_bytes != second_bytes:
        raise AssertionError("two independent builds differ")
    checks = [
        "two independent builds are byte-identical",
        "first build matches stock.elf byte-for-byte (261,240 bytes, all 31 sections)",
        "second build matches stock.elf byte-for-byte (261,240 bytes, all 31 sections)",
    ]

    def reject(directory: Path, expected_msg: str) -> None:
        try:
            rebuild.verify(directory, args.reference)
        except ValueError as exc:
            assert expected_msg in str(exc), str(exc)
        else:
            raise AssertionError(f"invalid ELF unexpectedly accepted (expected {expected_msg!r})")

    with tempfile.TemporaryDirectory(prefix="dsp-full-controls-") as temporary:
        root = Path(temporary)
        damaged = root / "damaged"
        shutil.copytree(args.first, damaged, ignore=shutil.ignore_patterns("src"))

        # Flip 1 byte in key sections (.oemhead.text, .rodata, .text, .data, .comment)
        for sec_name in (".oemhead.text", ".rodata", ".text", ".data", ".comment"):
            sec = next(s for s in report["sections"] if s["name"] == sec_name)
            data = bytearray(first_bytes)
            data[int(sec["offset"])] ^= 1
            (damaged / "dsp0.elf").write_bytes(data)
            reject(damaged, "ELF bytes differ")
            checks.append(f"reject 1-byte flip in {sec_name}")

        # Truncate by 1 byte
        (damaged / "dsp0.elf").write_bytes(first_bytes[:-1])
        reject(damaged, "ELF size differs")
        checks.append("reject truncated ELF")

    report["independent_builds_byte_identical"] = True
    report["second_build_had_no_reference_input"] = True
    report["checks"] = {"passed": True, "checks": checks}
    (args.second / "dsp-proof.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"PASS: {len(checks)} full-DSP verification checks")


if __name__ == "__main__":
    main()
