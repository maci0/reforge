# Stock boot0 source reconstruction

The clean source build reproduces all executable code, board configuration, initialized data and packing bytes of the original 49,152-byte AD5M boot0.

By default (archive-only mode, with no explicit commit label), **eleven bytes differ:** the seven-character source commit label at `0x2f8` and its four-byte additive checksum at `0x0c`. The original source commit `5224261` has not been recovered and the exported source archive has no Git metadata (`brandy-2.0/spl/.git` was absent from the local Tina SDK archive), so the natural archive build generates an empty label (`""`) and produces candidate SHA-256 `dcc60dce4700e9658f3f8c5d25ccdde1d5424b5cbeed16910ea1200779f45cc4`.

When an explicit build-version/commit label is supplied via opt-in `BOOT0_COMMIT_LABEL=5224261` or `--commit-label 5224261`, `pack-stock-boot0.py` writes that ASCII label into the 16-byte header field at `0x2f8` before computing the additive checksum at `0x0c`, reproducing all 49,152 bytes of the stock `boot0.bin` byte-identically (SHA-256 `f9397c286a0faba8cf19d7583b8f508470ce5e2ea1e6c53621d77d9f9b66093e`). **Provenance note:** `5224261` is an explicit build-version input observed from factory `boot0`; the original upstream Git commit `5224261` remains unrecovered.

When a reference binary is supplied as the fourth positional argument, the recipe never reads it during compilation or packing; it is read only after `boot0.bin` is packed, and the recipe exits unsuccessfully unless the **whole file** matches. Its retained `manifest.json` lists the precise differences, actual label bytes, compiler hashes, checksum validity and whether every byte outside those two provenance fields matches. Passing only four arguments (omitting `STOCK_BOOT0_BIN`) performs a reference-free clean build. No hardware is flashed or tested by this recipe.

