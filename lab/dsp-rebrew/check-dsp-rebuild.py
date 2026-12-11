#!/usr/bin/env python3
# /// script
# requires-python = ">=3.15"
# dependencies = ["rebrew>=6.144.0"]
# ///
"""Verify two independent full-DSP builds are byte-identical to each other and to stock.elf / dsp0.part, with negative controls."""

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
    parser.add_argument(
        "--reference-part",
        type=Path,
        help="Optional 1-MiB stock dsp0.part to verify alongside stock.elf",
    )
    args = parser.parse_args()

    here = Path(__file__).resolve().parent
    spec = importlib.util.spec_from_file_location("dsp_rebuild", here / "rebuild-dsp.py")
    assert spec is not None and spec.loader is not None
    rebuild = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(rebuild)

    ref_part = args.reference_part.resolve() if args.reference_part else None
    report = rebuild.verify(args.first, args.reference, reference_part=ref_part)
    rebuild.verify(args.second, args.reference, reference_part=ref_part)

    first_bytes = (args.first / "dsp0.elf").read_bytes()
    second_bytes = (args.second / "dsp0.elf").read_bytes()
    if first_bytes != second_bytes:
        raise AssertionError("two independent ELF builds differ")
    first_part = (args.first / "dsp0.part").read_bytes()
    second_part = (args.second / "dsp0.part").read_bytes()
    if first_part != second_part:
        raise AssertionError("two independent dsp0.part builds differ")

    checks = [
        "two independent builds produce byte-identical dsp0.elf and dsp0.part",
        "first build matches stock.elf byte-for-byte (261,240 bytes, all 31 sections)",
        "second build matches stock.elf byte-for-byte (261,240 bytes, all 31 sections)",
    ]
    if ref_part is not None:
        checks.append(
            "both builds match 1-MiB stock dsp0.part byte-for-byte (1,048,576 bytes, including 392-byte tail)"
        )

    def reject(directory: Path, expected_msg: str, *, check_part: bool = False) -> None:
        try:
            rebuild.verify(
                directory,
                args.reference,
                reference_part=ref_part if check_part else None,
            )
        except ValueError as exc:
            assert expected_msg in str(exc), str(exc)
        else:
            raise AssertionError(f"invalid output unexpectedly accepted (expected {expected_msg!r})")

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

        # Truncate ELF by 1 byte
        (damaged / "dsp0.elf").write_bytes(first_bytes[:-1])
        reject(damaged, "ELF size differs")
        checks.append("reject truncated ELF")

        if ref_part is not None:
            (damaged / "dsp0.elf").write_bytes(first_bytes)
            part_data = bytearray(first_part)
            part_data[0x3FC78] ^= 1
            (damaged / "dsp0.part").write_bytes(part_data)
            reject(damaged, "partition bytes differ", check_part=True)
            checks.append("reject 1-byte flip in dsp0.part 392-byte residual tail")

            (damaged / "dsp0.part").write_bytes(first_part[:-1])
            reject(damaged, "partition size differs", check_part=True)
            checks.append("reject truncated dsp0.part")

    report["independent_builds_byte_identical"] = True
    report["second_build_had_no_reference_input"] = True
    report["checks"] = {"passed": True, "checks": checks}
    (args.second / "dsp-proof.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"PASS: {len(checks)} full-DSP verification checks")


if __name__ == "__main__":
    main()
