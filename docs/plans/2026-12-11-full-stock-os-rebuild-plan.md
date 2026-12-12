# Full Stock AD5M OS Image Source-Rebuild Plan

**Date:** 2026-12-11  
**Scope:** End-to-end engineering plan to rebuild the entire FlashForge Adventurer 5M / 5M Pro eMMC OS image (`7,818,182,656` B / `15,269,888` sectors) from source inside `reforge`, **excluding only FlashForge's proprietary `firmwareExe` binary** (and explicitly accounting for every other proprietary or vendor-only binary/asset so nothing is hidden).

**Evidence base:**
- Direct inspection of stock OTA archives in `ff5adm-fw-archive/blobs/stock/` (specifically `Adventurer5M-5.2.0.tgz`, `Adventurer5MPro-5.2.0.tgz`, plus historical transitions `2.3.1`, `3.1.3`, `3.2.5`).
- Verified bring-up artifacts and gap ledger: [`docs/board-notes/byte-identical-bringup-gaps.md`](../board-notes/byte-identical-bringup-gaps.md), [`docs/board-notes/stock-boot-artifacts.json`](../board-notes/stock-boot-artifacts.json), [`docs/board-notes/partition-map.md`](../board-notes/partition-map.md).
- Stock rootfs & upgrade provenance: [`docs/board-notes/stock-rootfs-provenance.md`](../board-notes/stock-rootfs-provenance.md), [`docs/board-notes/fw-upgrade-mechanisms.md`](../board-notes/fw-upgrade-mechanisms.md), [`docs/research/2026-06-04-klipper-v0.11-fork-deltas.md`](../research/2026-06-04-klipper-v0.11-fork-deltas.md), [`docs/reverse-engineering/stock-ui/firmwareexe-filesystem-and-system.md`](../reverse-engineering/stock-ui/firmwareexe-filesystem-and-system.md).

---

## 1. Executive Summary & Target Architecture

Everything below the rootfs (`p6`) is already **99%+ source-rebuilt and verified** in `reforge`: `boot0`, 2023 primary & 2025 backup U-Boot, all 4 DTBs, OP-TEE (0-byte delta, 99.2% `.ARM.exidx` match in Wave 6), TOC1 packer, 36-MiB `reserved-gpt.bin`, `boot-resource.part` (FAT16), `env` / `env-redund`, BSP Linux 5.4.61 `uImage` + `8821cu.ko`, and `dsp0.part` (HiFi4 FreeRTOS).

What remains to assemble a complete, bootable, source-built stock AD5M OS image from LBA `0` to LBA `15,269,887` is:
1. **Closing the last OP-TEE carrier delta** (G02 — already in progress separately).
2. **Rebuilding `p6` (`rootfs`, 1,280 MiB ext4)** from source using a pinned Buildroot configuration + `/opt/` stack.
3. **Handling the 6 small non-`firmwareExe` proprietary userspace helpers** (clean-room open-source replacements for `ffstartup-arm`, `NationsCommand`, `IAPCommand`, `play`, `serial-test`; omitting or stubbing `libnim*.so` cloud SDK).
4. **Populating `p7` (`UDISK`, 6,069 MiB ext4)** with the factory `/data/` directory skeleton and assembling the **whole-disk image + backup GPT** via a single deterministic pipeline (`tools/build/build-stock-disk-image.py`).

### Critical Architectural Choice: Two Rootfs Build Profiles

Direct ELF inspection of the stock 5.2.0 OTA binaries revealed a **two-toolchain soft-float (`arm-linux-gnueabi`) ABI** on stock:
- **Tina SDK / Buildroot base** (`/bin`, `/sbin`, `/usr`, `/lib`, kernel, `8821cu.ko`, `iwlist`): `arm-linux-gnueabi` (`/lib/ld-linux.so.3`), **Linaro GCC 5.3-2016.05** (`5.3.1 20160412`, already vendored in `vendor/toolchains/gcc-linaro-5.3.1-2016.05-x86_64_arm-linux-gnueabi`).
- **FlashForge `/opt/` product layer** (`firmwareExe`, `mencoder`, `play`, `ntpclient`, `serial-test`, `zip`, `NationsCommand`, `IAPCommand`, `libnim*.so`, Qt 4.8.6, tslib 1.12, FFmpeg 4.0.2, x264, Boost 1.58.0, OpenSSL 1.0.2d, curl 7.55.1, Python 3.7.11, libffi 3.4.4): `arm-linux-gnueabi` (`/lib/ld-linux.so.3`, `for GNU/Linux 2.6.31`), **Linaro GCC 4.9-2017.01** (`4.9.4`).
- **ReForge's existing `br-external/configs/reforge_defconfig`**: `arm-linux-gnueabihf` (hard-float VFPv4 + Thumb-2 + GCC 15.2 + glibc + Linux 5.4.61 headers).

Because `firmwareExe` is dynamically linked against `/lib/ld-linux.so.3` (soft-float) and 29 specific legacy SONAMEs (see §2.2), this plan defines **two explicit profiles** sharing the exact same boot chain, kernel, DSP, and whole-disk packer:

| Profile | ABI / Toolchain | Purpose | Can run dropped-in stock `firmwareExe`? |
|---|---|---|---|
| **Profile A: Stock-ABI Parity Rootfs** | `arm-linux-gnueabi` (`/lib/ld-linux.so.3`), Buildroot + Linaro GCC 5.3.1 (base) & GCC 4.9.4 (legacy `/opt/` libs) | 1:1 behavioral & ABI reconstruction of the stock OS excluding `firmwareExe` | **Yes** (if user supplies `firmwareExe` + `libnim*.so` or `libnim` stubs) |
| **Profile B: Modern Open-Source Stock-Layout OS** *(recommended default)* | `arm-linux-gnueabihf`, Buildroot 2026.02 (`reforge_defconfig`, GCC 15.2, glibc, 5.4.61 headers) | 100% source-built, modern, secure full-disk OS on the stock boot chain + GPT layout (Klipper + Moonraker + Mainsail + GuppyScreen + ustreamer + stock USB recovery hook) | No (replaces `firmwareExe` + Qt 4.8 + Python 3.7 with GuppyScreen/Mainsail + Python 3.14) |