Base source: [szemzoa/sun8iw20_spl at aedc18e734ecc71262fb64f962f485a12e56981c](https://github.com/szemzoa/sun8iw20_spl/tree/aedc18e734ecc71262fb64f962f485a12e56981c), archive SHA-256 `2cb993eb5218ec53c9f35f8aa2435cc9e3fbee5873203149b2159509e9ef775b`.

Additional source inputs retained in the patch:

- Whole board and efuse units from [DongshanPI/100ASK_T113-Pro_TinaSDK at a4ec2a23d82a3ee0adcead212c0cb4cf472178d8](https://github.com/DongshanPI/100ASK_T113-Pro_TinaSDK/tree/a4ec2a23d82a3ee0adcead212c0cb4cf472178d8/lichee/brandy-2.0/spl). Their SHA-256 values are `e23fe799401693a0c93d1e595c2587208a96a231fa7c694bc9ab1ee0bc31b770` and `ceabd84839f88e73ee73a16bd07205fde9e08d576da519139b9722e5eeeaf402` respectively. The efuse unit uses the `drivers/sid.c` build path.
- The legacy bit-delay function and its real configuration tables from [smaeul/sun20i_d1_spl at d21a737da79521923e2f235891dab7b7fe5692ff](https://github.com/smaeul/sun20i_d1_spl/blob/d21a737da79521923e2f235891dab7b7fe5692ff/drivers/dram/sun20iw1p1/lib-dram/mctl_hal.c), file SHA-256 `b89cdc4c78736e0e626906116e680e3567b0c519064141363a088ba4de20f377`. Address-access conventions and two observed reset/indexing errors are repaired. Its unused code is discarded naturally; its configuration tables remain as in the original link.
- The held SDK's `nboot/main/boot0_main.c`, with the observed original UART/control-flow changes. The SDK archive SHA-256 is `6ed0f793436067c694bcec3538b24861b48f8d914c603f48aa5939c26f158197`.
- Recovered DRAM algorithms written as readable Thumb assembly with named registers, labels, configuration tables and real relocations. These reconstruct the verified program; they do not claim to recover every original C spelling. One retained C routine uses an explicit register preference. Source-owned plaintext diagnostic strings preserve the original messages and order.

Supply local Linaro GCC **7.2.1 2017.11** and **4.6.3 2012.02** cross prefixes. The 92-byte legacy chip-identification C unit matches with GCC 4.6.3; other C and assembly use GCC 7.2.1. The recipe pins the compiler components and (when supplied) the original reference SHA-256. The three required runtime objects are now compiled from retained GNU ARM source; the compiler-distributed `libgcc.a` is not linked. Compiler binaries are external build tools; this recipe does not bootstrap them from source.

```sh
# Natural archive-only mode (empty commit label; exits 1 on the 11 provenance bytes)
tools/build/build-stock-boot0.sh \
  /path/to/sun8iw20_spl-aedc18e734ecc71262fb64f962f485a12e56981c.tar.gz \
  /path/to/gcc-linaro-7.2.1-2017.11-x86_64_arm-linux-gnueabi/bin/arm-linux-gnueabi- \
  /path/to/gcc-linaro-arm-linux-gnueabi-2012.02-20120222_linux/bin/arm-linux-gnueabi- \
  /path/to/original-boot0.bin /tmp/new-boot0-build

# Opt-in byte-identical packaging (explicit build-version input, no reference read during build)
BOOT0_COMMIT_LABEL=5224261 tools/build/build-stock-boot0.sh \
  /path/to/sun8iw20_spl-aedc18e734ecc71262fb64f962f485a12e56981c.tar.gz \
  /path/to/gcc-linaro-7.2.1-2017.11-x86_64_arm-linux-gnueabi/bin/arm-linux-gnueabi- \
  /path/to/gcc-linaro-arm-linux-gnueabi-2012.02-20120222_linux/bin/arm-linux-gnueabi- \
  /tmp/new-boot0-build-clean
```

`--commit-label 5224261` may also be passed on the command line (overriding `BOOT0_COMMIT_LABEL`).

The bundled extensionless `libdram` ELF is never extracted or linked. Its replacement is compiled entirely from the patched C and assembly sources. The reference is used only for post-build comparison and never as a build input. The source packer implements the vendor's deterministic default-seed glibc random stream and additive checksum; it copies no stock tail bytes. Git discovery stops at the new output directory so an unrelated parent repository cannot supply a false source label.

Recovered MMC message arguments retain original runtime diagnostic IDs as explicit integers. There are no `#line` overrides or line padding.

```sh
python3 -m unittest discover -s tests/release -p test_stock_boot0_packer.py
```

## Runtime source closure (2026-10-28)

The only compiler-runtime target routines, `_udivsi3`, `_divsi3` and `_dvmd_lnx`,
are compiled from the unmodified [GNU sources](../../vendor/runtime/gcc-7.2.0-arm/README.md)
with the pinned Linaro 7.2.1 toolchain, then archived deterministically. Their
632 + 688 + 12 target text bytes match the original toolchain objects. Relinking
boot0 with this source-built archive reproduces the complete previous 34,592-byte
raw image and 49,152-byte packed source candidate, including genuine relocations.
[Proof](../../docs/board-notes/stock-boot0-runtime-proof.json) records the comparison.
The main manifest records runtime source hashes and the generated archive hash.
This closes boot0's prebuilt target-runtime dependency, not the historical compiler
bootstrap or the remaining seven-character original source label.

The pinned GCC 4.6.3 toolchain has now been restored and hash-checked. A fresh
complete invocation at `build/stock-boot0-runtime/fresh-source-runtime` compiles
all application and runtime sources and reproduces the same packed candidate
SHA-256 `dcc60dce4700e9658f3f8c5d25ccdde1d5424b5cbeed16910ea1200779f45cc4`.
The final link explicitly uses the newly compiled three-object archive. Its
strict stock comparison correctly exits 1 on the unchanged eleven provenance
bytes; this is a completed clean build, not a stock-equality result.
Runtime semantics are also executed under QEMU ARM:

```sh
BOOT0_RUNTIME_CROSS=/path/to/linaro72/bin/arm-linux-gnueabi- \
  python3 tests/release/test_stock_boot0_runtime.py
```

This checks six unsigned divisions, six signed divisions and the SIGFPE dispatch
of the Linux divide-by-zero helper, using a freestanding executable without libc.

## Explicit build-version packaging (G01, 2026-12-11)

Because the local Tina SDK archive contained no `brandy-2.0/spl/.git` metadata,
`build-stock-boot0.sh` and `pack-stock-boot0.py` support an opt-in explicit
build-version input (`BOOT0_COMMIT_LABEL=5224261` or `--commit-label 5224261`),
defaulting to empty so natural archive-only mode is unchanged.

- Provenance: `5224261` is taken from factory `boot0` header offset `0x2f8` as an
  explicit packaging input; the original Git commit `5224261` remains unrecovered.
- Independent clean builds without passing any reference binary (`BOOT0_COMMIT_LABEL=5224261`
  and `--commit-label 5224261`) produce byte-identical 49,152-byte `boot0.bin`
  images matching stock `boot0.bin` (SHA-256
  `f9397c286a0faba8cf19d7583b8f508470ce5e2ea1e6c53621d77d9f9b66093e`, checksum
  `0x778af875`, 0 differing bytes).
- Default archive-only mode (without `BOOT0_COMMIT_LABEL` / `--commit-label`)
  remains unchanged and reproduces candidate SHA-256
  `dcc60dce4700e9658f3f8c5d25ccdde1d5424b5cbeed16910ea1200779f45cc4`.
