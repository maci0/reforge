# Proposed Reforge GitHub Organization & Repository Structure

**Status:** Proposed (documented only — **not yet implemented**).

## Motivation

As byte-identical firmware reconstruction, full-rootfs rebuilding, and stock OTA archiving have grown, keeping everything inside a single repository mixes three very different audiences, clone sizes, and legal/licensing boundaries:

1. **End users & OS contributors** building ReForge OS want a lean, fast-to-clone Buildroot distro without multi-GB OTA archives, historical cross-compilers, or reverse-engineering proofs.
2. **Byte-identical decompilation & full stock firmware/rootfs reconstruction** needs its own CI, Rebrew workflows, proof JSONs, board notes, and historical-toolchain pipelines — and should stay tightly coupled with its reverse-engineering research so proofs and patches never drift across repos.
3. **Stock OTA archives and non-redistributable vendor dumps/toolchains** must remain isolated from the OS repository for size and licensing reasons.

---

## Proposed 4-Repository Layout (`reforge` GitHub Org)

| Repository | Visibility | Role & Scope |
|---|---|---|
| **`reforge`** | Public | **ReForge OS** — lean Buildroot distribution (`br-external/`), mainline/BSP kernels, `cloudblock`, Klipper 13 / Moonraker / Phobos / UI integration, recovery runbook, and user-facing releases. |
| **`ad5m-decomp`** | Public | **Complete stock AD5M / 5M Pro firmware & rootfs reconstruction + reverse engineering** — rebuilds the *entire* stock firmware stack from scratch from source (early boot, DSP0, OP-TEE, U-Boot, kernel, modules, MCU, stock rootfs, and full partition/disk assembly) alongside all research notes, proofs, and Rebrew labs. |
| **`ff5adm-fw-archive`** | Public | **Stock OTA firmware archive** — `blobs/stock/` (all official FlashForge OTA tarballs through 5.2.0+), `firmware-manifest.tsv`, `fetch-all-firmware.sh`, and per-release `analysis/stock-fw-*-diff.md` teardowns. |
| **`ad5m-private-inputs`** | Private | **Non-redistributable vendor inputs** (renamed from `reforge-dsp-inputs`) — proprietary toolchains (`xtensa-xcc` 14.04), raw device dumps (`golden.img` slices: `boot0.bin`, `optee.bin`, `u-boot-backup.bin`, `dtb-backup.bin`, `sunxi-package*.bin`, `dsp0.part`, `boot-resource.part`, `reserved-gpt.bin`), and IDA databases. |

---

## Detailed Ownership

### 1. `reforge` (OS Distribution)
- `br-external/` (Buildroot configs, packages, overlays, `cloudblock`)
- Modern mainline/BSP kernel build scripts (`tools/build/build-mainline-kernel.sh`, `build-bsp-kernel.sh`, `build.sh`, `build-variant.sh`)
- Recovery & live-mode tooling (`tools/recovery/`, `docs/boot.md`, `docs/live-mode.md`, `docs/ota.md`)
- End-user docs, QEMU tests, and GitHub Releases

### 2. `ad5m-decomp` (Full Stock Firmware & Rootfs Reconstruction + Research)
Owns **source-only reconstruction of the entire stock AD5M firmware and rootfs** from scratch, plus all research and verification proofs:
- **Early boot & SoC firmware:**
  - `boot0` (eGON.BT0 SPL)
  - Primary (2023) & backup (2025) U-Boot + primary/backup/kernel/control DTBs
  - OP-TEE secure OS (`optee.bin` + embedded 8,400-byte SRAM standby)
  - Primary & backup TOC1 (`sunxi-package*.bin`)
  - Xtensa HiFi4 FreeRTOS DSP0 (`lab/dsp-rebrew/` — `dsp0.elf` + 1-MiB `dsp0.part`)
- **Linux kernel, modules & stock rootfs:**
  - Historical Linaro 5.3.1 BSP kernel (`Image`/`zImage`/`uImage`) & out-of-tree `rtl8821cu.ko`
  - **Full stock rootfs rebuild from source** (Buildroot / Tina userspace, stock init scripts, libraries, and open-source packages + cleanly documented boundaries for any proprietary vendor binaries such as `firmwareExe`)
- **MCU firmware:**
  - Factory N32G455 Mainboard & Eboard application reconstructions (and IAP once dumped)
- **Partition & disk assembly:**
  - `reserved-gpt.bin` (36 MiB MBR/GPT + boot copies + `sdmmc_arg`)
  - `boot-resource.part` (FAT16), `env` / `env-redund`, `dsp0.part`, and full disk image assembly
- **Research & proofs:**
  - `docs/board-notes/` (including `byte-identical-bringup-gaps.md` and all `*-proof.json` manifests)
  - `docs/reverse-engineering/` and `docs/research/`
  - Rebrew projects, verification suites, and CI checks

### 3. `ff5adm-fw-archive` (Stock OTA Archive)
- Remains the single canonical archive of official FlashForge OTA packages (`blobs/stock/`), SHA-256 manifest (`firmware-manifest.tsv`), fetch/verify scripts, and per-version diff writeups (`analysis/`).
- Feeds both `reforge` (e.g., new cloud domains for `cloudblock`) and `ad5m-decomp` (stock reference binaries for MCU/kernel/rootfs verification).

### 4. `ad5m-private-inputs` (Private Reference Inputs)
- Holds non-redistributable compiler images and raw flash captures used only as build toolchains or post-build verification references by `ad5m-decomp`.
- Never referenced as a build dependency by `reforge` OS.

---

## Migration Principles (When Implemented Later)

1. Preserve Git history for moved directories (`git filter-repo` or subtree split) when extracting `ad5m-decomp` from `reforge`.
2. Leave clear cross-links in each repository's top-level `README.md`.
3. Pin cross-repo references (e.g., `ad5m-decomp` → `ff5adm-fw-archive` manifest commits) by immutable Git commit SHA.
4. Keep `reforge` completely free of proprietary binaries and historical-toolchain bloat.