Both profiles use the exact same Phases 0, 1, 5, and 6 below; only Phases 2–4 differ in package selection and ABI.

---

## 2. Complete Stock AD5M OS Component Audit & Classification

### 2.1 Bucket 1 — Already Source-Built & Verified in `reforge`

| Component | Partition / Offset | Stock Size | Status in `reforge` | Build Script / Provenance |
|---|---|---:|---|---|
| `boot0.bin` (primary & backup) | Raw LBA `16` (`0x2000`) & `256` (`0x20000`) | 49,152 B | **100% byte-identical** (`f9397c28...` with `BOOT0_COMMIT_LABEL=5224261`; default archive-only `dcc60dce...`) | `tools/build/build-stock-boot0.sh`, `tools/build/pack-stock-boot0.py` |
| U-Boot 2023 primary | Inside primary TOC1 @ LBA `24576` | 966,656 B | **100% byte-identical** (`31aaa8a0...`) | `tools/build/build-stock-uboot.sh` |
| U-Boot 2025 backup | Inside backup TOC1 @ LBA `32800` | 966,656 B | **100% byte-identical** (`b3194065...`) | `tools/build/build-stock-uboot.sh` |
| All 4 DTBs (`kernel`, `toc`, `toc-backup`, `u-boot-control`) | p1 `sunxi.dtb`, TOC1s, U-Boot embedded | 55,093 / 59,392 / 17,784 B | **100% byte-identical** | `br-external/board/reforge/stock/*.dts` |
| OP-TEE (`optee.bin`) + SRAM standby | Inside primary & backup TOC1s | 300,248 B (8,400 B standby / 16 KiB wrapper) | **Standby & 16 KiB wrapper 100% byte-identical**; main carrier **0-byte delta, 1,219/1,229 (99.2%) `.ARM.exidx` matched** (G02 in progress) | `tools/build/build-stock-optee.sh`, `tools/build/build-stock-optee-standby.sh` |
| `sunxi-package` TOC1 packer | Raw LBA `24576` (`0xc00000`) & `32800` (`0x1004000`) | 1,343,488 B each | **100% byte-identical** (`9345c28b...`, `8f6d7336...`) once source OP-TEE plugs in | `tools/build/pack-stock-toc1.py` |
| 36-MiB `reserved-gpt.bin` | Raw LBA `0..73727` | 37,748,736 B | **100% byte-identical** (`e5ac1cab...`) incl. MBR, GPT, `sdmmc_arg`, 20-MiB mirror | `tools/build/build-stock-reserved-gpt.py` |
| `boot-resource.part` (FAT16) | p1 (`LBA 73728..142603`) | 35,264,512 B | **0 diffs across BPB, FAT1/2, all active dir entries & all 26 payloads** (G06) | `tools/build/build-stock-boot-resource.py` |
| `env` & `env-redund` | p2 (`142604..144651`) & p3 (`144652..146699`) | 1,048,576 B each | **100% byte-identical** (`6c8985dc...`, CRC `0xe1e6741d`) | `tools/build/build-stock-board-data.py` + `br-external/board/reforge/stock/environment.txt` |
| BSP Linux 5.4.61 `uImage` / `zImage` / `Image` | p1 `/uImage` | 5,195,072 B | **100% byte-identical** (with authorized 20-B build-ID patch; G08 accepted) | `tools/build/build-bsp-kernel-stock.sh` |
| `8821cu.ko` (Realtek RTL8821CU Wi-Fi) | p6 `/lib/modules/8821cu.ko` (and `/lib/modules/5.4.61/`) | 2,441,368 B | **100% byte-identical** (`7c0a0367...`, natural build-ID) | `tools/build/build-bsp-kernel-stock.sh` |
| `dsp0.elf` & `dsp0.part` (HiFi4 FreeRTOS) | p5 (`LBA 217100..219147`) | 261,240 B / 1,048,576 B | **100% byte-identical** (`61ed4f19...` / `3ce7c4ff...`) | `lab/dsp-rebrew/` |
| Klipper host v0.11.0 + AD5M patches | p6 `/opt/klipper/` | ~50 MB (stock) | **Already packaged in Buildroot** (`br-external/package/klipper/`, pinned `v0.11.0` `e02b7256...` + 6 patches; see `2026-06-04-klipper-v0.11-fork-deltas.md`) | `br-external/package/klipper/klipper.mk` |
| Optional Klipper 13 MCU + host | Optional replacement for G10 | 12 files | **Source-built & reproducible** (intentional v13 upgrade, not factory v0.11 blob) | `br-external/package/klipper13/` |

---

### 2.2 Bucket 2 — Open-Source Upstream Components in Stock Rootfs (Rebuildable from Source)

Every open-source package observed in the stock eMMC rootfs (`stock-rootfs-provenance.md`) and OTA archives (`5.2.0`, `3.2.5`, `3.1.3`, `2.3.1`), with pinned versions and build origins:

#### A. Tina SDK / Buildroot Base System (`/bin`, `/sbin`, `/lib`, `/usr`, `/etc`)
Built in stock with **Linaro GCC 5.3-2016.05 (`arm-linux-gnueabi`)** against Tina-Auto Linux 5.4.61 headers:

