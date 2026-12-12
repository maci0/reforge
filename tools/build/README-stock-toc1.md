# Stock AD5M TOC1 packing

`pack-stock-toc1.py` constructs the unencrypted three-member `sunxi-package` used
by the captured AD5M. It takes explicit payloads; no firmware image, reference
header, original executable or proprietary packaging tool is needed to pack.
The output must be new; an existing file is never overwritten.

```sh
python3 tools/build/pack-stock-toc1.py \
  SOURCE_BUILD/u-boot.bin SOURCE_BUILD/optee.bin SOURCE_BUILD/toc-padded.dtb \
  NEW_OUTPUT/sunxi-package.bin
```

The caller must establish source provenance of those three files. The packer
cannot infer provenance from executable bytes. Both the 2023 primary U-Boot
(`--profile 2023-primary`) and the April 18, 2025 backup U-Boot
(`--profile 2025-backup`) are now reconstructed byte-identically from source,
as are both the primary (`br-external/board/reforge/stock/toc.dts`, PWM6) and
backup (`br-external/board/reforge/stock/toc-backup.dts`, PWM7) 59,392-byte
padded TOC DTBs. OP-TEE source closure is tracked separately (G02).

The 64-byte main and 368-byte item structures follow the published BSP's
`include/private_toc.h` (also retained in the boot0 source closure build).
This board's profile is three binary items, in order `u-boot`, `optee`, `dtb`,
unencrypted, run addresses and indices zero. Main serial/status/version/reserved
fields are zero. Main/item terminal tags are `0x3b45494d` / `0x3b454949`.
Payloads start at computed 2-KiB boundaries; the container is zero-filled to a
16-KiB boundary. Its checksum is the little-endian 32-bit word sum with the
checksum field temporarily set to `0x5f0a6c39`, modulo 2^32.

## Source-built U-Boot and DTB members

- **Primary 2023 U-Boot** (`31aaa8a085b4985dafdad87d97637fcc1d35a300101295edfaf51c826ff53019`, 966,656 B):
  `tools/build/build-stock-uboot.sh --profile 2023-primary SOURCE_ZIP CROSS_PREFIX OUTPUT_DIR`
- **Backup April 18, 2025 U-Boot** (`b31940650d2072b403cd109b4def5e435abf1326f8fd1292d67c83d0898ecfe3`, 966,656 B):
  `tools/build/build-stock-uboot.sh --profile 2025-backup SOURCE_ZIP CROSS_PREFIX OUTPUT_DIR`
  Uses `tools/build/patches/stock-uboot-2025-backup.patch` on the same pinned
  `CamelShoko/longan-t113-u-boot-2018` (`fc662c13...`) base: reverts the 2023
  debug `printf`s and `cmd/sunxi_burn.c` early return, updates `drivers/mmc/`
  to Allwinner's `uboot2018:2023-08-29 10:12:00` driver plus
  `drivers/sunxi_flash/sunxi_flashmap.c`, and applies FlashForge's
  `ifreq = CLK_25M;` eMMC clock cap in `sunxi_switch_to_best_bus`. Control DTB
  (`br-external/board/reforge/stock/u-boot-control.dts`, SHA-256 `488d06df...`)
  is identical to primary 2023. The 128-byte non-executable `/dev/urandom`
  `sunxi_challenge[]` initializer, `LOCALVERSION=-g2a24076-dirty`, and build
  timestamp (`Apr 18 2025 - 11:25:23 +0800`) are fixed build metadata recovered
  from the factory binary; the original private Git repository remains unrecovered.
- **Primary TOC DTB** (`2629b7fca484cad18a8a80094a6d3dcc544720637ea3ff0f28fb7ab385672c29`, 59,392 B):
  `br-external/board/reforge/stock/toc.dts` (PWM6) compiled with `dtc` and
  zero-padded to 59,392 bytes.
- **Backup TOC DTB** (`9cc6dbe97217514628c34741d905224e75e28c0958745cc552cbe438fc7f1e04`, 59,392 B):
  `br-external/board/reforge/stock/toc-backup.dts` (PWM7, matching `kernel.dts`,
  1-byte diff vs primary at offset `0x8a67`) compiled with `dtc` and zero-padded
  to 59,392 bytes.

## Verification

Both golden TOCs are reconstructed byte-for-byte from source-built U-Boot
(2023 primary and 2025 backup) and source-built padded TOC DTBs (primary PWM6
and backup PWM7), paired with OP-TEE (`7ccd7a54...`):
- Primary: 1,343,488 bytes, SHA-256
  `9345c28b17c90b994e7688bf611ca275b5be230ce6e9a0e9e74b8c7983f1bc07`.
- Backup: 1,343,488 bytes, SHA-256
  `8f6d733683e8e3bba479584983002be88fca56de01b08b4ddc8f0d84a9664849`.

**Reference OP-TEE was used only to validate TOC1 packing.** No reference
payload is committed or implicitly used by the recipe.

[Proof record](../../docs/board-notes/stock-toc-format-proof.json) records member
hashes and comparison boundaries. Three small tests check the wire layout,
alignment, untouched payloads, zero padding, checksum, empty-input rejection
and no-overwrite behavior:

```sh
python3 tests/release/test_stock_toc1_packer.py
python3 tests/release/test_stock_uboot.py
```

No package has been flashed or booted on hardware.
