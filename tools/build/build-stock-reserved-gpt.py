#!/usr/bin/env python3
"""Reconstruct the AD5M 36-MiB reserved+GPT eMMC prefix (reserved-gpt.bin).

Builds all 37,748,736 bytes (73,728 sectors = 36 MiB) deterministically from
component binaries (boot0, primary sunxi-package, backup sunxi-package) plus
declarative protective MBR, primary GPT header/entries (and their 20-MiB
Allwinner logical-offset mirror), and the Allwinner sdmmc_arg record at
LBA 24504 (0x00bf7000). Never copies bytes from a reference reserved-gpt.bin.
"""

import argparse
import hashlib
from pathlib import Path
import struct
import sys
import uuid
import zlib


SECTOR_SIZE = 512
TOTAL_SECTORS = 73728  # 36 MiB = 37,748,736 bytes
TOTAL_SIZE = TOTAL_SECTORS * SECTOR_SIZE

# Component placement (byte offsets / LBAs on eMMC)
LBA_MBR = 0
LBA_GPT_HEADER = 1
LBA_GPT_ENTRIES = 2
LBA_BOOT0_PRIMARY = 16       # 0x00002000
LBA_BOOT0_BACKUP = 256       # 0x00020000
LBA_SDMMC_ARG = 24504        # 0x00bf7000 (UBOOT_START - 72 sectors)
LBA_TOC1_PRIMARY = 24576     # 0x00c00000 (12 MiB)
LBA_TOC1_BACKUP = 32800      # 0x01004000
LBA_LOGICAL_OFFSET = 40960   # 0x01400000 (20 MiB, SUNXI_MMC_LOGICAL_OFFSET)

# Disk / GPT geometry for the 8 GB eMMC (15,269,888 sectors)
DISK_LAST_LBA = 15269887
FIRST_USABLE_LBA = 73728
LAST_USABLE_LBA = 15269854
DISK_GUID = uuid.UUID("ab6f3888-569a-4926-9668-80941dcb40bc")
BASIC_DATA_TYPE_GUID = uuid.UUID("ebd0a0a2-b9e5-4433-87c0-68b6b72699c7")
PART_ATTR_SUNXI = 0x8000000000000000

# Declarative stock GPT partition table (7 entries)
PARTITIONS = (
    ("boot-resource", 73728,   142603,   "a0085546-4166-744a-a353-fca9272b8e45"),
    ("env",           142604,  144651,   "a0085546-4166-744a-a353-fca9272b8e46"),
    ("env-redund",    144652,  146699,   "a0085546-4166-744a-a353-fca9272b8e47"),
    ("boot",          146700,  217099,   "a0085546-4166-744a-a353-fca9272b8e48"),
    ("dsp0",          217100,  219147,   "a0085546-4166-744a-a353-fca9272b8e49"),
    ("rootfs",        219148,  2840587,  "a0085546-4166-744a-a353-fca9272b8e4a"),
    ("UDISK",         2840588, 15269854, "a0085546-4166-744a-a353-fca9272b8e4b"),
)

STOCK_SHA256 = "e5ac1cabf2b26e2b942dc44eaa4cc34ebba589f0cc11ece2d70cf680c97dd868"


def build_protective_mbr() -> bytes:
    """Build the 512-byte protective MBR for a GPT disk."""
    mbr = bytearray(SECTOR_SIZE)
    # Partition 0: boot=0, start CHS=(0,2,0), type=0xee, end CHS=(0xff,0xff,0xff),
    # start LBA=1, size LBA=0xffffffff
    struct.pack_into(
        "<BBBBBBBBII",
        mbr,
        0x1BE,
        0x00,
        0x00, 0x02, 0x00,
        0xEE,
        0xFF, 0xFF, 0xFF,
        1,
        0xFFFFFFFF,
    )
    mbr[0x1FE] = 0x55
    mbr[0x1FF] = 0xAA
    return bytes(mbr)


def build_gpt_entries() -> bytes:
    """Build the 7 x 128-byte GPT partition entry array."""
    entries = bytearray(len(PARTITIONS) * 128)
    type_bytes = BASIC_DATA_TYPE_GUID.bytes_le
    for idx, (name, start_lba, end_lba, uniq_str) in enumerate(PARTITIONS):
        uniq_bytes = uuid.UUID(uniq_str).bytes_le
        name_utf16 = name.encode("utf-16le")
        if len(name_utf16) > 72:
            raise ValueError(f"Partition name too long: {name!r}")
        name_field = name_utf16.ljust(72, b"\x00")
        struct.pack_into(
            "<16s16sQQQ72s",
            entries,
            idx * 128,
            type_bytes,
            uniq_bytes,
            start_lba,
            end_lba,
            PART_ATTR_SUNXI,
            name_field,
        )
    return bytes(entries)


def build_gpt_header(entries_bytes: bytes) -> bytes:
    """Build the 512-byte primary GPT header with computed CRCs."""
    entries_crc = zlib.crc32(entries_bytes) & 0xFFFFFFFF
    hdr = bytearray(SECTOR_SIZE)
    # Note: Allwinner U-Boot sunxi_gpt sets reserved1 = 1 in the GPT header.
    struct.pack_into(
        "<8sIIIIQQQQ16sQIII",
        hdr,
        0,
        b"EFI PART",
        0x00010000,         # revision 1.0
        92,                 # header size
        0,                  # header CRC32 placeholder
        1,                  # reserved1 (Allwinner sunxi_gpt convention)
        LBA_GPT_HEADER,     # current_lba
        DISK_LAST_LBA,      # backup_lba
        FIRST_USABLE_LBA,   # first_usable_lba
        LAST_USABLE_LBA,    # last_usable_lba
        DISK_GUID.bytes_le, # disk_guid
        LBA_GPT_ENTRIES,    # partition_entries_lba
        len(PARTITIONS),    # num_partition_entries
        128,                # sizeof_partition_entry
        entries_crc,        # partition_array_crc32
    )
    hdr_crc = zlib.crc32(hdr[:92]) & 0xFFFFFFFF
    struct.pack_into("<I", hdr, 16, hdr_crc)
    return bytes(hdr)