| Component | Stock Path(s) | Exact Version / Upstream Source | Needed for Stock Parity? | Profile A / B Action |
|---|---|---|---|---|
| **glibc** | `/lib/ld-linux.so.3`, `/lib/libc.so.6`, `libm`, `libpthread`, `librt`, `libdl`, `libstdc++`, `libgcc_s` | Linaro 5.3 sysroot glibc (2.21/2.23 era; `GNU/Linux 2.6.31–3.2.0`) | **Yes (core)** | Profile A: external toolchain sysroot (Linaro 5.3.1) or Buildroot glibc with `BR2_arm` softfp; Profile B: Buildroot 2026.02 glibc (`gnueabihf`, 5.4.61 headers) |
| **BusyBox** | `/bin/busybox`, `/init`, `/linuxrc`, `/bin/*`, `/sbin/*` | Buildroot BusyBox (1.29–1.33 era; `init`, `ash`, `mount`, `fsck`, `tar`, `md5sum`, `ifconfig`, `udhcpc`, `udhcpd`, `getty`, `reboot`, `insmod`) | **Yes (core)** | Buildroot `BR2_PACKAGE_BUSYBOX` with `inittab` + applets matching `auto_run.sh` / `rcS` |
| **eudev / udev** | `/etc/init.d/S10udev`, `/etc/udev/rules.d/` | Buildroot `eudev` | **Yes** (USB `/dev/sda*`, `/dev/video0`, `/dev/input/event0`) | `BR2_PACKAGE_EUDEV=y` |
| **D-Bus** | `/etc/init.d/S30dbus`, `/etc/dbus-1/` | Buildroot `dbus` | Optional (Tina default) | Include in Profile A; omit in Profile B |
| **tinyalsa (`tinymix`)** | `/usr/bin/tinymix` (called by `rcS` for ADC3/HpSpeaker/Headphone routing) | Upstream `tinyalsa` (`BR2_PACKAGE_TINYALSA`) | **Yes** (audio routing in `rcS`) | `BR2_PACKAGE_TINYALSA=y` |
| **wpa_supplicant + wpa_cli** | `/usr/sbin/wpa_supplicant`, `/usr/sbin/wpa_cli`, `/etc/wpa_supplicant.conf` | Upstream `w1.fi/hostap` (`BR2_PACKAGE_WPA_SUPPLICANT`) | **Yes** (Wi-Fi client) | `BR2_PACKAGE_WPA_SUPPLICANT=y` (already in `reforge_defconfig`) |
| **hostapd** | `/opt/PROGRAM/software/<ver>/network/hostapd` | **hostapd v2.7** (`w1.fi/hostap`, `hostap_2_7`), links `libnl-3.so.200`, `libnl-genl-3.so.200`, `libnl-route-3.so.200`, `libssl.so.1.1`, `libcrypto.so.1.1` | **Yes** (Wi-Fi AP mode) | `BR2_PACKAGE_HOSTAPD=y` (+ `libnl`, `openssl` 1.1/3.x) |
| **wireless-tools (`iwlist`)** | `/sbin/iwlist` (installed by `software/run.sh`) | Upstream `wireless-tools` v29/30 (`BR2_PACKAGE_WIRELESS_TOOLS`), built with Linaro GCC 5.3.1 | **Yes** (Wi-Fi scan) | `BR2_PACKAGE_WIRELESS_TOOLS=y` |
| **e2fsprogs (`fsck.ext4`, `e2fsck`)** | `/sbin/fsck`, `/sbin/e2fsck` (called by `auto_run.sh` on `mmcblk0p7`) | Upstream `e2fsprogs` (`BR2_PACKAGE_E2FSPROGS`) | **Yes** (p7 mount check) | `BR2_PACKAGE_E2FSPROGS=y` |
| **u-boot-tools (`fw_printenv`/`fw_setenv`)** | `/usr/sbin/fw_printenv`, `/etc/fw_env.config` | Upstream `u-boot-tools` (`BR2_PACKAGE_UBOOT_TOOLS`) | **Yes** (U-Boot env access) | `BR2_PACKAGE_UBOOT_TOOLS=y` |
| **Info-ZIP (`zip`)** | `/bin/zip` (165,861 B, installed by `software/run.sh`) | **Info-ZIP Zip 3.0** (`Copyright (c) 1990-2008 Info-ZIP`), built with Linaro GCC 4.9.4 | **Yes** (log export) | `BR2_PACKAGE_INFOZIP=y` |
| **OpenSSL 1.1** | `/usr/lib/libssl.so.1.1`, `/usr/lib/libcrypto.so.1.1` (`rcS` symlinks `.so.1.0.0` → `.so.1.1`) | OpenSSL 1.1.x (`BR2_PACKAGE_LIBOPENSSL`) | **Yes** (`hostapd`, system TLS) | `BR2_PACKAGE_LIBOPENSSL=y` |
| **adbd (Tina USB ADB)** | `/etc/adb_conf.sh` (launched by `rcS`) | Allwinner Tina `android-tools` `adbd` | Optional (no external USB0) | Omit in Profile B; optional in Profile A |
| **Tina unused bloat** | PostgreSQL (`S50postgresql`), BlueZ, GStreamer, `can-utils`, `csslint`, `dnsmasq` (`S80dnsmasq`), `telnetd` (`S50telnet`), `alsamixer`, `/THIS_IS_NOT_YOUR_ROOT_FILESYSTEM` | Buildroot upstream packages left enabled by Tina's `BR2_PACKAGE_ALL` | **No** (unused by printer) | **Drop in both profiles** (saves ~400+ MB on p6 and closes `S50telnet` attack surface) |

#### B. FlashForge `/opt/` Open-Source Application & Library Stack
In stock, these were cross-compiled with **Linaro GCC 4.9-2017.01 (`arm-linux-gnueabi`)** and installed under `/opt/` (paths confirmed from `library-2.5.0/env.cfg` and `firmwareExe` `DT_NEEDED`):

