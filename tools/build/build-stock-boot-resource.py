#!/usr/bin/env python3
"""Build an Allwinner fsbuild-compatible FAT16 boot-resource.part image (35,264,512 bytes).

Reconstructs the AD5M p1 (boot-resource) FAT16 filesystem from a directory of
payload files without copying any bytes from a reference boot-resource.part.

Two allocation modes are supported:
  - clean (default): contiguous sequential cluster allocation starting at cluster 2.
  - --stock-layout: reproduces the exact stock BPB, FAT1/FAT2 cluster chains,
    directory entry order, LFN/SFN records, and DOS timestamps of the captured
    stock boot-resource.part (all active metadata + all 26 file payloads match
    100% byte-for-byte; only unrecoverable machine-runtime slack and deleted-file
    clusters differ).

Pass --audit <reference-boot-resource.part> to print a complete region-by-region
byte comparison against the golden capture.
"""

import argparse
import hashlib
from pathlib import Path
import struct
import sys


SECTOR_SIZE = 512
SECTORS_PER_CLUSTER = 4
CLUSTER_SIZE = SECTOR_SIZE * SECTORS_PER_CLUSTER  # 2048 bytes
RESERVED_SECTORS = 1
NUM_FATS = 2
ROOT_ENTRY_COUNT = 512
FAT_SECTORS = 256
TOTAL_SECTORS_BPB = 262144  # 128 MiB declared in Allwinner fsbuild BPB
PARTITION_SECTORS = 68876   # 35,264,512 bytes actual GPT p1 size
PARTITION_SIZE = PARTITION_SECTORS * SECTOR_SIZE

FAT1_OFFSET = RESERVED_SECTORS * SECTOR_SIZE                     # 0x00200
FAT_BYTES = FAT_SECTORS * SECTOR_SIZE                            # 0x20000
FAT2_OFFSET = FAT1_OFFSET + FAT_BYTES                            # 0x20200
ROOT_OFFSET = FAT1_OFFSET + NUM_FATS * FAT_BYTES                 # 0x40200
ROOT_BYTES = ROOT_ENTRY_COUNT * 32                               # 0x04000
DATA_OFFSET = ROOT_OFFSET + ROOT_BYTES                           # 0x44200
MAX_PARTITION_CLUSTERS = (PARTITION_SIZE - DATA_OFFSET) // CLUSTER_SIZE

VOLUME_LABEL_BPB = b"Volumn\x00\x00\x00\x00\x00"
VOLUME_LABEL_DIR = b"Volumn     "
DOS_DATE_1980_01_01 = 0x0021