def build_sdmmc_arg() -> bytes:
    """Build the 124-byte Allwinner sdmmc_arg record stored at LBA 24504 (0xbf7000).

    Layout (struct sunxi_mmc_arg / MMC_PRIV_INFO):
      0x00..0x0f: name[16] = "sdmmc_arg" (NUL-padded)
      0x10..0x13: version  = 1
      0x14..0x17: magic    = b"acmm" (0x6d6d6361 LE)
      0x18..0x1b: checksum = byte-sum of 0x00..0x7b with checksum field zeroed
      0x1c..0x1f: length   = 0x7c (124 bytes)
      0x20..0x2f: 16 zero bytes (reserved / boot_mmc_cfg)
      0x30..0x5f: 48 x 0xff (uncalibrated tune_sdly / tm4_smx_fx table)
      0x60:       0x00
      0x61..0x64: 4 x 0xff
      0x65..0x6a: 6 zero bytes
      0x6b:       0x08 (eMMC 8-bit bus width flag)
      0x6c..0x7b: 16 zero bytes
    """
    length = 0x7C
    rec = bytearray(length)
    rec[0x00:0x09] = b"sdmmc_arg"
    struct.pack_into("<I4sII", rec, 0x10, 1, b"acmm", 0, length)
    rec[0x30:0x60] = b"\xff" * 48
    rec[0x61:0x65] = b"\xff" * 4
    rec[0x6B] = 0x08
    checksum = sum(rec) & 0xFFFFFFFF
    struct.pack_into("<I", rec, 0x18, checksum)
    return bytes(rec)


def build_reserved_gpt(
    boot0: bytes,
    toc1_primary: bytes,
    toc1_backup: bytes,
    boot0_backup: bytes | None = None,
) -> bytes:
    """Assemble the complete 36-MiB reserved-gpt.bin image."""
    if boot0_backup is None:
        boot0_backup = boot0

    image = bytearray(TOTAL_SIZE)

    mbr = build_protective_mbr()
    gpt_entries = build_gpt_entries()
    gpt_header = build_gpt_header(gpt_entries)
    gpt_block = mbr + gpt_header + gpt_entries
    sdmmc_arg = build_sdmmc_arg()

    placements = (
        ("MBR+GPT (physical LBA 0)", LBA_MBR * SECTOR_SIZE, gpt_block),
        ("boot0 primary", LBA_BOOT0_PRIMARY * SECTOR_SIZE, boot0),
        ("boot0 backup", LBA_BOOT0_BACKUP * SECTOR_SIZE, boot0_backup),
        ("sdmmc_arg", LBA_SDMMC_ARG * SECTOR_SIZE, sdmmc_arg),
        ("sunxi-package primary", LBA_TOC1_PRIMARY * SECTOR_SIZE, toc1_primary),
        ("sunxi-package backup", LBA_TOC1_BACKUP * SECTOR_SIZE, toc1_backup),
        ("MBR+GPT (logical LBA 40960)", LBA_LOGICAL_OFFSET * SECTOR_SIZE, gpt_block),
    )

    prev_end = 0
    for label, off, blob in placements:
        end = off + len(blob)
        if off < prev_end:
            raise ValueError(f"Region overlap at {label}: 0x{off:x} < 0x{prev_end:x}")
        if end > TOTAL_SIZE:
            raise ValueError(f"Region {label} exceeds 36 MiB: 0x{end:x} > 0x{TOTAL_SIZE:x}")
        image[off:end] = blob
        prev_end = end

    return bytes(image)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot0", type=Path, required=True, help="Path to boot0.bin (49,152 B)")
    parser.add_argument("--boot0-backup", type=Path, default=None, help="Optional separate backup boot0.bin (defaults to --boot0)")
    parser.add_argument("--toc1-primary", type=Path, required=True, help="Path to primary sunxi-package.bin")
    parser.add_argument("--toc1-backup", type=Path, required=True, help="Path to backup sunxi-package-backup.bin")
    parser.add_argument("-o", "--output", type=Path, required=True, help="Output path for reserved-gpt.bin")
    parser.add_argument("--verify", type=Path, default=None, help="Optional reference reserved-gpt.bin to compare byte-for-byte")
    args = parser.parse_args()

    boot0 = args.boot0.read_bytes()
    boot0_backup = args.boot0_backup.read_bytes() if args.boot0_backup else None
    toc1_primary = args.toc1_primary.read_bytes()
    toc1_backup = args.toc1_backup.read_bytes()

    image = build_reserved_gpt(boot0, toc1_primary, toc1_backup, boot0_backup)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(image)

    digest = hashlib.sha256(image).hexdigest()
    print(f"Wrote {args.output} ({len(image)} bytes, SHA-256 {digest})")

    if args.verify is not None:
        ref = args.verify.read_bytes()
        if image == ref:
            print(f"PASS: 100% byte-identical to {args.verify} ({len(ref)} bytes)")
            return 0
        diffs = sum(1 for a, b in zip(image, ref) if a != b) + abs(len(image) - len(ref))
        first_diff = next((i for i, (a, b) in enumerate(zip(image, ref)) if a != b), min(len(image), len(ref)))
        print(f"FAIL: {diffs} differing bytes vs {args.verify} (first diff at 0x{first_diff:x})", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