| Component | Stock Path | Exact Version / SONAMEs | Upstream Source | Profile A (Stock-ABI) | Profile B (Modern ReForge) |
|---|---|---|---|---|---|
| **Klipper host (`klippy`)** | `/opt/klipper/` | `v0.11.0` (`e02b7256...`) + 6 FF deltas (see `2026-06-04-klipper-v0.11-fork-deltas.md`) + `c_helper.so` | `github.com/Klipper3d/klipper` (`v0.11.0`) | Build from `br-external/package/klipper` (+ `.gx` & `tmc.py` parity patches if desired) | Already built in `br-external/package/klipper` |
| **Python + stdlib + Klipper deps** | `/opt/Python-3.7.11/` | **Python 3.7.11** + `cffi`, `pyserial`, `greenlet`, `jinja2`, `markupsafe`, `numpy` | `python.org` (`v3.7.11`) + PyPI | Build Python 3.7.11 + Klipper wheels into `/opt/Python-3.7.11` (or system Python) | System **Python 3.14** (already in `reforge_defconfig`) |
| **OpenSSL 1.0.2d** | `/opt/openssl-1.0.2d/` | **OpenSSL 1.0.2d** (`libssl.so.1.0.0`, `libcrypto.so.1.0.0`, `openssl` CLI used by `create-rsa.sh`) | `openssl.org` (`OpenSSL_1_0_2d`) | Build for `firmwareExe`/Python 3.7 ABI parity | **Drop** (use system OpenSSL 3.5.9) |
| **libffi** | `/opt/libffi-3.4.4/` | **libffi 3.4.4** (`libffi.so.8`) | `github.com/libffi/libffi` (`v3.4.4`) | Buildroot `libffi` 3.4.4 | System `libffi` (Buildroot) |
| **ntpclient** | `/opt/ntpclient` (18,268 B) | **Larry Doolittle's `ntpclient` v2015_PRE** (`troglobit.com/ntpclient.shtml`, GPLv2) | `github.com/troglobit/ntpclient` | Build from upstream source (1 C file + `librt`) | BusyBox `ntpd` or upstream `ntpclient` |
| **mjpg-streamer** | `/opt/mjpg-streamer/` | `jacksonliam/mjpg-streamer` (UVC MJPEG HTTP streamer) | `github.com/jacksonliam/mjpg-streamer` | Build from upstream source | **`ustreamer`** (already in `reforge_defconfig`) |
| **Qt 4.8.6 Embedded (QWS)** | `/opt/qt-4.8.6/` | **Qt 4.8.6** (`libQtCore.so.4`, `libQtGui.so.4`, `libQtNetwork.so.4`, LinuxFB + tslib plugins) | `download.qt.io/archive/qt/4.8/4.8.6/` | Build only if Profile A targets drop-in `firmwareExe` | **Drop** (replaced by **GuppyScreen** / LVGL) |
| **tslib** | `/opt/tslib-1.12/` | **tslib 1.12** (`libts.so.0`, `ts_calibrate`, input plugins) | `github.com/libts/tslib` (`1.12`) | Buildroot `BR2_PACKAGE_TSLIB` (or pin 1.12) | **Drop** (`libevdev` in GuppyScreen) |
| **FFmpeg** | `/opt/ffmpeg-4.0.2/` | **FFmpeg 4.0.2** (`libavutil.so.56`, `libavformat.so.58`, `libavcodec.so.58`, `libavdevice.so.58`, `libavfilter.so.7`, `libpostproc.so.55`, `libswresample.so.3`, `libswscale.so.5`) | `ffmpeg.org` (`n4.0.2`) | Build with `--enable-shared --enable-gpl --enable-libx264` | **Drop** (or Buildroot `ffmpeg` if timelapse needed) |
| **x264** | `/opt/x264/` | **x264** API 148 (`libx264.so.148`, ~2015–2017 snapshot) | `code.videolan.org/videolan/x264` (`stable` @ API 148) | Build for `FFmpeg 4.0.2` / `firmwareExe` SONAME | **Drop** |
| **MEncoder (MPlayer)** | `/opt/mencoder` (20,487,189 B static) | **MEncoder 1.2.1** (`MEncoder 1.2.1-4.9.4`, statically linked) | `mplayerhq.hu/MPlayer/releases/MPlayer-1.2.1.tar.xz` | Build from upstream `MPlayer-1.2.1` (`--disable-mplayer --enable-mencoder`) | **Drop** (legacy timelapse encoder superseded by FFmpeg) |
| **cURL** | `/opt/cloud/curl-7.55.1-https/` | **curl 7.55.1** (`libcurl.so.4`, linked to OpenSSL 1.0.2d) | `curl.se` (`curl-7_55_1`) | Build for `firmwareExe` ABI parity | System `libcurl` (if needed) |
| **Boost** | `/opt/cloud/boost/` | **Boost 1.58.0** (`libboost_random.so.1.58.0`, `libboost_system.so.1.58.0`, `libboost_date_time.so.1.58.0`, plus regex) | `boost.org` (`boost_1_58_0`) | Build for `firmwareExe` ABI parity | **Drop** |
| **JsonCpp** | `/opt/cloud/jsoncpp/` | `open-source-parsers/jsoncpp` | `github.com/open-source-parsers/jsoncpp` | Build for `firmwareExe` ABI parity | **Drop** |
| **socket.io-client-cpp** | `/opt/cloud/socketio/` | `libssioclient_arm.so.1` (`socketio/socket.io-client-cpp`) | `github.com/socketio/socket.io-client-cpp` | Build for `firmwareExe` ABI parity | **Drop** |
| **CA Certificates** | `/opt/cacert.pem` | Mozilla CA bundle (cURL `cacert.pem`) | `curl.se/ca/cacert.pem` / `ca-certificates` | Buildroot `BR2_PACKAGE_CA_CERTIFICATES=y` | `BR2_PACKAGE_CA_CERTIFICATES=y` |
| **Web UI JS/CSS libs** | `/opt/PROGRAM/software/<ver>/client/` | `jquery-3.2.1.js`, `jquery.cookie.js`, `w3.css` | Upstream jQuery / W3.CSS | Only used by `firmwareExe` HTTP server | Replaced by **Mainsail** (`br-external/package/mainsail`) |