# Stock directory layout specification:
# (relative_path, sfn_11bytes, attr, (cdate, adate, wdate), stock_cluster_ranges)
# For directories, stock_cluster_ranges is a single 1-cluster range [(c, c)].
STOCK_ROOT_SPEC = (
    ("font32.sft",               b"FONT32  SFT", 0x20, (0x0021, 0x0021, 0x0021), ((3, 177),)),
    ("fastbootlogo.bmp",         b"FASTBO~1BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9433, 9995),)),
    ("font24.sft",               b"FONT24  SFT", 0x20, (0x0021, 0x0021, 0x0021), ((271, 439),)),
    ("uImage",                   b"UIMAGE     ", 0x20, (0x0021, 0x0021, 0x0021), ((178, 270), (440, 2883))),
    ("sunxi.dtb",                b"SUNXI   DTB", 0x20, (0x0021, 0x0021, 0x0021), ((2884, 2910),)),
    ("wavefile",                 b"WAVEFILE   ", 0x10, (0x0021, 0x0021, 0x0021), ((3004, 3004),)),
    ("bootlogo.bmp",             b"BOOTLOGOBMP", 0x20, (0x0000, 0x0000, 0x0021), ((7494, 8056),)),
    ("bat",                      b"BAT        ", 0x10, (0x0021, 0x0021, 0x0021), ((8057, 8057),)),
    ("magic.bin",                b"MAGIC   BIN", 0x20, (0x0021, 0x0021, 0x0021), ((9432, 9432),)),
    ("lcd_compatible_index.txt", b"LCD_CO~1TXT", 0x20, (0x0000, 0x0000, 0x0000), ((2911, 2911),)),
)

STOCK_SUBDIRS = {
    "wavefile": (
        ("default_5_8.awf", b"DEFAUL~1AWF", 0x20, (0x0021, 0x0021, 0x0021), ((3005, 6489),)),
        ("vcom.bin",        b"VCOM    BIN", 0x20, (0x0021, 0x0021, 0x0021), ((6490, 6490),)),
        ("default.awf",     b"DEFAULT AWF", 0x20, (0x0021, 0x0021, 0x0021), ((6491, 7493),)),
    ),
    "bat": (
        ("bempty.bmp",         b"BEMPTY  BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8058, 8116),)),
        ("bat4.bmp",           b"BAT4    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8117, 8175),)),
        ("battery_charge.bmp", b"BATTER~1BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8176, 8219),)),
        ("bat3.bmp",           b"BAT3    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8220, 8278),)),
        ("low_pwr.bmp",        b"LOW_PWR BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8279, 8841),)),
        ("bat9.bmp",           b"BAT9    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8842, 8900),)),
        ("bat6.bmp",           b"BAT6    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8901, 8959),)),
        ("bat8.bmp",           b"BAT8    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((8960, 9018),)),
        ("battery.bmp",        b"BATTERY BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9019, 9077),)),
        ("bat10.bmp",          b"BAT10   BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9078, 9136),)),
        ("bat1.bmp",           b"BAT1    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9137, 9195),)),
        ("bat7.bmp",           b"BAT7    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9196, 9254),)),
        ("bat2.bmp",           b"BAT2    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9255, 9313),)),
        ("bat5.bmp",           b"BAT5    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9314, 9372),)),
        ("bat0.bmp",           b"BAT0    BMP", 0x20, (0x0021, 0x0021, 0x0021), ((9373, 9431),)),
    ),
}


def sfn_checksum(sfn: bytes) -> int:
    """Compute the standard 8-bit FAT LFN checksum over an 11-byte SFN."""
    chk = 0
    for b in sfn:
        chk = (((chk & 1) << 7) + (chk >> 1) + b) & 0xFF
    return chk


def encode_lfn_entries(long_name: str, sfn: bytes) -> bytes:
    """Encode FAT VFAT LFN directory entries (in reverse order, 0x40|N down to 1)."""
    chk = sfn_checksum(sfn)
    utf16_units = [ord(ch) for ch in long_name]
    n_entries = (len(utf16_units) + 12) // 13
    # Pad final entry: NUL terminator if not exact multiple of 13, then 0xFFFF
    total_slots = n_entries * 13
    if len(utf16_units) < total_slots:
        utf16_units.append(0x0000)
        utf16_units.extend([0xFFFF] * (total_slots - len(utf16_units)))

    out = bytearray()
    for seq in range(n_entries, 0, -1):
        chunk = utf16_units[(seq - 1) * 13 : seq * 13]
        ord_byte = seq | (0x40 if seq == n_entries else 0x00)
        ent = bytearray(32)
        ent[0] = ord_byte
        struct.pack_into("<5H", ent, 1, *chunk[0:5])
        ent[11] = 0x0F  # ATTR_LONG_NAME
        ent[12] = 0x00
        ent[13] = chk
        struct.pack_into("<6H", ent, 14, *chunk[5:11])
        struct.pack_into("<H", ent, 26, 0)
        struct.pack_into("<2H", ent, 28, *chunk[11:13])
        out.extend(ent)
    return bytes(out)


def encode_sfn_entry(
    sfn: bytes,
    attr: int,
    first_cluster: int,
    file_size: int,
    cdate: int = DOS_DATE_1980_01_01,
    adate: int = DOS_DATE_1980_01_01,
    wdate: int = DOS_DATE_1980_01_01,
) -> bytes:
    """Encode a 32-byte FAT16 short directory entry."""
    return struct.pack(
        "<11sBBBHHHHHHHI",
        sfn,
        attr,
        0x00,  # ntres
        0x00,  # crt_time_tenth
        0x0000,
        cdate,
        adate,
        (first_cluster >> 16) & 0xFFFF,
        0x0000,
        wdate,
        first_cluster & 0xFFFF,
        file_size,
    )


def build_bpb() -> bytes:
    """Build the 512-byte Allwinner fsbuild-compatible FAT16 boot sector."""
    bpb = bytearray(SECTOR_SIZE)
    bpb[0:3] = b"\xe9\x00\x00"
    bpb[3:11] = b"        "
    struct.pack_into(
        "<HBHBHHBHHHII",
        bpb,
        11,
        SECTOR_SIZE,
        SECTORS_PER_CLUSTER,
        RESERVED_SECTORS,
        NUM_FATS,
        ROOT_ENTRY_COUNT,
        0,                   # tot_sec16
        0xF8,                # media
        FAT_SECTORS,         # fat_sz16
        0,                   # sec_per_trk
        0,                   # num_heads
        0,                   # hidd_sec
        TOTAL_SECTORS_BPB,   # tot_sec32 (128 MiB declared)
    )
    struct.pack_into(
        "<BBBI11s8s",
        bpb,
        36,
        0x00,                # drv_num
        0x00,                # reserved1
        0x00,                # boot_sig
        0x00000000,          # vol_id
        VOLUME_LABEL_BPB,    # vol_lab ("Volumn\0...")
        b"FAT16   ",         # fil_sys_type
    )
    bpb[510] = 0x55
    bpb[511] = 0xAA
    return bytes(bpb)


def expand_ranges(ranges: tuple[tuple[int, int], ...]) -> list[int]:
    chain: list[int] = []
    for start, end in ranges:
        chain.extend(range(start, end + 1))
    return chain


def build_boot_resource(input_dir: Path, stock_layout: bool = False) -> bytes:
    """Build the 35,264,512-byte FAT16 boot-resource.part image."""
    image = bytearray(PARTITION_SIZE)
    image[0:SECTOR_SIZE] = build_bpb()

    fat = [0] * (FAT_BYTES // 2)
    fat[0] = 0xFFF8
    fat[1] = 0xFFFF
    next_free_cluster = 2

    def alloc_chain(n_clusters: int, stock_ranges: tuple[tuple[int, int], ...]) -> list[int]:
        nonlocal next_free_cluster
        if stock_layout:
            chain = expand_ranges(stock_ranges)
            if len(chain) != n_clusters:
                raise ValueError(
                    f"Stock cluster chain length {len(chain)} != required {n_clusters} clusters"
                )
        else:
            chain = list(range(next_free_cluster, next_free_cluster + n_clusters))
            next_free_cluster += n_clusters
        for i, c in enumerate(chain):
            if fat[c] != 0:
                raise ValueError(f"Cluster {c} already allocated")
            fat[c] = chain[i + 1] if i + 1 < len(chain) else 0xFFFF
        return chain

    def write_cluster_data(chain: list[int], payload: bytes) -> None:
        for i, c in enumerate(chain):
            off = DATA_OFFSET + (c - 2) * CLUSTER_SIZE
            chunk = payload[i * CLUSTER_SIZE : (i + 1) * CLUSTER_SIZE]
            image[off : off + len(chunk)] = chunk

    root_entries = bytearray()
    # Root entry 0: Volume label
    root_entries.extend(encode_sfn_entry(VOLUME_LABEL_DIR, 0x08, 0, 0, 0, 0, 0))

    for name, sfn, attr, dates, stock_ranges in STOCK_ROOT_SPEC:
        cdate, adate, wdate = dates if stock_layout else (DOS_DATE_1980_01_01,) * 3
        if attr & 0x10:
            # Subdirectory
            dir_chain = alloc_chain(1, stock_ranges)
            dir_cluster = dir_chain[0]
            root_entries.extend(encode_lfn_entries(name, sfn))
            root_entries.extend(encode_sfn_entry(sfn, 0x10, dir_cluster, 0, cdate, adate, wdate))

            sub_entries = bytearray()
            sub_entries.extend(encode_sfn_entry(b".          ", 0x10, dir_cluster, 0))
            sub_entries.extend(encode_sfn_entry(b"..         ", 0x10, 0, 0))
            for sub_name, sub_sfn, sub_attr, sub_dates, sub_ranges in STOCK_SUBDIRS[name]:
                fpath = input_dir / name / sub_name
                if not fpath.is_file():
                    raise FileNotFoundError(f"Missing required payload file: {fpath}")
                payload = fpath.read_bytes()
                n_clus = max(1, (len(payload) + CLUSTER_SIZE - 1) // CLUSTER_SIZE)
                chain = alloc_chain(n_clus, sub_ranges)
                write_cluster_data(chain, payload)
                sc, sa, sw = sub_dates if stock_layout else (DOS_DATE_1980_01_01,) * 3
                sub_entries.extend(encode_lfn_entries(sub_name, sub_sfn))
                sub_entries.extend(encode_sfn_entry(sub_sfn, sub_attr, chain[0], len(payload), sc, sa, sw))
            write_cluster_data(dir_chain, bytes(sub_entries))
        else:
            fpath = input_dir / name
            if not fpath.is_file():
                raise FileNotFoundError(f"Missing required payload file: {fpath}")
            payload = fpath.read_bytes()
            n_clus = max(1, (len(payload) + CLUSTER_SIZE - 1) // CLUSTER_SIZE)
            chain = alloc_chain(n_clus, stock_ranges)
            write_cluster_data(chain, payload)
            root_entries.extend(encode_lfn_entries(name, sfn))
            root_entries.extend(encode_sfn_entry(sfn, attr, chain[0], len(payload), cdate, adate, wdate))

    if len(root_entries) > ROOT_BYTES:
        raise ValueError(f"Root directory overflow: {len(root_entries)} > {ROOT_BYTES}")
    image[ROOT_OFFSET : ROOT_OFFSET + len(root_entries)] = root_entries

    fat_bytes = struct.pack(f"<{len(fat)}H", *fat)
    image[FAT1_OFFSET : FAT1_OFFSET + FAT_BYTES] = fat_bytes
    image[FAT2_OFFSET : FAT2_OFFSET + FAT_BYTES] = fat_bytes

    return bytes(image)


def audit_against_reference(gen: bytes, ref: bytes) -> None:
    """Print a region-by-region byte diff breakdown against reference boot-resource.part."""
    def count_diffs(a: bytes, b: bytes) -> int:
        return sum(1 for x, y in zip(a, b) if x != y) + abs(len(a) - len(b))

    print("\n=== Byte-Level Audit vs Reference boot-resource.part ===")
    print(f"  Size:         gen={len(gen)} ref={len(ref)} (match={len(gen) == len(ref)})")
    print(f"  BPB (512 B):  {count_diffs(gen[:512], ref[:512])} differing bytes")
    print(f"  FAT1 (128K):  {count_diffs(gen[FAT1_OFFSET:FAT1_OFFSET+FAT_BYTES], ref[FAT1_OFFSET:FAT1_OFFSET+FAT_BYTES])} differing bytes")
    print(f"  FAT2 (128K):  {count_diffs(gen[FAT2_OFFSET:FAT2_OFFSET+FAT_BYTES], ref[FAT2_OFFSET:FAT2_OFFSET+FAT_BYTES])} differing bytes")

    # Root dir: entries 0..22 (active = 736 bytes) vs entry 23 (deleted BOOT.BMP = 32 bytes) vs rest
    root_gen = gen[ROOT_OFFSET : ROOT_OFFSET + ROOT_BYTES]
    root_ref = ref[ROOT_OFFSET : ROOT_OFFSET + ROOT_BYTES]
    print(f"  Root active (ent 0..22, 736 B):  {count_diffs(root_gen[:736], root_ref[:736])} differing bytes")
    print(f"  Root deleted (ent 23, 32 B):     {count_diffs(root_gen[736:768], root_ref[736:768])} differing bytes (deleted BOOT.BMP)")
    print(f"  Root trailing (ent 24..511):     {count_diffs(root_gen[768:], root_ref[768:])} differing bytes")

    # Active clusters vs slack vs unallocated
    ref_fat = struct.unpack(f"<{FAT_BYTES // 2}H", ref[FAT1_OFFSET : FAT1_OFFSET + FAT_BYTES])
    alloc_set = {c for c in range(2, MAX_PARTITION_CLUSTERS + 2) if ref_fat[c] != 0}

    subdir_diffs = 0
    for dname, _, _, _, dranges in STOCK_ROOT_SPEC:
        if dname in STOCK_SUBDIRS:
            c = dranges[0][0]
            off = DATA_OFFSET + (c - 2) * CLUSTER_SIZE
            subdir_diffs += count_diffs(gen[off : off + CLUSTER_SIZE], ref[off : off + CLUSTER_SIZE])
    print(f"  Subdirs (wavefile/, bat/):       {subdir_diffs} differing bytes")

    # Check all allocated clusters vs unallocated clusters
    alloc_diffs = 0
    alloc_diff_clusters = []
    unalloc_diffs = 0
    unalloc_diff_clusters = 0
    for c in range(2, MAX_PARTITION_CLUSTERS + 2):
        off = DATA_OFFSET + (c - 2) * CLUSTER_SIZE
        d = count_diffs(gen[off : off + CLUSTER_SIZE], ref[off : off + CLUSTER_SIZE])
        if d:
            if c in alloc_set:
                alloc_diffs += d
                alloc_diff_clusters.append((c, d))
            else:
                unalloc_diffs += d
                unalloc_diff_clusters += 1

    print(f"  Allocated cluster diffs:         {alloc_diffs} bytes across {len(alloc_diff_clusters)} clusters: {alloc_diff_clusters}")
    print(f"  Unallocated cluster diffs:       {unalloc_diffs} bytes across {unalloc_diff_clusters} clusters (deleted files)")
    total_diffs = count_diffs(gen, ref)
    print(f"  TOTAL differing bytes:           {total_diffs} / {len(ref)} ({100.0 * (len(ref) - total_diffs) / len(ref):.4f}% identical)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, required=True, help="Directory containing the 26 boot-resource payload files")
    parser.add_argument("-o", "--output", type=Path, required=True, help="Output path for boot-resource.part")
    parser.add_argument("--stock-layout", action="store_true", help="Reproduce exact stock cluster allocation and timestamps")
    parser.add_argument("--audit", type=Path, default=None, help="Optional reference boot-resource.part for region-by-region diff audit")
    args = parser.parse_args()

    image = build_boot_resource(args.input_dir, stock_layout=args.stock_layout)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(image)

    digest = hashlib.sha256(image).hexdigest()
    mode = "stock-layout" if args.stock_layout else "clean"
    print(f"Wrote {args.output} ({len(image)} bytes, mode={mode}, SHA-256 {digest})")

    if args.audit is not None:
        audit_against_reference(image, args.audit.read_bytes())

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
