# Allwinner sun8iw20p1 (T113) OP-TEE Vendor SID/Efuse, CE/SS, Keybox, Hash, TA-Preprocess, SMC/DRM & CAN Reconstruction

Clean-room C reconstruction of the missing Allwinner vendor services for G02 OP-TEE (`optee.bin`), compiled with pinned Linaro GCC 5.3.1 (`arm-linux-gnueabi-gcc -Os -mcpu=cortex-a7 -mthumb -funwind-tables`) and verified function-by-function (outside genuine ELF relocation fields) against stock `optee.bin`.

## Files

| File | Scope | Functions | Exact Byte Matches |
|------|-------|-----------|--------------------|
| `sunxi_efuse.h`, `sunxi_efuse.c` | SID/efuse driver, OTP hooks (`tee_otp_get_die_id`, `tee_otp_get_hw_unique_key`), 672-byte `efuse_key_map` `.data` | 13 | 10/13 exact + 3 near-exact (all `unwind=OK/EXTAB`), `efuse_key_map` 672/672 exact |
| `sunxi_can.h`, `sunxi_can_drv.c`, `sunxi_can.c`, `sunxi_can_smc.c` | CAN hardware driver + config + `platform_smc_handle` | 9 | 9/9 exact (668/668 B) |
| `sunxi_hash.c` | `sunxi_hash_check`, `sunxi_hash_get`, `sunxi_dump` | 3 | 3/3 exact (448/448 B) |
| `sunxi_ta_preprocess.c` | `sunxi_ta_preprocess` (`"aTwA"` encrypted TA loader, MD5 key derivation + AES-128-ECB) | 1 | 1 near-exact (`528/524 B`, `unwind=OK`) |
| `sunxi_smc_drm.c` | `sunxi_keybox_smc_handler`, `tee_shm_phys_to_virt`, SMC/DRM helpers + 48-byte `smc_ops_table` | 11 | 10/11 exact + 1 near-exact (`132/132 B`, `unwind=OK`) |
| `sunxi_keybox.c` | `sunxi_keybox_data_decrypt`, `sunxi_keybox_store`, `sunxi_keybox_read` + 16-byte `sunxi_keybox_cbc_key` `.data` | 3 | 1/3 exact + 2 near-exact (all `unwind=OK`), `.data` 16/16 exact |
| `sunxi_ce.c` | CE/SS hardware AES (`ss_wait_finish`, `sunxi_aes_*`) | 9 | 7/9 exact + 2 near-exact (`340/340 B` 6 diffs, `476/480 B`, `unwind=OK/EXTAB`) |

**Totals**: 49 functions reconstructed (6,544 stock code bytes): **40/49 exact byte-for-byte** (3,680 B) + **9/49 functionally identical near-exact** (all matching `.ARM.exidx` unwind descriptors) + **688/688 `.data` bytes exact** (`efuse_key_map` 672 B + `sunxi_keybox_cbc_key` 16 B, plus 48 B `smc_ops_table`).

## Wiring into `optee_os`

1. **`core/arch/arm/plat-sun8iw20p1/sub.mk`**:
   - Add `sunxi_efuse.c`, `sunxi_can.c`, `sunxi_can_smc.c`, `sunxi_hash.c`, `sunxi_ta_preprocess.c`, `sunxi_smc_drm.c`, `sunxi_keybox.c`, `sunxi_ce.c`.
   - Add `sunxi_can_drv.c` to `core/drivers/sub.mk` (separate TU so GCC does not inline low-level CAN register helpers into `platform_smc_handle`).
2. **`core/arch/arm/tee/entry_fast.c`**:
   - Route vendor SMC for keybox/CE dispatch to `sunxi_keybox_smc_handler(args)`.
   - Route vendor CAN SMC to `platform_smc_handle(args)`.
3. **`core/arch/arm/plat-sun8iw20p1/main.c`**:
   - `tee_otp_get_die_id` and `tee_otp_get_hw_unique_key` override upstream weak defaults.
4. **`core/pta/system.c`** (coordinated with `@optee-ta-core`):
   - Call `sunxi_ta_preprocess(&ta, &ta_size, &mobj)` when opening user TA binaries.
5. **`sunxi_utils.ta`** (coordinated with `@optee-ta-core`):
   - Calls `sunxi_efuse_read`, `sunxi_efuse_write`, `efuse_search_key_by_name`, `sunxi_keybox_store`, `sunxi_keybox_read`, `sunxi_aes_decrypt_with_hardware_key`.
6. **Hash table globals** (shared with patch 0005 `sunxi_hash_install`):
   - Export `sunxi_hash_count` and `sunxi_hash_list` from the hash installer unit so `sunxi_hash_check` / `sunxi_hash_get` bind to them.

## Verification

```sh
python3 build/optee-ce-sid/verify_all.py
```
