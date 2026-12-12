# Full AD5M Firmware & OS From-Scratch Rebuild Tracker

Tracks every component required to rebuild the complete FlashForge Adventurer 5M / 5M Pro firmware and OS image from scratch from source (excluding FlashForge's proprietary `firmwareExe` UI binary).

Legend: ✅ **Verified 100% byte-identical / source-built** · 🔄 **In progress** · ❌ **Not yet rebuilt from source** · 🚫 **Explicitly excluded (proprietary)**

---

## 1. Early Boot & SoC Firmware

| Component | Target Size | Status | Notes / Proof |
|---|---:|:---:|---|
| `boot0` (primary & backup SPL) | 49,152 B | ✅ | 100% byte-identical (`f9397c28…`) with opt-in `BOOT0_COMMIT_LABEL=5224261`; default archive-only (`dcc60dce…`) preserved ([`build-stock-boot0.sh`](../../tools/build/build-stock-boot0.sh)) |
| Primary U-Boot (2023) | 966,656 B | ✅ | 100% byte-identical (`31aaa8a0…`) ([`build-stock-uboot.sh`](../../tools/build/build-stock-uboot.sh)) |
| Backup U-Boot (April 2025) | 966,656 B | ✅ | 100% byte-identical (`b3194065…`) ([`stock-uboot-2025-backup.patch`](../../tools/build/patches/stock-uboot-2025-backup.patch)) |
| DTBs (kernel, primary TOC, backup TOC, U-Boot control) | 59,392 B (TOC) | ✅ | All 4 DTBs 100% byte-identical (`2629b7fc…`, `9cc6dbe9…`, etc.) |
| OP-TEE SRAM standby (`standby.bin` & 16-KiB wrapper) | 8,400 B / 16,384 B | ✅ | 100% byte-identical (`4b3d43d3…`, 0 diffs in `0x4000..0x7fff`) |
| OP-TEE secure OS carrier (`optee.bin`) | 300,248 B | 🔄 | Exact 300,248 B (0-B delta), 0 warnings, **1,219 / 1,229 (99.2%)** functions matched, `.data` 0 non-pointer diffs; Wave 6 closing last 10 entries + 4 funcs |
| Primary & backup TOC1 (`sunxi-package*.bin`) | 1,343,488 B ×2 | 🔄 | Packer 100% byte-identical (`9345c28b…`, `8f6d7336…`) with source U-Boot + DTBs; awaits final OP-TEE carrier closure |
| DSP0 FreeRTOS ELF (`dsp0.elf`) | 261,240 B | ✅ | 100% byte-identical (`61ed4f19…`, 31/31 sections) ([`lab/dsp-rebrew/`](../../lab/dsp-rebrew/README.md)) |
| DSP0 1-MiB flash partition (`dsp0.part`) | 1,048,576 B | ✅ | 100% byte-identical (`3ce7c4ff…`, including 392-B 64-KiB-buffer tail) |

---

## 2. Linux Kernel & Modules

| Component | Target Size | Status | Notes / Proof |
|---|---:|:---:|---|
| BSP Linux 5.4.61 (`Image` / `zImage` / `uImage`) | 5,195,072 B | ✅ | 100% byte-identical (`13c17296…`) with authorized 20-B build-ID patch ([`build-bsp-kernel-stock.sh`](../../tools/build/build-bsp-kernel-stock.sh)) |
| Out-of-tree Wi-Fi driver (`rtl8821cu.ko`) | 2,441,368 B | ✅ | 100% byte-identical (`7c0a0367…`) |
| Natural unpatched `vmlinux` ELF provenance (G08) | — | ❌ | Accepted residual (delivery `uImage` matches stock) |

---

## 3. Partitions, Filesystems & Whole-Disk Image

| Component | Target Size | Status | Notes / Proof |
|---|---:|:---:|---|
| 36-MiB reserved + GPT prefix (`reserved-gpt.bin`) | 37,748,736 B | ✅ | 100% byte-identical (`e5ac1cab…`, MBR + GPT + `sdmmc_arg` + boot copies + 20-MiB mirror) ([`build-stock-reserved-gpt.py`](../../tools/build/build-stock-reserved-gpt.py)) |
| `boot-resource.part` (p1, FAT16) | 35,264,512 B | ✅ | 0 diffs across BPB, FAT1/FAT2, active root entries, subdirs & all 26 active file payloads ([`build-stock-boot-resource.py`](../../tools/build/build-stock-boot-resource.py)); remaining 1.17 MB forensically confirmed as unrecoverable deleted-file & live U-Boot DRAM slack |
| `env` & `env-redund` (p2 / p3) | 1,048,576 B ×2 | ✅ | 100% byte-identical (`6c8985dc…`) |
| Inactive Android `boot.img` (p4) | 34.4 MiB | ❌ | Unused by active U-Boot env (which boots p1 `uImage` + `sunxi.dtb`); not yet source-repacked |
| Stock OS rootfs (`p6`, ext4) | 1.3 GiB | 🔄 | Audit & from-scratch rebuild plan in progress (`rootfs-audit` worker); ReForge's own modern Buildroot rootfs already builds cleanly |
| `UDISK` user data partition (`p7`, ext4) | 5.9 GiB | ❌ | Blank/template ext4 image assembly not yet wired |
| End-to-end whole-disk image assembler | 7.3 GiB | ❌ | Ties all source-built partitions + backup GPT into one bootable full-eMMC image |

---

## 4. Userspace & MCU Firmware

| Component | Target | Status | Notes / Proof |
|---|---|---:|---|
| FlashForge `firmwareExe` UI binary | Proprietary | 🚫 | Explicitly excluded from source rebuild |
| Stock open-source rootfs packages (BusyBox, glibc, Qt, Python, Klipper, libs, init scripts) | `p6` rootfs | 🔄 | Inventory & pinned from-scratch Buildroot/Tina plan in progress (`rootfs-audit`) |
| Open-source Klipper 13 MCU firmware (ReForge replacement) | N32G455 | ✅ | Cleanly source-built across dual builds (12 packaged files) |
| Factory N32G455 MCU apps (`Mainboard-20230831.bin`, `Eboard-*.hex`) | N32G455 | ❌ | Cataloged across all 29 OTAs; out-of-tree Nationstech StdPeriph SDK project with proprietary loadcell/TVOC spoofing |
| Factory Eboard 64-KiB IAP bootloader (`0x08000000..0x0800ffff`) | N32G455 | ❌ | Absent from all OTAs; requires physical SWD/JTAG dump |
| Physical flashing & on-hardware boot verification (G12) | Device | ❌ | Not yet tested on physical hardware |