*(Note on Moonraker: Stock AD5M firmware does **not** ship Moonraker; `firmwareExe` talks directly to Klippy's Unix socket `/tmp/uds`. In Profile B, `br-external/package/moonraker` + `mainsail` + `guppyscreen` provide the complete open-source replacement for `firmwareExe`.)*

#### C. Stock Init Scripts & Configuration Files (Plain-Text, Version-Controllable in Overlay)
All verified directly from the 5.2.0 and 3.2.5 OTAs and `reference/ad5m-factory-config/`:
- `/etc/inittab` (vanilla Buildroot BusyBox `inittab`, `ttyS3::respawn:/sbin/getty -L ttyS3 115200 vt100`, `::sysinit:/etc/preinit`, `::sysinit:/etc/init.d/rcS`)
- `/etc/init.d/rcS` (MAC assignment from `/etc/MAC`, `S??*` loop, `/etc/adb_conf.sh`, `tinymix` 3 switches, `libcrypto/libssl 1.0.0 -> 1.1` symlinks, `/opt/auto_run.sh &`)
- `/etc/init.d/rcK`, `/etc/hostname` (`kunos`), `/etc/issue`, `/etc/os-release`, `/etc/passwd`, `/etc/group`, `/etc/shadow` (replace stock hardcoded root hash with clean/configurable password), `/etc/fstab`, `/etc/fw_env.config`
- `/etc/udhcpd.conf`, `/etc/rtl_hostapd_2G.conf`, `/etc/wpa_supplicant.conf`, `/etc/MAC` (per-unit provisioning placeholder), `/bin/wifi_reconnect` (6-line `wpa_cli` hook)
- `/opt/auto_run.sh` (p7 `fsck`/`mount`, `insmod /lib/modules/8821cu.ko`, USB `/dev/sda*` scan for `Adventurer5M*.tgz` & bare `flashforge_init.sh`, `/opt/klipper/usb_map.sh`, MCU `Update` flag trigger, launcher invocation)
- `/opt/klipper/start.sh`, `/opt/klipper/usb_map.sh`, `/opt/config/printer.cfg`, `/opt/config/printer.base.cfg`, `/opt/config/Adventurer5M.json` (model-specific defaults for 5M vs 5M Pro)
- `/bin/create-rsa.sh`, `/opt/freecach.sh`, `/opt/PROGRAM/ffstartup.cfg`, `/opt/PROGRAM/library/<ver>/env.cfg`, `/opt/PROGRAM/{control,kernel,library,software}/<ver>/run.sh`

---

### 2.3 Bucket 3 — Proprietary / Vendor-Only Components (Exhaustive Disclosure)

Nothing is hidden: every closed-source binary or proprietary vendor asset found across all 29 stock OTA archives and the eMMC dumps is listed below, explicitly separated from `firmwareExe`:

#### 1. Explicitly Excluded by Scope
| Artifact | Stock Path | Size | Toolchain / ABI | Notes |
|---|---|---:|---|---|
| **`firmwareExe`** | `/opt/PROGRAM/software/<ver>/firmwareExe` (and `/data/logFiles/firmwareExe`) | 9,946,238 B (5.2.0 Pro) | Linaro GCC 4.9.4, `arm-linux-gnueabi`, Qt 4.8.6 + Boost 1.58 + FFmpeg 4.0.2 + NIM | FlashForge's monolithic Qt touchscreen UI, LAN API, OrcaServer, cloud client, and OTA orchestrator. **Excluded by scope.** Replaced by GuppyScreen + Moonraker + Mainsail in Profile B. |

#### 2. Other Closed-Source Userspace Binaries (Non-`firmwareExe`)
| Artifact | Stock Path | Size | Toolchain / Symbols | Clean-Room Open-Source Replacement Plan |
|---|---|---:|---|---|
| **`ffstartup-arm`** | `/opt/PROGRAM/ffstartup-arm` | 2,781,568 B | Static **Go 1.10** ARM binary, unstripped (`core.*` version scanner, INI parser, env loader, child supervisor) | **Trivial clean-room replacement (~200 LOC Go or POSIX sh).** Reads `ffstartup.cfg`, resolves newest version dirs under `/opt/PROGRAM/{kernel,control,library,software}/`, loads `env.cfg`, and supervises the UI process with restart-on-crash. |
| **`NationsCommand`** | `/opt/PROGRAM/control/<ver>/NationsCommand` | 40,343 B | Linaro GCC 4.9.4 C++, unstripped (`ISPCommand::*`, `gpio_*`, `stm32crc`) | **Clean-room replacement (~400 LOC C/Python).** Standard Nationstech N32G45x USART ROM bootloader ISP flasher (`/dev/ttyS5`, 230400 baud, GPIO boot0/reset toggle, erase/write/CRC verify). Only needed when flashing stock/custom N32G455 mainboard MCU firmware. |
| **`IAPCommand`** | `/opt/PROGRAM/control/<ver>/IAPCommand` | 18,666 B | Linaro GCC 4.9.4 C, unstripped (26 functions: `readHexFile`, `crc16`, `fillPacket`, `stm32Sync`, `gpio_*`) | **Clean-room replacement (~250 LOC C/Python).** Intel-HEX serial IAP flasher for toolhead MCU on `/dev/ttyS1` talking to the retained 64-KiB Eboard IAP. |
| **`play`** | OTA root `./play` | 39,085 B | Linaro GCC 4.9.4 C++, unstripped (10 functions: `buzzerPlay::*`, `PlayerThreadHandler`) | **Trivial clean-room replacement (~80 LOC C).** Plays completion chime on the board buzzer/audio device at the end of `flashforge_init.sh`. |
| **`serial-test`** | `/opt/PROGRAM/software/<ver>/serial-test` | 26,347 B | Linaro GCC 4.9.4 C++, unstripped (15 functions: `Serial::*`, `interactive`, `repeat`) | **Trivial clean-room replacement (~100 LOC C) or omit.** Unused at runtime; factory UART loopback/smoke-test utility. |
| **`libnim.so` & `libnim_chatroom.so`** | `/opt/nim/lib/` (from `nim.tar`) | 5,658,009 B + 4,733,953 B | Linaro GCC 4.9.4, unstripped (`nim/include/*.h` headers are shipped right inside `nim.tar`) | **NetEase Yunxin IM closed-source cloud SDK.** Only linked by `firmwareExe`. **Omit entirely** when `firmwareExe` is excluded. *(If Profile A ever needs to load a dropped-in `firmwareExe` offline without cloud blobs, `nim/include/*.h` provides the exact C ABI to compile no-op stub `.so`s.)* |

#### 3. Closed-Source MCU Firmware Blobs (Tracked under G10)
| Artifact | Stock Path | Size | SHA-256 | Notes |
|---|---|---:|---|---|
| **`Mainboard-20230831.bin`** | `/opt/PROGRAM/control/2.2.3/` | 38,812 B | `8b5d42a7...` | Nationstech N32G455 Cortex-M4F Klipper v0.11 + proprietary UART/DMA/loadcell/TVOC code (G10). ReForge ships source-built Klipper 13 (`br-external/package/klipper13/`) as an open-source replacement; factory blobs are only needed if keeping stock MCU firmware unchanged. |
| **`Eboard-20231012.hex`** | `/opt/PROGRAM/control/2.2.3/` | 94,590 B | `c8621a42...` | Toolhead N32G455 application starting at `0x08010000` (retained 64-KiB IAP at `0x08000000` is never in any OTA; G10). |

#### 4. Static Artwork & Non-Code Vendor Data Assets
- **p1 `boot-resource` artwork/resources:** `bootlogo.bmp` & `fastbootlogo.bmp` (800×480×24 BMP, 1,152,054 B each), Tina SDK `bat/*.bmp` (15 files), `font24.sft` / `font32.sft`, `magic.bin` (512 B), `wavefile/{default.awf,default_5_8.awf,vcom.bin}` (vestigial e-ink resources), `lcd_compatible_index.txt` (16 B). Open-source replacement: generate clean 800×480×24 BMP splash images with Python/PIL and omit unused Tina `wavefile/`/`bat/` assets (or keep `lcd_compatible_index.txt` + `magic.bin` if U-Boot queries them).
- **OTA/rootfs raw framebuffer splashes:** `boot.img`, `start.img`, `end.img`, `mcu.img` (each 3,072,000 B = raw 800×480 BGRA32 double-buffer framebuffer dump). Trivially generated from PNG/SVG via Python/PIL.
- **Sample G-code & web assets:** `Cube-PLA-Test.gx`, `model/*.gcode` (3.2.5), `client/{Header,Home}.html`, `client/images/*.png`. All replaceable or droppable.

---

## 3. End-to-End Whole-Disk Image Assembly Pipeline

The AD5M onboard eMMC is **7,818,182,656 bytes** (`15,269,888` × 512-byte sectors). Every byte from LBA `0` to LBA `15,269,887` is accounted for in the declarative map below (matching `tools/build/build-stock-reserved-gpt.py` and `docs/board-notes/partition-map.md`):

```text
LBA Range                 Size (Bytes)     Part / Region          Producer Script / Tool
────────────────────────────────────────────────────────────────────────────────────────────────────
0 .. 73,727               37,748,736       reserved-gpt.bin       tools/build/build-stock-reserved-gpt.py
  ├─ LBA 0                512              Protective MBR           (declarative)
  ├─ LBA 1..33            16,896           Primary GPT + entries    (declarative, DISK_GUID ab6f3888-...)
  ├─ LBA 16..111          49,152           boot0 primary            tools/build/build-stock-boot0.sh
  ├─ LBA 256..351         49,152           boot0 backup             tools/build/build-stock-boot0.sh
  ├─ LBA 24504            512              sdmmc_arg (124 B)        (declarative checksum 0x399c)
  ├─ LBA 24576..27199     1,343,488        TOC1 primary             pack-stock-toc1.py (uboot23+optee+toc.dtb)
  ├─ LBA 32800..35423     1,343,488        TOC1 backup              pack-stock-toc1.py (uboot25+optee+toc-backup.dtb)
  └─ LBA 40960..40993     17,408           20-MiB MBR+GPT mirror    (SUNXI_MMC_LOGICAL_OFFSET)
73,728 .. 142,603         35,264,512       p1: boot-resource      tools/build/build-stock-boot-resource.py (FAT16)
                                           (uImage, sunxi.dtb, bootlogo.bmp, fastbootlogo.bmp, ...)
142,604 .. 144,651        1,048,576        p2: env                tools/build/build-stock-board-data.py
144,652 .. 146,699        1,048,576        p3: env-redund         tools/build/build-stock-board-data.py (same)
146,700 .. 217,099        36,044,800       p4: boot (inactive)    zero-filled OR mkbootimg(zImage+dtb+initrd)
217,100 .. 219,147        1,048,576        p5: dsp0               lab/dsp-rebrew/ -> dsp0.part
219,148 .. 2,840,587      1,342,177,280    p6: rootfs (ext4)      mke2fs -t ext4 -d <rootfs_stage> (1,280 MiB)
2,840,588 .. 15,269,854   6,363,784,704    p7: UDISK (ext4)       mke2fs -t ext4 -d <udisk_stage> (6,069 MiB)
15,269,855 .. 15,269,887  16,896           Backup GPT             new: build-stock-disk-image.py
  ├─ LBA 15,269,855..886  16,384           Backup GPT entries       (identical 128-entry array as LBA 2..33)
  └─ LBA 15,269,887       512              Backup GPT header        (current=15269887, backup=1, entries=15269855)
────────────────────────────────────────────────────────────────────────────────────────────────────
TOTAL: 15,269,888 sectors = 7,818,182,656 bytes (7,456 MiB)
```

### Critical Assembly Details
1. **No root / no loop devices required:** Every partition image is created rootlessly (`build-stock-boot-resource.py` for FAT16; `mke2fs -t ext4 -d <dir>` from `e2fsprogs >= 1.47` with `-E root_owner=0:0,hash_seed=<fixed-uuid>` and `E2FSPROGS_FAKE_TIME=<SOURCE_DATE_EPOCH>` for deterministic ext4 `p6` and `p7`).
2. **Sparse whole-disk output + compressed delivery:** `build-stock-disk-image.py` writes a sparse `7,818,182,656`-byte raw image (using `truncate` + `seek`/write of each partition at its exact `LBA * 512` byte offset) and emits a SHA-256 manifest + `zstd` / `gzip` compressed image for eMMC flashing (or a USB `.tgz` / `bmap` image).
3. **Backup GPT header parity:** `build-stock-reserved-gpt.py` already constructs the primary GPT header with Allwinner's `reserved1=1` quirk (`DISK_GUID = ab6f3888-569a-4926-9668-80941dcb40bc`, 7 partition GUIDs `a0085546-4166-744a-a353-fca9272b8e45..4b`, `PART_ATTR_SUNXI = 0x8000000000000000`). The disk assembler must emit the matching backup GPT entry array at LBA `15,269,855` and backup GPT header at LBA `15,269,887` with recomputed CRC32 so Linux `gpt=1` and `sgdisk -v` report zero warnings.
4. **p4 (`boot`) handling:** The validated U-Boot environment (`boot_uImage`) boots `uImage` + `sunxi.dtb` from FAT `p1`, not `p4`. Leaving `p4` zeroed works cleanly for `boot_uImage`; optionally, packing `zImage` + `sunxi.dtb` + a tiny BusyBox rescue initramfs via `mkbootimg` restores Android-boot fallback compatibility on `p4`.
5. **p6 (`rootfs`) ext4 options:** Must be compatible with Linux 5.4.61 ext4 driver — explicitly disable `metadata_csum_seed` / `orphan_file` if built on a newer host `e2fsprogs` (`-O ^metadata_csum_seed,^orphan_file` or `-O has_journal,ext_attr,resize_inode,dir_index,filetype,extent,64bit,flex_bg,sparse_super,large_file,huge_file,dir_nlink,extra_isize,metadata_csum`).
6. **p7 (`UDISK`) factory skeleton:** Pre-populate `/data/` with the directories expected by `auto_run.sh`, Klipper, and UI (`3mf/{model,temp,thum,usb,usb/thum}`, `camera/{jpeg,jpeg-video,video}`, `logFiles`, `queue`, `uploadThumbnail`) so first boot requires zero manual mkdirs.

---

## 4. Phased Implementation Plan

### Phase 0 — Close Final Boot-Chain Gap (G02) & Seal Boot Artifacts
- **Work:** Finish the remaining OP-TEE carrier delta (G02, currently 0-byte size delta & 99.2% `.ARM.exidx` match) so `pack-stock-toc1.py` consumes 100% source-built `optee.bin` with zero reference bytes.
- **Deliverable:** A single top-level wrapper `tools/build/build-stock-bootchain.sh` that runs `build-stock-boot0.sh`, `build-stock-uboot.sh` (primary + backup), `build-stock-optee.sh`, `pack-stock-toc1.py` (primary + backup), `build-stock-reserved-gpt.py`, `build-bsp-kernel-stock.sh`, `build-stock-board-data.py`, `build-stock-boot-resource.py`, and `lab/dsp-rebrew/` into `build/stock-os/bootchain/`.
- **Exit gate:** Two clean runs produce identical SHA-256s for every boot artifact (`reserved-gpt.bin`, `boot-resource.part`, `env.part`, `dsp0.part`, `uImage`, `sunxi.dtb`, `8821cu.ko`).

### Phase 1 — Clean-Room Open-Source Replacements for Non-`firmwareExe` Helpers
Implement small, self-contained, MIT/GPLv2 open-source replacements under `br-external/package/ad5m-tools/`:
1. **`ffstartup-compat`** (Go or C/POSIX sh, ~200 LOC): reads `/opt/PROGRAM/ffstartup.cfg` + `env.cfg`, resolves latest version dirs, supervises target UI process.
2. **`nations-isp`** (C/Python, ~400 LOC): clean-room replacement for `NationsCommand` (N32G455 USART ROM ISP on `/dev/ttyS5` + GPIO reset/boot0 sequencing).
3. **`eboard-iap`** (C/Python, ~250 LOC): clean-room replacement for `IAPCommand` (Intel-HEX framed serial flasher on `/dev/ttyS1` for the Eboard N32G455).
4. **`ad5m-chime`** (C, ~80 LOC): clean-room replacement for `play` (plays update-complete tone on buzzer/audio).
5. **Splash generator** (`tools/build/generate-stock-splashes.py`): renders open-source 800×480×24 BMP (`bootlogo.bmp`, `fastbootlogo.bmp`) and 800×480 BGRA32 (`boot.img`, `start.img`, `end.img`, `mcu.img`) assets from SVG/PNG sources.
- **Exit gate:** Unit/protocol tests pass on host (and QEMU ARM for compiled binaries); zero closed-source helper binaries remain in the rootfs tree.

### Phase 2 — Base Rootfs Defconfig & Stock-Compatible Overlay
Create a dedicated Buildroot defconfig for full-disk `p6` builds:
- **Profile B (recommended default):** `br-external/configs/reforge_full_disk_defconfig` — extends `reforge_defconfig` (GCC 15.2, glibc, Linux 5.4.61 headers, BusyBox, eudev, Klipper v0.11, Moonraker, Mainsail, GuppyScreen, ustreamer, wpa_supplicant, iwd, zram) with:
  - `BR2_PACKAGE_TINYALSA=y` (`tinymix` for `rcS` audio init)
  - `BR2_PACKAGE_E2FSPROGS=y` (`fsck.ext4` for p7 boot check)
  - `BR2_PACKAGE_UBOOT_TOOLS=y` (`fw_printenv`/`fw_setenv` + `/etc/fw_env.config`)
  - `BR2_PACKAGE_HOSTAPD=y`, `BR2_PACKAGE_WIRELESS_TOOLS=y`, `BR2_PACKAGE_INFOZIP=y`, `BR2_PACKAGE_CA_CERTIFICATES=y`
  - `BR2_PACKAGE_AD5M_TOOLS=y` (Phase 1 replacements)
  - Installs the byte-identical BSP `8821cu.ko` from Phase 0 into `/lib/modules/8821cu.ko` and `/lib/modules/5.4.61/8821cu.ko`.
  - Ships a clean `/etc/init.d/rcS` + `/opt/auto_run.sh` that preserves **both** stock USB recovery hooks (`Adventurer5M*.tgz` and bare `flashforge_init.sh`) and per-unit `/etc/MAC` provisioning, while removing Tina bloat (`postgresql`, `telnetd`, `dnsmasq`, `bluez`, `gstreamer`) and all FlashForge cloud endpoints.
- **Profile A (optional Stock-ABI Parity):** `br-external/configs/stock_abi_defconfig` — uses external toolchain `vendor/toolchains/gcc-linaro-5.3.1-2016.05-x86_64_arm-linux-gnueabi` (`BR2_ARM_EABI=y` soft-float `/lib/ld-linux.so.3`) plus legacy `/opt/` packages (Python 3.7.11, OpenSSL 1.0.2d, libffi 3.4.4, ntpclient 2015_PRE, mjpg-streamer, and optional Qt 4.8.6 / tslib 1.12 / FFmpeg 4.0.2 / x264-148 / Boost 1.58.0 / curl 7.55.1 / jsoncpp / socket.io-client-cpp + `libnim` no-op stubs) for strict drop-in `firmwareExe` compatibility.
- **Exit gate:** `rootfs.tar` builds cleanly from source; `readelf -d` verifies zero missing `DT_NEEDED` libraries across every ELF binary in `target/`.

### Phase 3 — Printer Config & MCU Path Integration
- Stage `/opt/config/{printer.cfg,printer.base.cfg}` from `reference/ad5m-factory-config/` (parameterized for `AD5M` vs `AD5MPro` model selection — enclosure/chamber fan & `Adventurer5M*.tgz` filename prefix).
- Wire `/opt/klipper/usb_map.sh` (symlink/udev rules for `/dev/ttyS5` mainboard and `/dev/ttyS1` eboard) and Klipper `c_helper.so` prebuilt for the target ABI.
- Keep MCU firmware selection explicit:
  - **Default (100% source-built):** ship `br-external/package/klipper13/` N32G455/STM32-compatible source builds or leave factory MCU flash untouched on first boot (no `Update` flag touched).
  - **Optional stock-MCU mode:** user supplies factory `Mainboard-20230831.bin` / `Eboard-20231012.hex` out-of-band if downgrading a unit.

### Phase 4 — Deterministic Ext4 Partition Builders (`p6` & `p7`)
Add `tools/build/build-stock-ext4-parts.py`:
- Builds `rootfs.ext4` (`1,342,177,280` B = `2,621,440` sectors) via `mke2fs -t ext4 -d <staged_rootfs>` with Linux-5.4-safe feature flags, fixed UUID, `root_owner=0:0`, and `E2FSPROGS_FAKE_TIME`.
- Builds `udisk.ext4` (`6,363,784,704` B = `12,429,267` sectors) via `mke2fs -t ext4 -d <staged_udisk>` with the factory `/data/` directory skeleton.
- Runs `e2fsck -fn` on both images and verifies zero filesystem errors and expected free-space margins (`p6` usage < 300 MiB vs 1,280 MiB capacity in Profile B; < 700 MiB in Profile A).

### Phase 5 — Whole-Disk Assembler (`tools/build/build-stock-disk-image.py`)
Implement a single declarative Python script (extending `build-stock-reserved-gpt.py`'s geometry constants) that:
1. Validates exact byte sizes of all 8 inputs (`reserved-gpt.bin`, `boot-resource.part`, `env.part`, `env-redund.part`, optional `boot.part`, `dsp0.part`, `rootfs.ext4`, `udisk.ext4`).
2. Writes each region at its exact GPT LBA offset into a sparse `7,818,182,656`-byte output image.
3. Generates and appends the **33-sector backup GPT** at LBA `15,269,855..15,269,887` (mirroring the 128-entry partition array + valid backup GPT header with recomputed CRC32).
4. Runs automated structural verification:
   - `sgdisk -v <disk.img>` (zero primary/backup GPT errors)
   - `sfdisk -d <disk.img>` matches `partition-map.md` exact LBA start/size/UUIDs
   - `fsck.vfat -n` on carved `p1` and `e2fsck -fn` on carved `p6`/`p7`
   - Verifies `boot0` additive checksum (`0x778af875`), TOC1 additive checksums, and `env` CRC32 (`0xe1e6741d`).

### Phase 6 — Emulated & Hardware Verification (Closing G12)
1. **QEMU ARM integration test:** Boot the rebuilt `rootfs.ext4` + `udisk.ext4` under `qemu-system-arm -M virt -m 128 -smp 2` (using `reforge`'s existing virt kernel test harness) and assert:
   - BusyBox PID 1 → `rcS` → `auto_run.sh` completes cleanly
   - `/data` mounts rw, Klippy starts, Moonraker `:7125` + Mainsail `:80` respond (Profile B), or `ffstartup-compat` + Klippy start (Profile A)
   - USB recovery hook detects a mock `flashforge_init.sh` on a virtual FAT drive
   - Peak RSS fits safely within the AD5M's 128 MiB DRAM budget (with zram enabled).
2. **Dual-build reproducibility check:** Run two clean builds in separate directories and assert `cmp -s` / identical SHA-256 across the entire `7,818,182,656`-byte disk image (or per-partition hashes).
3. **Physical eMMC bring-up (G12):** Flash the assembled image onto a **spare/backed-up eMMC** via eMMC reader (RUNBOOK Path B — never overwrite the only factory eMMC without a verified `golden.img.gz` backup!), boot on AD5M hardware, and verify:
   - BROM → `boot0` → OP-TEE → U-Boot → `p1` `uImage` + `sunxi.dtb` → `p6` rootfs → `p7` `/data`
   - `8821cu.ko` loads and associates on Wi-Fi; `eth0` brings up MAC from `/etc/MAC`
   - Goodix touch + LCD framebuffer + backlight (`dispdbg`) + buzzer chime work
   - Klippy connects to `/dev/ttyS5` (mainboard) and `/dev/ttyS1` (eboard) and homes cleanly
   - USB recovery `.tgz` reflashes cleanly (verifying brick-safety Path A).

---

## 5. Summary of Remaining Non-Open-Source Gaps (Honest Ledger)

Even after executing Phases 0–6 completely, the following boundaries remain explicit and honest:
1. **`firmwareExe` (9.95 MB):** Excluded by design; replaced by GuppyScreen + Moonraker + Mainsail (Profile B) or supplied externally by the user (Profile A).
2. **`libnim.so` / `libnim_chatroom.so` (10.39 MB):** Closed-source NetEase cloud SDK; omitted entirely (or stubbed in Profile A).
3. **Factory N32G455 MCU blobs (G10):** `Mainboard-20230831.bin` and `Eboard-20231012.hex` + retained 64-KiB Eboard IAP remain closed-source; open-source replacement is ReForge's source-built Klipper 13 MCU firmware (`br-external/package/klipper13/`).
4. **Historical toolchain bootstrap (G09):** Linaro GCC 5.3.1 (and 4.9.4 for Profile A) + Cadence XCC 14.04 (`dsp0` target archives) are pinned prebuilt compilers rather than stage-0 source-bootstrapped compilers.
5. **Physical hardware validation (G12):** Required on an AD5M unit via eMMC reader before declaring production readiness.
