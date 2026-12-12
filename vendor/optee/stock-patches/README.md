# OP-TEE reconstruction research

This profile builds from source but **does not reproduce the original secure OS**. It is separate from the production firmware build. Its standby BSS layout, secure-service integration and several reconstructed function shapes remain incomplete; it is not ready for deployment.

Run `tools/build/build-stock-optee.sh SOURCE_TAR NEW_OUTPUT_DIR [ORIGINAL_OPTEE_REFERENCE]`. The optional original executable is hash-checked before building and used only for comparison; none of its bytes enter compilation. Comparison requires full byte identity, allows no exceptions, and currently exits 1 while retaining the built artifacts and report.

The source archive is [official OP-TEE 3.7.0](https://github.com/OP-TEE/optee_os/commit/a2fa5018cb595a9cd9ab62e82c7485ca57a62084), SHA-256 `1662d74cd682ebfe1d52b3ced8a61c2d490a12a011b9c4255a73bd6b460e1b58`. The build uses the pinned Linaro 5.3.1 toolchain, the source commit's timestamp and an explicit `3.7.0-reforge-reconstruction` version label. It does not claim the original vendor's `553fe17e2-dirty` source identity.

The first two patches are published upstream implementations, unchanged:

- [SM4](https://github.com/OP-TEE/optee_os/commit/ade6f848e084d7c63f1e3866d7c059b8a9f9e834).
- [SM3](https://github.com/OP-TEE/optee_os/commit/47645577).

The third patch introduces the reconstructed T113 platform and boot hook; patches 0005–0007 replace three draft service units with verified source assembly. The current profile has twelve platform/helper bodies matching every original byte outside genuine object relocation fields (1,528 bytes in total); the CPU-interface initializer and early CPU-reset routine also match all their bytes without relocations. Complete service integration and unmatched core functions remain unverified. No original opcodes, target objects, post-link metadata replacements or empty vendor-service implementations are used. Explicit diagnostic arguments preserve observed runtime error reports, rather than manufacturing source-line padding.

The fourth patch reconstructs the Allwinner image header as typed C data plus an ARM branch, with link-derived offsets to the genuine generated TA public key. The 4092-byte header and normal 8-KiB reset alignment reproduce all first-8192 bytes except the three public-key offset words, whose values correctly track this reconstruction's different symbol addresses. No header or executable bytes are imported from the original image.

Caller recovery corrected an earlier mistaken name: the 24-byte panic body is `itr_core_handler`, not `console_init`. The actual console initializer scans the CCU UART-enable bits and registers a real 8250 console. The original's complete 16 physical-MMIO records now compile from source with identical expanded names, security types, physical addresses and lengths, including non-secure SRAM/UART mappings. Record order is not claimed identical. `CFG_TEE_CORE_LOG_LEVEL=3` restores common DEBUG/version diagnostics present in the original.

The memory profile uses the observed `0x41b00000` secure OS, `0x41c00000` TA region and two MiB of shared memory at `0x41900000`. Original image strings establish enabled statistics and stack-canary support. Remaining configuration choices and reconstructed service behavior need continued binary verification.

The vendor comparison candidate is `artifacts/optee.bin`, the raw source-linked `tee-pager.bin` carrying this header. `artifacts/tee.bin` is retained as the separate standard OP-TEE loader container; it is not the original board's carrier format.

Validation on 2026-10-26: a fresh invocation of this recipe produced a 258,536-byte `optee.bin`, SHA-256 `ed4b751ceda60a2247debbbed463695ffc84b3d9ffaa8035e32472345c9f2915`. Generated configuration and the actual compiler command both select log level 3, and the observed common DEBUG/version messages are present. Full comparison correctly exits 1: the original is 300,248 bytes, the first differing position is offset 252 (a naturally linked public-key offset), and 244,839 positions differ within the shared extent. Nine function bodies (620 bytes) match outside actual relocations; the full runtime instruction stream does not yet match.

The original also contains executable ARM standby/DRAM code and parameters between offsets `0x4000` and `0x6100`, referenced by its vendor standby service. Those initialized bytes now build from retained source and are embedded by patch 0008; the BSS layout and service integration remain unresolved. That region is not filled with copied target code. No hardware execution was performed.


## Source export reproducibility and target-runtime audit (2026-10-28)

Git discovery is now bounded at the new output directory. An extracted upstream
archive has no Git metadata; its OS revision response must not inherit the parent
Reforge repository's unrelated SHA. No `TEE_IMPL_GIT_SHA1` override is supplied:
the upstream generator naturally falls back to zero. The explicit honest
reconstruction version remains unchanged.

A control build inside Reforge had compiled `0x3f2be1b1` from the parent repository
and produced SHA-256 `fc98f9a5f4e8e022f38a593bda014d152b6039f68c9d1e7ec58bb1697b01512c`.
Two fresh bounded builds, one inside Reforge and one outside it, now reproduce
all 258,536 raw carrier bytes with the previously verified SHA-256
`ed4b751ceda60a2247debbbed463695ffc84b3d9ffaa8035e32472345c9f2915`.
Both generated compiler commands contain the natural `0x0` archive fallback,
and both correctly exit 1 on the unresolved stock comparison.

The core link map includes a `LOAD` line for the compiler's `libgcc.a` but extracts
**no members** from that archive. All 193 selected archive members are from this
fresh build's own source-built archives. OP-TEE supplies its integer division,
64-bit division and shift helpers under `lib/libutils/isoc/arch/arm`; this result
is narrower than a historical compiler bootstrap or whole-firmware source audit.
[Retained evidence](../../../docs/board-notes/stock-runtime-link-audit.json) includes
raw carrier hashes, build locations, link-map hashes and comparison boundaries.

## Hash-list installer recovery (2026-10-28)

Patch 0005 replaces the draft C body with readable Thumb assembly implementing
the observed allocation, record-copy and count/logging algorithm. It uses real
calls to `malloc`, `trace_printf` and `memcpy`, references the source-defined
header and globals symbolically, and carries ordinary generated EHABI unwind
information. Plaintext diagnostics are source-owned strings. No original opcode
array, fixed target pointer or post-link replacement is used. This recovers the
program, not the unavailable original C spelling.

Original function `0x41b14f20` has 172 bytes. All 128 bytes outside its eleven
four-byte ELF relocation fields match exactly. The generated unwind descriptor
`0x8004afb0` also matches the original entry at file offset `0x46c28`, which lies
between neighboring unwind entries. ARM QEMU checks copied names and
digests, cumulative count, trace arguments, allocation failure and zero entries.
Ten other platform objects remain identical after removal of debug information.
After this step the verified platform/helper total was ten bodies / 792 bytes outside genuine
relocations; whole-program correspondence is still incomplete.

A fresh recipe invocation at `build/stock-optee-vendor-recovery/source-build`
produces 258,536 bytes, SHA-256
`ed608f12a28dcf68edf33f6901a40d1d7c609cb283e4fee5bf44ed406e760bd0`.
A second clean build outside Reforge reproduces every raw carrier byte.
Strict comparison correctly exits 1: size delta −41,712 bytes, 244,777 differing
positions in the common extent, first difference at 252. This remains a research
candidate with unresolved standby and other vendor services, not a deployable
secure OS. [Evidence](../../../docs/board-notes/stock-optee-hash-installer-proof.json)
records the exact function comparison, relocation scope and fresh-build report.

```sh
python3 tests/release/test_stock_optee_hash_installer.py
```

The test uses the local pinned Linaro 5.3.1 compiler and `qemu-arm`; it explicitly
skips if either is absent. No hardware was used.

## Secure-memory-controller recovery (2026-10-28)

Patch 0006 replaces the draft SMC C unit with readable Thumb source. The function
still accepts a 64-bit start/size pair and implements the original algorithm:
partition into at most sixteen aligned blocks (4 GiB maximum, 32 KiB minimum),
find the first free SMC region, then write its high address, low address and
secure attributes. It preserves original warnings and return behavior, including
partial coverage on region exhaustion. MMIO numbers are hardware register
constants; calls and diagnostic pointers are symbolic ELF relocations.

Original `sunxi_smc_config` at `0x41b13adc` is 400 bytes. All 352 bytes outside its
twelve four-byte relocation fields match, including every hardware constant.
The automatically generated EHABI word `0x80063faf` matches the original table
entry at file offset `0x46b60`: restore 284 local-stack bytes and registers
r4-r11/lr. No executable opcode array, fixed code pointer, stock metadata or
post-link substitution is used. Original C spelling remains unknown.

A freestanding ARM QEMU test uses a simulated 16-region bank. It checks zero-size
no-op behavior; the stock 4-MiB mapping and translation-call order; preserving an
occupied first region while splitting a 32/64-KiB request; 64-bit address high
words; minimum-size rounding with the exact warning payload; all registers busy
without writes; generated-map exhaustion with the exact remaining-byte count;
and untouched reserved register words. This is simulated MMIO, not a hardware
validation or isolation certification.

The fresh carrier is still 258,536 bytes, SHA-256
`becab365f99411fee5de13460aa2fe2c4d7aa39f527b0920d9d1458d0fb4dc2e`.
A second fresh build outside Reforge reproduces every raw carrier byte.
Stock comparison correctly exits 1: delta −41,712 bytes, 244,833 differing byte
positions in the shared extent, first difference at 252. The number of differing
whole-file positions is not a measure of how many routines are recovered, because
layout and relocated addresses also differ. All eleven other platform objects
remain identical after debug removal; eleven bodies / 1,192 bytes now match
outside real relocation fields. SRAM standby and complete service/layout/original-input reconstruction remain
unfinished. Hardware policy is covered by patch 0007 below.
[SMC proof](../../../docs/board-notes/stock-optee-smc-proof.json) records the exact
comparison boundary and fresh build report.

```sh
python3 tests/release/test_stock_optee_smc.py
```

Validation: `make unit` passes, including the new QEMU register-policy test;
`bash -n` and ShellCheck pass for the build recipe. No hardware was used.

## Hardware-identification policy recovery (2026-10-28)

Patch 0007 replaces the draft hardware-policy C unit with readable Thumb source,
preserving the original checks and return values. The source copies the observed
16-byte XOR data, reads the hardware identifier, checks metadata magic/count and
flags, then searches decoded single-byte or paired identifiers. This is a
reconstruction of the observed policy, not a change to device acceptance.

The original `check_hardware_info` at `0x41b2bcd4` is 336 bytes. All 276 bytes
outside fifteen real relocation fields match. The 16-byte data array also
matches. Original unwind entry `0x479c0` covers addresses
`0x41b2bc9c..0x41b2be24` with `CANTUNWIND`; the source uses `.cantunwind` and the
linked function retains that policy. No synthetic stack-unwind descriptor is
introduced. Calls, header and diagnostic pointers are symbolic relocations;
there are no copied executable bytes or post-link replacements.

Fifteen freestanding ARM QEMU cases cover the zero-low-halfword shortcut, invalid
magic/count/flags, single-byte and paired matches, mismatches, zero entries,
and original odd-count zero-padding behavior. They verify return codes, exact
trace lines/severity/decoded-byte payload, one key copy and hardware-ID read,
and that header data stays unchanged. The test does not replace the production
hardware-ID reader; only the isolated QEMU fixture supplies simulated identifiers.

A fresh build produces 258,536 bytes with SHA-256
`e53b9b393bf567607263ebf4bec6db9626f33f1d5af0301a18491adccb9af53b`.
A second clean build outside Reforge reproduces every raw carrier byte.
The full stock comparison still exits 1: size delta −41,712 bytes, first difference
252, and 244,787 differing positions in the shared extent. All eleven other
platform objects remain unchanged after debug removal. Twelve platform/helper
bodies / 1,528 bytes now match outside actual relocation fields, while complete
layout, standby, other integration and original inputs remain unresolved.
[Evidence](../../../docs/board-notes/stock-optee-hardware-policy-proof.json) records
function, unwind, data, execution-test and whole-build comparison boundaries.

```sh
python3 tests/release/test_stock_optee_hardware_policy.py
```

The original C spelling is unknown. QEMU exercises controlled header/identifier
inputs; no printer hardware or physical fuse access was used.

Validation: the full `make unit` suite passes with the pinned boot0 compiler
explicitly supplied; no skips are reported. Build-script syntax and ShellCheck
also pass. No hardware was used.


## Standalone SRAM helper source (2026-10-28)

Separate [standby source](../standby-src/README.md) now recovers three C memory
helpers (116 bytes) plus a 420-byte source-built ARM runtime block, totaling
536 initialized bytes with complete equality and no relocation masks.
Their QEMU tests exercise original master-access masks and checksum edge cases.
This partial module is not yet integrated into the carrier; the current carrier
hash/size above remain unchanged. The rest of the 8,400-byte image and main
standby integration are still open. The source note also records the entry clear
loop's inclusive `0x2229c` boundary, separate from unresolved allocation symbols.


## Standalone counted delays (2026-10-28)

Separate [SRAM delay source](../standby-src/README.md#counted-delay-recovery-2026-10-28)
adds four routines spanning 116 bytes. The 52-byte loop bodies match completely;
the 64-byte wrappers match outside twelve genuine branch-relocation bytes,
whose original targets all identify the recovered countdown helper. QEMU checks
real register behavior and requested scaled/chunked counts. The complete SRAM
link and physical timing remain open; no partial payload is inserted into the
current OP-TEE carrier. The full unit suite passes with the pinned boot0 compiler
supplied. [Proof](../../../docs/board-notes/stock-optee-standby-delay-proof.json)
records the comparison boundary.

## Connected standalone TWI engine (2026-10-28)

The [standby reconstruction](../standby-src/README.md#connected-twi-engine-2026-10-28)
now includes the full connected 932-byte TWI code block, its five-controller table
and source-defined state. All internal branches match after linking; comparison
masks only the address immediates of twelve actual MOVW/MOVT relocations, keeping
opcodes and register bits checked. Reactive guest-MMIO tests run every stop and
transfer timeout at its full limit, error paths, and real PMIC callers. Two copied
source builds reproduce the linked ELF. [Proof](../../../docs/board-notes/stock-optee-standby-twi-proof.json)
records the exact fields and original targets. The full unit suite passes without
skips. Remaining SRAM code/layout and carrier integration are still open; the
carrier artifact, size and strict-comparison failure above remain unchanged.

## Connected standalone regulator/stack block (2026-10-28)

The [connected recovery](../standby-src/README.md#connected-regulator-and-stack-recovery-2026-10-28)
adds four regulator routines and both stack helpers. Selector, PMIC, regulators,
TWI, stack, loops and division now link into a continuous 2,696-byte source block.
All branches match, including previously masked PMIC calls. Only twelve actual
TWI address-immediate fields still require full SRAM layout. ARM tests cover all
entry/code pairs, rounding/boundary/error behavior, original invalid-selection
faults and stack switch/restore in guest memory. [Proof](../../../docs/board-notes/stock-optee-standby-regulator-proof.json)
records full new-function hashes and repeat builds. Main carrier artifacts and
strict comparison remain unchanged; full standby and integration are unfinished.

## Extended standalone setup and WFI block (2026-10-28)

The [setup/WFI recovery](../standby-src/README.md#pmic-setup-grouped-control-and-secure-wfi-2026-10-28)
adds three C setup wrappers, grouped control in ARM source, and the 96-byte secure
WFI primitive. A continuous 3,076-byte linked block now compares with no branch
exclusions; eighteen genuine address-immediate fields await full SRAM layout.
ARM tests cover 1,048,576 grouped transactions and preparation/init/error paths.
The secure-WFI body matches all bytes but has no privileged execution validation.
[Proof](../../../docs/board-notes/stock-optee-standby-pmic-setup-proof.json) records
source-copy repeats and the exact comparison/execution boundary. The main carrier
and its strict comparison remain unchanged; header/earlier code/layout/integration
are still unfinished.

## Clock sequence and initialized suffix (2026-10-28)

The [clock recovery](../standby-src/README.md#clock-sequence-and-complete-initialized-suffix-2026-10-28)
adds three routines and typed clock data. Source now links a continuous 4,556-byte
code/data suffix with every branch checked, including delays, and every initialized
symbol at the original relative offset. Only 26 true address-immediate fields and
four table-pointer words await full link. ARM tests verify ordered virtual MMIO,
save-once records and real delay execution. [Proof](../../../docs/board-notes/stock-optee-standby-clock-proof.json)
records the field-level comparison and unresolved 444-byte BSS/layout constraint.
This adds no arbitrary BSS padding. Earlier code/header, full BSS and carrier
integration remain open; the main carrier and strict comparison are unchanged.
No physical timing, clock stability or DRAM-retention test has run.

## Complete initialized SRAM source image (2026-10-28)

The [complete SRAM source build](../standby-src/README.md#complete-initialized-image-and-dram-reconstruction-2026-10-28)
now emits all 8,400 initialized bytes. Size delta is zero; exactly eight byte
positions still differ, all address immediates caused by the unresolved 16-byte
BSS/layout gap. Every other byte matches without normalization. The strict
[source builder/comparer](../../../tools/build/build-stock-optee-standby.sh) exits 1
against stock and has no accepted-difference rule. Source-copy object/ELF/bin
repeats and DRAM snapshot/restore/helper tests pass. [Proof](../../../docs/board-notes/stock-optee-standby-full-proof.json)
records exact differences and remaining inputs. No placeholder allocation or
recorded-address override fixes BSS. The main carrier remains unchanged and its
standby wrapper/service integration is still open; no privileged/full-resume or
physical suspend/resume execution has been validated.

## Source-built carrier wrapper integration (2026-10-30)

Patch `0008-source-standby-wrapper.patch` embeds the freshly source-built SRAM
image, retaining its own SRAM link addresses. Assembler alignment emits the
observed 48-byte ARM NOP tail and 7,936 zero bytes. All alignment bytes match
stock; eight payload byte positions remain different because the original BSS
layout is unresolved. No reference executable is an input to compilation.

Two independent builds produce identical `optee.bin` and `tee.bin`; debug ELFs
are not identical, although every allocated section matches between the builds.
The carrier is 283,112 bytes (stock 300,248), with 241,732 differing positions in
the shared extent. The strict comparison still fails. The original suspend
caller's copy/entry sequence is identified, but service/resume integration and
physical suspend/resume validation remain incomplete.

[Wrapper proof](../../../docs/board-notes/stock-optee-standby-wrapper-proof.json)
records the exact artifact hashes and section comparisons. Run
`python3 tests/release/test_stock_optee_standby_wrapper.py` to check the real
source payload, complete alignment tail, exported bounds and absent relocations.

## Stock MMU split restored

Patch `0009-source-mmu-table-split.patch` restores `TTBCR_N_VALUE=5`, directly
observed in the stock initializer. The upstream constant 7 selected a different
TTBR0 split and smaller user tables. N=5 selects 128 MiB and 128 L1 entries
(512 bytes per thread). This is a functional MMU input, not a metadata change.

The source initializer now has the stock instruction layout. Raw differences
fall from 31 to 11; outside six genuine relocation fields only the panic source
line differs (253 versus 249). No source-line override or comment padding was
introduced. Two independent full builds produce identical deployable binaries;
their debug ELFs differ. The carrier remains 283,112 bytes and is not stock-equal.
Its shared-extent differences increase by 40 positions as the corrected table
size changes other layout/data, despite fixing this MMU operation.

[MMU proof](../../../docs/board-notes/stock-optee-mmu-split-proof.json) records
artifact hashes, actual compiler relocations and strict stock comparison.
Original source/debug layout, service integration and privileged runtime
validation remain unfinished.

## Late-reset hook and console binding

The original primary reset and resume paths both call `plat_cpu_reset_late`
followed by `console_init`. The latter matches the console C source already
retained in patch 0004: it reads the UART clock bits, chooses the first enabled
port among six and initializes/registers an 8250 console. A host test exercises
all 64 port masks with two upper-bit patterns (128 cases) using test-only IO,
UART and trace providers. It preserves the original no-port diagnostic/path.
Its compiled instruction shape is still different and is not claimed identical.

`reset-late.S` now supplies the missing strong `plat_cpu_reset_late`: primary
counter/CCU initialization and secondary CNTFRQ restoration. All 196 bytes
outside nine relocations in its 232-byte text/literal unit match stock. Its
compact unwind descriptor also matches `0x80a8b0b0`. Patch 0010 and the build
recipe compile this source into the carrier, replacing the upstream weak
default; there is no empty vendor implementation. Two full source builds
repeat the deployable binaries; whole stock comparison still fails.

```sh
python3 tests/release/test_stock_optee_console.py
python3 tests/release/test_stock_optee_host_resume.py
```

[Proof](../../../docs/board-notes/stock-optee-late-reset-proof.json) records
source hashes, actual linked symbol, original caller evidence and byte checks.
The late-reset privileged/MMIO sequence has not executed. Resume secondary
initialization, full suspend dispatch, original source/layout and whole-image
identity remain unfinished. No hardware boot or suspend/resume was tested.

## Secondary-boot and PSCI source inputs

Patch 0011 enables `CFG_BOOT_SECONDARY_REQUEST=y` and `CFG_PSCI_ARM32=y`.
Together they reproduce four original functions from unchanged upstream C:
`generic_boot_core_release`, `generic_boot_core_hpen`, `smc_std_handler` and
`tee_psci_handler`. All 238 bytes outside 23 real relocation fields in their
330-byte total match stock. The release spin-table store disappears naturally
because the selected PSCI path no longer reads that private table; no source
statement, output byte or recorded address is overridden to obtain the match.

Both clean builds generate identical deployable binaries. The carrier is
287,208 bytes, versus stock 300,248, and still fails strict whole-file equality.
[Proof](../../../docs/board-notes/stock-optee-secondary-boot-proof.json) records
actual configuration, compiler relocation tables, byte comparisons and all
thirteen PSCI target bindings. Five upstream default bodies match; eight
platform overrides remain different: version, CPU suspend/off/on, affinity,
system reset, features and system suspend. Enabling the framework does not
complete those platform implementations. The vendor dispatcher and full
standby service integration also remain unfinished. No physical CPU release,
power, reset or suspend/resume action was executed.

## PSCI overrides and later patches

Patches 0012–0016 link the PSCI identification, CPU-on/affinity, watchdog
reset, CPU-off and CPU-suspend overrides. The function comparisons, test
commands and current link status are in the
[standby host notes](../standby-host-src/README.md#psci-version-and-advertised-feature-responses).

- [0017](0017-source-arisc-wakeup.patch) links the ARISC wake configuration
  handlers and typed standby state. See the
  [ARISC wake configuration](../standby-host-src/README.md#arisc-wake-configuration).
- [0018](0018-runtime-memory-bounds.patch) restores the core, TA and shared
  memory bounds used by `core_pbuf_is`. See the
  [memory-bounds proof](../../../docs/board-notes/stock-optee-memory-bounds-proof.json).
- [0019](0019-upstream-sm2-and-config.patch) backports upstream OP-TEE SM2
  (DSA + PKE, commits `43be6453dd`..`72d11d95d4` adapted to the 3.7.0
  `crypto_hash_*` signature with `algo=0`) and aligns core build configuration
  (`CFG_WITH_VFP=n`, `CFG_TEE_CORE_LOG_LEVEL=4`, `CFG_CRYPTO_SM2_DSA=y`,
  `CFG_CRYPTO_SM2_PKE=y`). All five SM2 unwind descriptors match stock
  (`0x8026afb0`, `0x802baeb0`, `0x800cafb0`, `0x80023faf`, `0x803aafb0`).
- [0020](0020-source-standby-host-integration.patch) exports `reset_vect_table`
  and `unhandled_cpu` and links all six previously reconstructed host standby
  units (`mmu.S`, `type.S`, `suspend.S`, `system-suspend.c`, `resume.S`,
  `resume-primary.S`) plus the 240-byte `standby_host_configuration` BSS buffer.
- [0021](0021-source-entry-fast-vendor-smcs.patch) reconstructs the Allwinner
  vendor fast-call SMC handlers in `entry_fast.c` (`tee_entry_reg_rw` for
  `0xb2000211`/`0xb2000212`, `tee_entry_get_drm_info` for `0xb200020f`,
  `tee_copy_arisc_paras` for `0xb2000213`, resume-entry registration
  `0xb2000214`, `0xb2000218`/`0xb2000219`, and `0xb200021b`).
- [0022](0022-ldelf-weak-sym-helper.patch) reconstructs the Allwinner `ldelf`
  weak-symbol helper (`__sunxi_resolve_weak_sym`, `sunxi_resolve_weak_sym_helper`,
  and `STB_WEAK` fallback in `ldelf/ta_elf_rel.c`; 7/7 functions / 1,808 B
  exact against stock `ldelf_data`).
- [0023](0023-system-pta-secstor-workaround.patch) adds the `"Secure Storage TA"`
  `TEE_ERROR_GENERIC` workaround in `core/pta/system.c` (`invoke_command`
  2,096/2,096 B exact).
- [0024](0024-trace-level-and-config.patch) aligns `CFG_TEE_CORE_LOG_LEVEL := 1`
  in `plat-sun8iw20p1/conf.mk` while keeping `IMSG`/`DMSG`/`FMSG` enabled at
  runtime in `trace.h`.
- [0025](0025-mmu-drm-mobj-phys-map-order.patch) restores exact stock
  `phys_mem_map` ordering in `main.c`, adds `core_mmu_is_drm_va` /
  `core_mmu_drm_va_to_pa` / `core_mmu_map_drm_user` and the `tee_mmu_set_ctx`
  DRM user mapping hook, and restores the `teecore_init_ta_ram` and `mobj_init`
  guards.
- [0026](0026-source-vendor-ce-sid-and-sunxi-utils-wiring.patch) wires the
  source-reconstructed Allwinner vendor services from
  [vendor-ce-sid](../vendor-ce-sid/README.md) (9 C units + 2 headers: SID/efuse
  + 672-byte `efuse_key_map`, CE/SS hardware AES, keybox + 16-byte
  `sunxi_keybox_cbc_key`, hash check/get, encrypted TA preprocessing, SMC/DRM +
  48-byte `smc_ops_table`, and CAN driver/SMC) and
  [vendor-ta-core](../vendor-ta-core/README.md) (`sunxi_utils.ta` PTA) into
  `plat-sun8iw20p1/sub.mk`, `core/drivers/sub.mk`, `core/pta/sub.mk`,
  `entry_fast.c` (`0xb2000210` keybox SMC and `0xb2000218`/`0xb2000219` CAN
  SMC), and `ree_fs_ta.c` (`sunxi_ta_preprocess` hook).

- [0027](0027-source-cache-api-custom-syscalls-ree-ta-close.patch) enables
  `CFG_CACHE_API := y` in `plat-sun8iw20p1/conf.mk`, wires the DRM virtual-address
  fallback in `core/arch/arm/tee/svc_cache.c` (`syscall_cache_operation`) and
  `core/arch/arm/tee/cache.c` (`cache_operation`), adds the 4 Allwinner custom
  TEE syscalls SCN 71–74 (`TEE_SCN_MAX = 74`: `syscall_sunxi_smc_ops` ->
  `smc_ops_dispatch`, `syscall_sunxi_keybox_read`, `syscall_sunxi_efuse_read`,
  `syscall_sunxi_efuse_write`) in `tee_syscall_numbers.h`, `tee_svc.h`,
  `arch_svc.c`, and `tee_svc.c` (keeping the 48-byte `smc_ops_table` in `.data`
  alive and closing the −48 B `.data` delta to **0 B**), and adds the
  `mobj_matches(handle->mobj, CORE_MEM_SEC)` `mobj_free` branch to
  `ree_fs_ta_close`.
- [0028](0028-source-driver-and-plat-link-order.patch) aligns object and link
  order to stock: moves `core_mmu_is_drm_va` / `core_mmu_drm_va_to_pa` right
  after `cmp_mmap_by_secure_attr` in `core_mmu.c`, reorders `gic.c` and adds
  `sunxi_gic_secondary_cpuif_init` + `main_secondary_init_gic`, wires the
  `0xb2000215` efuse fast-SMC handler (`tee_entry_efuse_rw`) in `entry_fast.c`,
  moves `resume_primary.S` into `core/arch/arm/kernel/sub.mk` right after
  `generic_boot.c`, and moves Allwinner vendor drivers (`sunxi_gic.c`,
  `hash_install_asm.S`, `sunxi_smc_drm.c`, `smc_asm.S`, `sunxi_keybox.c`,
  `secure_bus.c`, `sunxi_ce.c`, `sunxi_efuse.c`, `sunxi_ta_preprocess.c`,
  `sunxi_can.c`, `sunxi_can_drv.c`, `sunxi_hash.c`) into `core/drivers/sub.mk`
  in stock order.
- [0029](0029-source-entry-fast-efuse-noinline-and-main-order.patch) marks
  `tee_entry_efuse_rw` `__noinline` in `entry_fast.c` and consolidates
  `itr_core_handler`, `generic_boot_get_handlers`, and `console_init` into
  `plat-sun8iw20p1/main.c` in stock order.
- [0030](0030-source-core-mmu-ree-fs-sm2-and-boot-fixes.patch) restores stock
  core configuration (`CFG_TEE_RAM_VA_SIZE=0x100000`, `CFG_MMAP_REGIONS=24`,
  `CFG_SCTLR_ALIGNMENT_CHECK=n`), adds the `EMSG("map->pa:%lx, map->size:%x\n")`
  alignment diagnostic in `core_mmu.c` (`core_init_mmu_map` 1,900/1,900 B),
  adds the `mobj_matches(mobj, CORE_MEM_SEC)` cleanup path and direct `&ta`
  call in `ree_fs_ta_open` (closing `ree_fs_ta_open` 556 B, `mobj_free` +
  `ree_fs_ta_get_size` + `mobj_matches` 42 B, and `ree_fs_ta_close` 54 B),
  restores the `ltc_res != CRYPT_OK || inf` check in `sm2-pke.c`
  (`crypto_acipher_sm2_pke_decrypt` 968/968 B), adds `UNWIND(.fnstart/.fnend)`
  to `plat_cpu_reset_early` (merging with `unhandled_cpu` to 56 B), and places
  the warm-boot check (`sunxi_check_warm_boot` in `warm_boot.S`, checking RTC
  GPR `0x070005c0` against `0xfa50392f`) in `_start` (164 B) plus the
  `standby_host_resume_entry` / `eGON.BT0` 1,068-byte standby resume header /
  `standby_host_resume` block in `.text.reset_secondary` right before
  `reset_secondary` (1,352/1,352 B).
- [0031](0031-source-entry-fast-gic-and-order-fixes.patch) marks
  `tee_entry_reg_rw` `__noinline` with a `switch (args->a0)` dispatch (220/220 B),
  aligns `tee_entry_efuse_rw` (100/100 B), restores fast-SMC `0xb2000064`
  (`platform_smc_handle`), `0xb2000217` (`sunxi_hash_check`), and
  `0xb2000218`/`0xb2000219` (`TEE_ERROR_NOT_SUPPORTED`) in `entry_fast.c`,
  moves `standby_gic_cpuif_disable` (14 B) into `sunxi_gic.c` right before
  `sunxi_gic_secondary_cpuif_init` (34/34 B combined), moves
  `generic_boot_resume_primary` and the three weak `bx lr` hooks into
  `generic_boot.c` right after `generic_boot_init_secondary` (152/152 B and
  40/40 B combined), places `handlers.c` (`itr_core_handler`) before
  `reset_late.S`, moves `hash_install_asm.S` before `sunxi_hash.c`, and links
  `hardware_info_asm.S` in `lib/libutils/ext/arch/arm/sub.mk` (core-only)
  right after `atomic_a32.S` (merging `atomic_inc32` + `check_hardware_info`
  to 392/392 B `CANTUNWIND`).
- [0032](0032-source-standby-host-unwind-directives.patch) (applied post-copy
  to the staged standby-host sources inside the build tree without modifying
  `vendor/optee/standby-host-src/`) adds exact EHABI unwind directives to
  `type.S` (52 B `0x80028400`), `suspend.S` (532 B `0x8002a9b0`), and all five
  functions in `mmu.S` (closing the 4 missing `.ARM.exidx` entries), and
  removes the relocated `standby_gic_cpuif_disable` and
  `standby_system_suspend_hook` definitions from `cpu_suspend.S` and
  `system_suspend.c`.

With patches 0001–0032 applied, the carrier builds cleanly and
deterministically (zero reference bytes read during compilation/linking, **0
compiler warnings** under `WARNS=3`) to **300,248 bytes** (stock 300,248 bytes,
**0-byte delta**):

- **TA public key**: the stock binary uses the standard upstream OP-TEE
  development key (`keys/default_ta.pem`, exponent `65537` at `0x39c64`,
  256-byte RSA modulus identical byte-for-byte to stock). No proprietary
  factory TA signing key is missing.
- **Version / timestamp metadata**: the default build preserves the honest
  `3.7.0-reforge-reconstruction` version string, `TEE_IMPL_GIT_SHA1=0x0`, `#1`,
  and `SOURCE_DATE_EPOCH=1571399438`. Setting opt-in `OPTEE_STOCK_METADATA=1`
  selects `TEE_IMPL_VERSION=53fe17e2-dirty`, `TEE_IMPL_GIT_SHA1=0x53fe17e2`,
  `SOURCE_DATE_EPOCH=1645174491`, and build count `#6`, reproducing the stock
  banner `53fe17e2-dirty (gcc version 5.3.1 20160412 (Linaro GCC 5.3-2016.05))
  #6 Fri Feb 18 08:54:51 UTC 2022 arm` byte-for-byte (and moving
  `tee_entry_get_os_revision` into the 4-byte-aligned literal-pool group so
  all first 240 functions `0x41b02000..0x41b108dc` land at exact stock VAs).
- **Layout & `.ARM.exidx`**: `.rodata` (`0x41b34000`, `ldelf` at `0x348c4`)
  and `.data` (`0x41b49000`, `0x4d8` B, **0 non-pointer word diffs**) remain on
  exact stock page boundaries; the embedded 16-KiB standby wrapper
  `0x4000..0x7fff` has **0 differing bytes**; and `.ARM.exidx` reaches
  **1,215 / 1,229** matched `(size, unwind)` entries in default mode and
  **1,217 / 1,229** with `OPTEE_STOCK_METADATA=1` (1,227 candidate entries).
  The remaining 12 unmatched stock entries in `OPTEE_STOCK_METADATA=1` mode are
  `__tee_entry_fast` (724 B vs 756 B switch-tree shape), the 20 B `.text` tail
  padding delta (`0x41b33986` vs `0x41b3399a`), and 10 entries inside/adjacent
  to `vendor-ce-sid` and `sunxi_utils.c` (`smc_get_drm_size`,
  `sunxi_keybox_store`, `sid_read_key`, `sunxi_hash_install`/`sunxi_dump`
  order, `secure_object_down` EXTAB, `sunxi_efuse_read_key`, and
  `tee_otp_get_die_id`/`tee_otp_get_hw_unique_key` placement).

## Wave 6: Closing `.ARM.exidx` to 1,226 / 1,229, `.bss` end, and `.rodata` drift (`0033`–`0034`)

- **`0033-source-entry-fast-main-otp-and-submk-order.patch`**:
  - Moves the Allwinner fast-SMC helper functions in
    `core/arch/arm/tee/entry_fast.c` below `tee_entry_exchange_capabilities` so
    its `DMSG` `__LINE__` matches stock (`125`), separates the `0xb2000211`/
    `0xb2000212` and `0xb2000218`/`0xb2000219` switch cases, and orders the
    vendor cases to match stock's exact `756`-byte (`0x2f4`) `__tee_entry_fast`
    dispatch tree.
  - Moves `tee_otp_get_die_id` (52 B) and `tee_otp_get_hw_unique_key` (36 B)
    into `core/arch/arm/plat-sun8iw20p1/main.c` between
    `main_secondary_init_gic` and `generic_boot_get_handlers`.
  - Splits `sunxi_dump.c` (after `sunxi_hash.c`), `sunxi_smc_drm_info.c`
    (`smc_get_drm_addr`/`smc_get_drm_size` before `smc_asm.S`), and
    `sunxi_smc_ops.c` (`smc_master_enable`..`smc_ops_dispatch` after
    `smc_asm.S`) in `core/drivers/sub.mk` so every driver function lands at its
    exact stock `.ARM.exidx` position.
- **`0034-source-driver-func-order.patch`** (post-copy, applied after copying
  `standby-host-src` and `vendor-ce-sid` sources):
  - Aligns `standby_host_configuration` to 4 bytes (`uint32_t [60]`, 240 B) in
    `standby_state.c`/`standby-state.h`, closing the `-240` B (`-0xf0`) `.bss`
    tail delta (`0x21c8` = exact stock `0x41b54efc`).
  - Moves `standby_cpu_get_core` (`get_core_pos`, 48 B) from `cpu_control.S` to
    the head of `cpu_suspend.S` and places shared assertion/format strings
    (`core/arch/arm/include/kernel/misc.h`,
    `thread_get_exceptions() & THREAD_EXCP_FOREIGN_INTR`, `cpu_resume:0x%x\n`)
    in `.rodata.str1.1` (`"aMS",%progbits,1`) so GNU `ld` merges them with the
    existing `.rodata` copies (eliminating 191 duplicate bytes).
  - Reorders `efuse_search_key_by_name` between `sid_read_key` and
    `sid_program_key` in `core/drivers/sunxi_efuse.c`, removes the relocated
    OTP getters and unused `sunxi_efuse_read_key` (now that
    `sunxi_ta_preprocess.c` calls `syscall_sunxi_efuse_read` directly), trims
    the split halves from `core/drivers/sunxi_hash.c` and
    `core/drivers/sunxi_smc_drm.c`, and preserves the four `sec mem [%d]`
    strings in `core/drivers/smc_asm.S`.

With patches `0001`–`0034` applied under `OPTEE_STOCK_METADATA=1`:
- **Size & warnings**: exact **300,248 B** (0-byte delta), **0 compiler
  warnings** under `WARNS=3`, deterministic dual clean builds (`cmp -s` exit 0).
- **Header (`0x0..0x4000`, 16,384 B)**: only **3 differing bytes** (`0x0104`
  TA pubkey modulus offset `-15` B in `.rodata`; `0x21b4` and `0x21bc` branch
  immediates off by `-4` B from `sunxi_keybox_store`). `.bss` end (`0x21c8` =
  `0x41b54efc`) and standby wrapper (`0x4000..0x7fff`, 16,384 B) have **0
  differing bytes**.
- **`.ARM.exidx` (`1,229 / 1,229` entries)**: **1,226 / 1,229** matched
  (**99.76%**). First 339 functions (`0x41b02000..0x41b13de4`, aside from the
  single `default_mobj_init`/`copy_in_params` internal swap in `entry_std.o`)
  land at `va_delta = 0`, and all remaining 888 functions
  (`0x41b14098..0x41b33996`) sit at a constant `va_delta = -4` B solely from
  `sunxi_keybox_store` (`692` vs `696` B).
- **Remaining root causes audited**:
  1. `sunxi_keybox_store` `-4` B (692 vs 696 B) + `entry_std.o`
     `default_mobj_init`/`copy_in_params` order swap + 3 near-exact vendor C
     functions (`tee_shm_phys_to_virt`, `sunxi_ta_preprocess`,
     `secure_object_down`).
  2. `.rodata` `-15` B drift (`0x41f33` vs `0x41f42`) and GCC 5.3.1
     `object_block_htab` `.rodata.__func__.XXXX` hash-bucket ordering:
     `lib/libutils/` (`0x45a00..0x45de0`, 992 B) and `libtomcrypt`
     (`0x420cb..0x45de0`, 15,637 B) are **100.00% byte-for-byte identical**
     once shifted, while TUs including `lib/libutee/include/tee_api_types.h`
     (`ldelf/main.c`, `ldelf/sys.c`, `ldelf/ta_elf.c`, `core/tee/tee_svc_cryp.c`)
     all exhibit an exact `+17` `DECL_UID` offset in stock (verified to reduce
     `ldelf` diffs from `2,635` to `0` across all of `main.c`/`sys.c`/`ta_elf.c`).

