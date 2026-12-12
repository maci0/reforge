# Allwinner sun8iw20p1 (T113) OP-TEE `sunxi_utils.ta`, `ldelf` weak-sym helper, and Core/MMU/Config Deltas

Clean source-only reconstructions for G02 OP-TEE (`optee.bin`, stock 300,248 B, SHA-256 `7ccd7a54ae2142f68d6bac60e3e2b36ccbfa2ec677aa6ce84342cc6f1b821c99`), compiled and verified with pinned Linaro GCC 5.3.1 (`arm-linux-gnueabi-`) under full OP-TEE `WARNS=3 -Werror`.

## Files in `vendor/optee/vendor-ta-core/`

1. **`sunxi_utils.c`** — Allwinner `sunxi_utils.ta` pseudo-TA (`core/pta/sunxi_utils.c`, UUID `475f147a-69c5-11ea-10b8-005056977883`, `PTA_DEFAULT_FLAGS`):
   - `efuse_burn` (`0x41b16fa8`): **188/188 B EXACT**
   - `sunxi_rpmb_key_burn` (`0x41b17064`): **36/36 B EXACT** (Rebrew `STATUS → RELOC`)
   - `secure_object_down` (`0x41b17088`): **384/384 B near-exact** (exact size, frame, control flow, EMSG lines 93/130/137; register rotation only)
   - `invoke_command` (`0x41b17208`): **100/100 B EXACT** (Rebrew `STATUS → RELOC`)
   - `mobj_get_va` (`0x41b2dc3c`): **16/16 B EXACT** (out-of-line static inline from `mobj.h`)
   - Calls `sunxi_efuse_write`, `tee_otp_get_hw_unique_key`, `sunxi_aes_decrypt_with_hardware_key`, `sunxi_keybox_store`, `sunxi_keybox_read` (provided by `vendor/optee/vendor-ce-sid/`).

2. **`0022-ldelf-weak-sym-helper.patch`** — `ldelf/ta_elf_rel.c`:
   - Adds `__sunxi_resolve_weak_sym`, `sunxi_resolve_weak_sym_helper`, and `STB_WEAK` fallback in `ta_elf_resolve_sym` matching exact stock assert/`err` line numbers (44, 71, 82, 105, 132, 144, 195, 208).
   - **7/7 functions (1,808/1,808 B) 100% EXACT** against stock `ldelf_data` (`0x34000..0x39000`).

3. **`0023-system-pta-secstor-workaround.patch`** — `core/pta/system.c`:
   - Adds the `"Secure Storage TA"` `TEE_ERROR_GENERIC` workaround in `system_open_ta_binary` (`"seems Secure Storage TA not recognized by optee client, go on"`).
   - `invoke_command` (`0x41b16778`): **2,096/2,096 B 100% EXACT**.

4. **`0024-trace-level-and-config.patch`** — `core/arch/arm/plat-sun8iw20p1/conf.mk` + `lib/libutils/ext/include/trace.h`:
   - Sets `CFG_TEE_CORE_LOG_LEVEL := 1` (matching stock `trace_level = 1` in both core `.data` @ `0x49004` and `ldelf` `.data`, eliminating `dhex_dump` / `"Hex dump error"` from both core and `ldelf`, and eliminating `TRACE_SYSCALLS` / `"syscall #%zu (%s)"` + 4-byte `tee_svc_syscall_table` entries).
   - Unconditionally enables `IMSG`/`DMSG`/`FMSG` in `trace.h` so runtime `trace_set_level()` works while keeping compile-time `TRACE_LEVEL == 1` (matching stock where all `IMSG`/`DMSG`/`FMSG` strings are present in `.rodata`).

5. **`0025-mmu-drm-mobj-phys-map-order.patch`** — `core/arch/arm/include/mm/core_mmu.h`, `plat-sun8iw20p1/main.c`, `core/arch/arm/mm/{core_mmu.c,core_mmu_v7.c,tee_mmu.c,mobj.c}`:
   - Reverses the 16 `register_phys_mem*` declarations in `main.c` so GCC 5.3.1 emits `phys_mem_map` in exact stock order (`SRAM_BASE` → `0x03040000 + 0x800`).
   - Adds `core_mmu_is_drm_va` (`0x41b2c280`, **32/32 B EXACT**), `core_mmu_drm_va_to_pa` (`0x41b2c2a0`, **16/16 B EXACT**), and `core_mmu_map_drm_user` (`0x41b2c682`, **48/48 B EXACT**, maps 32 MiB DRM region at user VA `0x02000000` with `0xc1e` L1 section descriptors).
   - Updates `tee_mmu_set_ctx` (`0x41b0e3a0`, **124/124 B EXACT**) to call `core_mmu_map_drm_user(&map, smc_get_drm_addr(), smc_get_drm_size(), 0x02000000)` (linking against `smc_get_drm_addr`/`smc_get_drm_size` in `vendor-ce-sid/sunxi_smc_drm.c`).
   - Updates `teecore_init_ta_ram` (`0x41b0e994`, **180/180 B EXACT**) with `"No TA RAM found, skip TA RAM init"` early return, and `mobj_init` (`0x41b0f890`, **120/120 B EXACT**) with `if (tee_mm_sec_ddr.entry)` guard.

## Additional Cataloged Non-CE/Non-SID Deltas (for final integration pass)

- **17+ single-immediate core diffs**: All identified as `assert()` / `DMSG()` `__LINE__` shifts caused by stock edits earlier in `thread.c` (+1/+7), `abort.c` (+5), `core_mmu.c` (+30/+34/+41), `tee_mmu.c` (+1), `core_mmu_v7.c` (+4/+6).
- **Custom TEE syscalls SCN 71..74** (`TEE_SCN_MAX = 74` in `arch_svc.c`, +4 lines -> `tee_svc_handler` line 208): `0x41b2e16c` (4 B tail-call -> `0x41b13d3c`), `0x41b2e170` (4 B tail-call -> `0x41b1409c` keybox read), `0x41b2e174` (20 B -> `0x41b2d812` efuse read), `0x41b19648` (68 B -> `sunxi_efuse_write` `0x41b14b1c`).
- **`syscall_cache_operation` (`0x41b100c0`)**: Calls `core_mmu_is_drm_va` (`0x41b2c280`) as fallback when `tee_mmu_check_access_rights` fails.
- **`generic_boot.c`**: Stock places `generic_boot_resume_primary` (`0x41b0c038`, 84 B) immediately after `generic_boot_init_secondary` (`0x41b0bff4`, 68 B) rather than in `plat-sun8iw20p1/resume_primary.S`.
- **Version string / build metadata**: `TEE_IMPL_VERSION=53fe17e2-dirty`, `SOURCE_DATE_EPOCH=1645174491` (`Fri Feb 18 08:54:51 UTC 2022`), build count `#6`.

## Integration into `tools/build/build-stock-optee.sh`

Patches `0022`..`0025` live canonically in `vendor/optee/stock-patches/` (alongside wiring patch `0026-source-vendor-ce-sid-and-sunxi-utils-wiring.patch`), and `tools/build/build-stock-optee.sh` applies `0001`..`0026` with `patch --batch --forward --fuzz=0 -p1` and copies `vendor/optee/vendor-ta-core/sunxi_utils.c` plus `vendor/optee/vendor-ce-sid/*.{c,h}` into the extracted upstream source tree.
