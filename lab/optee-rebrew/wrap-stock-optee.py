#!/usr/bin/env python3
"""Wrap a raw Allwinner T113 OP-TEE flat binary (optee.bin) into a minimal
ELF32 ARM executable loaded at 0x41b00000 so Rebrew can inspect and compare it.

Stdlib-only. Never commits or modifies the input optee.bin.
"""

from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

STOCK_OPTEE_SHA256 = "7ccd7a54ae2142f68d6bac60e3e2b36ccbfa2ec677aa6ce84342cc6f1b821c99"
DEFAULT_BASE_VA = 0x41B00000


def build_arm32_elf(raw: bytes, base_va: int) -> bytes:
    """Wrap raw bytes in a minimal ET_EXEC ARM32 ELF at base_va."""
    text_off = 0x1000
    text_size = len(raw)

    shstrtab = b"\x00.text\x00.shstrtab\x00"
    shstrtab_off = text_off + text_size
    shoff = (shstrtab_off + len(shstrtab) + 3) & ~3

    # ELF32 header (52 bytes)
    e_ident = (
        b"\x7fELF"
        + bytes([1, 1, 1, 0])  # ELFCLASS32, ELFDATA2LSB, EV_CURRENT, ELFOSABI_NONE
        + b"\x00" * 8
    )
    ehdr = struct.pack(
        "<16sHHIIIIIHHHHHH",
        e_ident,
        2,  # ET_EXEC
        40,  # EM_ARM
        1,  # EV_CURRENT
        base_va,  # e_entry
        52,  # e_phoff
        shoff,  # e_shoff
        0x05000000,  # EF_ARM_EABI_VER5
        52,  # e_ehsize
        32,  # e_phentsize
        1,  # e_phnum
        40,  # e_shentsize
        3,  # e_shnum
        2,  # e_shstrndx
    )

    # Program header: single PT_LOAD RX segment covering raw image
    phdr = struct.pack(
        "<IIIIIIII",
        1,  # PT_LOAD
        text_off,  # p_offset
        base_va,  # p_vaddr
        base_va,  # p_paddr
        text_size,  # p_filesz
        text_size,  # p_memsz
        5,  # PF_R | PF_X
        0x1000,  # p_align
    )

    # Section headers: NULL, .text, .shstrtab
    sh_null = struct.pack("<IIIIIIIIII", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
    sh_text = struct.pack(
        "<IIIIIIIIII",
        1,  # ".text"
        1,  # SHT_PROGBITS
        6,  # SHF_ALLOC | SHF_EXECINSTR
        base_va,
        text_off,
        text_size,
        0,
        0,
        4,
        0,
    )
    sh_shstrtab = struct.pack(
        "<IIIIIIIIII",
        7,  # ".shstrtab"
        3,  # SHT_STRTAB
        0,
        0,
        shstrtab_off,
        len(shstrtab),
        0,
        0,
        1,
        0,
    )

    pad_to_text = b"\x00" * (text_off - len(ehdr) - len(phdr))
    pad_to_shdr = b"\x00" * (shoff - shstrtab_off - len(shstrtab))
    return ehdr + phdr + pad_to_text + raw + shstrtab + pad_to_shdr + sh_null + sh_text + sh_shstrtab


def main(argv: list[str] | None = None) -> int:
    default_out = (
        Path(__file__).resolve().parent.parent.parent
        / "build"
        / "optee-rebrew"
        / "stock-optee.elf"
    )
    parser = argparse.ArgumentParser(
        description="Wrap raw optee.bin into an ELF32 ARM executable for Rebrew."
    )
    parser.add_argument("optee_bin", type=Path, help="Path to user-supplied raw optee.bin")
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=default_out,
        help=f"Output ELF path (default: {default_out})",
    )
    parser.add_argument(
        "--base-va",
        type=lambda v: int(v, 0),
        default=DEFAULT_BASE_VA,
        help=f"Load virtual address (default: 0x{DEFAULT_BASE_VA:08x})",
    )
    args = parser.parse_args(argv)

    if not args.optee_bin.is_file():
        print(f"error: input file not found: {args.optee_bin}", file=sys.stderr)
        return 2

    raw = args.optee_bin.read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    elf_bytes = build_arm32_elf(raw, args.base_va)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(elf_bytes)

    match_note = "matches stock G02" if digest == STOCK_OPTEE_SHA256 else "non-stock SHA-256"
    print(f"wrapped {args.optee_bin} ({len(raw)} bytes, sha256={digest}, {match_note})")
    print(f"wrote   {args.output} ({len(elf_bytes)} bytes, .text @ 0x{args.base_va:08x})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
