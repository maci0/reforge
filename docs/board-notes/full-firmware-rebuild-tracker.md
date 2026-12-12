# Full AD5M Firmware & OS From-Scratch Rebuild Tracker

Tracks every component required to rebuild the complete FlashForge Adventurer 5M / 5M Pro firmware and OS image from scratch from source (excluding FlashForge's proprietary `firmwareExe` UI binary, whose toolchain is still fingerprinted in `lab/firmwareexe-rebrew/`).

Legend: ✅ **Verified 100% byte-identical / source-built** · 🔄 **In progress** · ❌ **Not yet rebuilt from source** · 🚫 **Explicitly excluded (proprietary)**

---

## 1. Early Boot & SoC Firmware

| Component | Target Size | Toolchain | Status | Notes / Proof |
|---|---:|---|:---:|---|
| `boot0` (primary & backup SPL) | 49,152 B | Linaro GCC 7.2.1 (`arm-linux-gnueabi`) + Linaro GCC 4.6.3 (`boot0` lib) | ✅ | 100% byte-identical (`f9397c28…`) with opt-in `BOOT0_COMMIT_LABEL=5224261`; default archive-only (`dcc60dce…`) preserved ([`build-stock-boot0.sh`](../../tools/build/build-stock-boot0.sh)) |
| Primary U-Boot (2023) | 966,656 B | Linaro GCC 7.2.1 (`arm-linux-gnueabi`) | ✅ | 100% byte-identical (`31aaa8a0…`) ([`build-stock-uboot.sh`](../../tools/build/build-stock-uboot.sh)) |
| Backup U-Boot (April 2025) | 966,656 B | Linaro GCC 7.2.1 (`arm-linux-gnueabi`) | ✅ | 100% byte-identical (`b3194065…`) ([`stock-uboot-2025-backup.patch`](../../tools/build/patches/stock-uboot-2025-backup.patch)) |
| DTBs (kernel, primary TOC, backup TOC, U-Boot control) | 59,392 B (TOC) | `dtc` (Device Tree Compiler) | ✅ | All 4 DTBs 100% byte-identical (`2629b7fc…`, `9cc6dbe9…`, etc.) |
| OP-TEE SRAM standby (`standby.bin` & 16-KiB wrapper) | 8,400 B / 16,384 B | Linaro GCC 5.3.1 (`arm-linux-gnueabi`, `-marm -O2`) | ✅ | 100% byte-identical (`4b3d43d3…`, 0 diffs in `0x4000..0x7fff`) |
| OP-TEE secure OS carrier (`optee.bin`) | 300,248 B | Linaro GCC 5.3.1 (`arm-linux-gnueabi`, Thumb-2) | 🔄 | Exact 300,248 B (0-B delta), 0 warnings, **1,226 / 1,229 (99.76%)** functions size-matched, header only 3 diffs, `.bss` end exact `0x41b54efc`, `.data` 0 non-pointer diffs, first 339 funcs `va_delta=0` & last 888 at constant `-4` (`sunxi_keybox_store` 692/696 B); tracked in [`lab/optee-rebrew/`](../../lab/optee-rebrew/README.md) |
| Primary & backup TOC1 (`sunxi-package*.bin`) | 1,343,488 B ×2 | Python [`pack-stock-toc1.py`](../../tools/build/pack-stock-toc1.py) | 🔄 | Packer 100% byte-identical (`9345c28b…`, `8f6d7336…`) with source U-Boot + DTBs; awaits final OP-TEE carrier closure |
| DSP0 FreeRTOS ELF (`dsp0.elf`) | 261,240 B | Cadence Xtensa XCC 14.04 (`RI-2020.4`, `aw_axi_cfg0`) via Rebrew + `dsp_pack.c` | ✅ | 100% byte-identical (`61ed4f19…`, 31/31 sections) ([`lab/dsp-rebrew/`](../../lab/dsp-rebrew/README.md)) |
| DSP0 1-MiB flash partition (`dsp0.part`) | 1,048,576 B | Python [`rebuild-dsp.py`](../../lab/dsp-rebrew/rebuild-dsp.py) (64-KiB chunked / 512-B sector writer) | ✅ | 100% byte-identical (`3ce7c4ff…`, including 392-B 64-KiB-buffer tail) |

---

## 2. Linux Kernel & Modules

| Component | Target Size | Toolchain | Status | Notes / Proof |
|---|---:|---|:---:|---|
| BSP Linux 5.4.61 (`Image` / `zImage` / `uImage`) | 5,195,072 B | Linaro GCC 5.3.1 (`arm-linux-gnueabi`) + `mkimage` + host `gzip` | ✅ | 100% byte-identical (`13c17296…`) with authorized 20-B build-ID patch ([`build-bsp-kernel-stock.sh`](../../tools/build/build-bsp-kernel-stock.sh)) |
| Out-of-tree Wi-Fi driver (`rtl8821cu.ko`) | 2,441,368 B | Linaro GCC 5.3.1 (`arm-linux-gnueabi`) | ✅ | 100% byte-identical (`7c0a0367…`) |
| Natural unpatched `vmlinux` ELF provenance (G08) | — | Linaro GCC 5.3.1 (`arm-linux-gnueabi`) | ❌ | Accepted residual (delivery `uImage` matches stock) |

---

## 3. Partitions, Filesystems & Whole-Disk Image

| Component | Target Size | Toolchain | Status | Notes / Proof |
|---|---:|---|:---:|---|
| 36-MiB reserved + GPT prefix (`reserved-gpt.bin`) | 37,748,736 B | Python [`build-stock-reserved-gpt.py`](../../tools/build/build-stock-reserved-gpt.py) | ✅ | 100% byte-identical (`e5ac1cab…`, MBR + GPT + `sdmmc_arg` + boot copies + 20-MiB mirror) |
| `boot-resource.part` (p1, FAT16) | 35,264,512 B | Python [`build-stock-boot-resource.py`](../../tools/build/build-stock-boot-resource.py) (`fsbuild`-compatible FAT16) | ✅ | 0 diffs across BPB, FAT1/FAT2, active root entries, subdirs & all 26 active file payloads; remaining 1.17 MB forensically confirmed as unrecoverable deleted-file & live U-Boot DRAM slack |
| `env` & `env-redund` (p2 / p3) | 1,048,576 B ×2 | `mkenvimage` / Python [`build-stock-board-data.py`](../../tools/build/build-stock-board-data.py) | ✅ | 100% byte-identical (`6c8985dc…`) |
| Inactive Android `boot.img` (p4) | 34.4 MiB | `mkbootimg` | ❌ | Unused by active U-Boot env (which boots p1 `uImage` + `sunxi.dtb`); not yet source-repacked |
| Stock OS rootfs (`p6`, ext4) | 1.3 GiB | Linaro GCC 5.3.1 (Tina base) + Linaro GCC 4.9.4 (FlashForge `/opt/`) + Go 1.10 (`ffstartup-arm`) + `mke2fs` | 🔄 | Full inventory & 7-phase rebuild plan written ([`2026-12-11-full-stock-os-rebuild-plan.md`](../plans/2026-12-11-full-stock-os-rebuild-plan.md)); ReForge's own modern Buildroot rootfs (GCC 15) already builds cleanly |
| `UDISK` user data partition (`p7`, ext4) | 5.9 GiB | `mke2fs` | ❌ | Blank/template ext4 image assembly not yet wired |
| End-to-end whole-disk image assembler | 7.3 GiB | Python / `sgdisk` / `dd` | ❌ | Ties all source-built partitions + backup GPT into one bootable full-eMMC image |

---

## 4. Userspace & MCU Firmware

| Component | Target | Toolchain | Status | Notes / Proof |
|---|---|---|:---:|---|
| FlashForge `firmwareExe` UI binary | Proprietary (9.95 MB, unstripped `.symtab`, 23,751 funcs) | **Linaro GCC 4.9.4 (`4.9-2017.01`)** + GNU AS 2.24.0 + `eglibc 2.19` + `GLIBCXX_3.4.20` (`-march=armv7-a -mtune=cortex-a9 -mfloat-abi=soft -mthumb -O2 -std=gnu++11`) + **Qt 4.8.6 `qmake`** | 🚫 | Explicitly excluded from source rebuild; tracked Rebrew project & full fingerprint in [`lab/firmwareexe-rebrew/`](../../lab/firmwareexe-rebrew/README.md) |
| Stock open-source rootfs packages (BusyBox, glibc, Qt 4.8.6, Python 3.7.11, Klipper v0.11, FFmpeg 4.0.2, OpenSSL 1.0.2d/1.1, curl 7.55.1, Boost 1.58.0, init scripts) | `p6` rootfs | Linaro GCC 5.3.1 + Linaro GCC 4.9.4 (`arm-linux-gnueabi`, soft-float) | 🔄 | Complete package/version inventory & rebuild plan in [`2026-12-11-full-stock-os-rebuild-plan.md`](../plans/2026-12-11-full-stock-os-rebuild-plan.md) |
| Open-source Klipper 13 MCU firmware (ReForge replacement) | N32G455 | `arm-none-eabi-gcc` (source-built newlib/MCU closure) | ✅ | Cleanly source-built across dual builds (12 packaged files) |
| Factory N32G455 MCU apps (`Mainboard-20230831.bin`, `Eboard-*.hex`) | N32G455 | `gcc-arm-none-eabi` 9.2.1 + Binutils 2.34 (`newlib-nano`, `-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=softfp`, no `-flto`) + Nationstech N32G45x StdPeriph SDK | ❌ | Cataloged across all 29 OTAs; out-of-tree Nationstech SDK project with proprietary loadcell/TVOC spoofing |
| Factory Eboard 64-KiB IAP bootloader (`0x08000000..0x0800ffff`) | N32G455 | Unknown (ARM Cortex-M4) | ❌ | Absent from all OTAs; requires physical SWD/JTAG dump |
| Physical flashing & on-hardware boot verification (G12) | Device | Hardware eMMC / FEL | ❌ | Not yet tested on physical hardware |
