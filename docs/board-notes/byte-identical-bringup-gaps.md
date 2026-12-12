# Byte-identical bring-up: remaining gaps

DSP status updated 2026-10-31; original baseline implementation was `2e5c7dd`.
**The complete captured
machine image and complete original boot chain are not yet reproducible byte
for byte from source.** This is the current gap ledger; the longer
[build/status record](stock-bringup-rebuild.md) contains recipes and history.
Reference offsets and hashes are in [the artifact manifest](stock-boot-artifacts.json).

“Identical” means complete-file byte equality, including metadata and padding.
A zero size delta, matching function shapes, a valid checksum or successful boot
does not establish that equality. Source reconstruction, source-build
repeatability, stock equality and hardware validation are separate claims.

The early-boot firmware gaps are G01–G05; G09 covers strict runtime source
closure, G10 covers factory MCU firmware, and G12 covers physical validation.
G06/G07/G11 additionally apply when claiming complete partitions, the captured
disk or original userspace. Updated ReForge userspace is intentionally a separate
target. G08 is the accepted kernel ELF/debug residual, not an open mismatch in
the explicitly patched delivery images.

## Verified results that are not open binary gaps

| Component | Established result | Boundary |
|---|---|---|
| `boot0` (primary & backup) | All 49,152 bytes match stock (`f9397c286a0faba8cf19d7583b8f508470ce5e2ea1e6c53621d77d9f9b66093e`) with opt-in `BOOT0_COMMIT_LABEL=5224261` across two clean builds. | Natural archive-only mode (`dcc60dce...`) remains default; `5224261` came from factory `boot0` and the original Git commit remains unrecovered. |
| 2023 primary & 2025 backup U-Boot | Both 966,656-byte builds match stock byte-for-byte: 2023 primary (`31aaa8a085b4985dafdad87d97637fcc1d35a300101295edfaf51c826ff53019`) and April 2025 backup (`b31940650d2072b403cd109b4def5e435abf1326f8fd1292d67c83d0898ecfe3`). | Both verified across two independent clean builds (`tools/build/build-stock-uboot.sh`). |
| Kernel, primary TOC, backup TOC & U-Boot control DTBs | All four recovered DTS builds match stock byte-for-byte, including `toc-backup.dts` (`9cc6dbe97217514628c34741d905224e75e28c0958745cc552cbe438fc7f1e04`). | LCD PWM7 kernel/backup-TOC trees and PWM6 primary TOC tree are deliberately distinct. |
| OP-TEE SRAM standby (`standby.bin` & 16-KiB wrapper) | All 8,400 standby bytes (`4b3d43d353d9419e107d556a2e4ded905ad658a59816ae0c18097b8b67decdca`) and all 16,384 wrapper bytes (`0x4000..0x7fff`) match stock. | Main OP-TEE carrier has **0-byte size delta** (`300,248` vs `300,248` B; **1,219/1,229** `.ARM.exidx` functions matched [99.2%], first 240 functions at exact stock VAs, `.rodata` `0x41b34000`, `ldelf` `0x348c4`, `.data` `0x41b49000` [`0x4d8` B, 0 non-pointer word diffs], upstream `default_ta.pem` TA key matches stock, 0 compiler warnings) under G02. |
| 36-MiB reserved + GPT area (`reserved-gpt.bin`) | All 37,748,736 bytes match stock (`e5ac1cabf2b26e2b942dc44eaa4cc34ebba589f0cc11ece2d70cf680c97dd868`) via declarative `tools/build/build-stock-reserved-gpt.py`. | Full source-only closure of embedded TOC1s awaits remaining OP-TEE carrier (G02). |
| Kernel delivery Image / zImage / uImage | All three delivery files match stock after the explicitly authorized 20-byte raw Image build-ID patch. | Natural `Image.source` and `vmlinux` remain unmodified. Original ELF/debug provenance is still open under G08. |
| Deployed flat RTL8821CU module | Complete 2,441,368-byte file matches stock, including naturally generated source-version/build-ID fields; SHA-256 `7c0a036726227752359556f8e109683d5ce836bb65ec64afd46bfb754d6afa69`. | This proves the selected flat module, not every module/firmware variant elsewhere in the rootfs. |
| Both environment partitions | Complete 1-MiB files match stock, including redundant-format flag, CRC, record order and padding. | Does not prove their placement inside a newly generated whole-disk image. |
| Complete DSP0 FreeRTOS ELF & 1-MiB `dsp0.part` | All 261,240 ELF bytes (`61ed4f199ca3b15f96c245a709282e1a4798b14d0f23a5e2930577487ebd20d1`) and all 1,048,576 bytes of `dsp0.part` (`3ce7c4ff5b9953986c63193acde1ca8783fe6a0a1ef12df9f8983cbdc018efb1`) match stock; two independent clean builds produce identical outputs. | On-hardware flashing remains separate (G12). [Recipe and proof](../../lab/dsp-rebrew/README.md#complete-byte-identical-dsp0-elf). |
| ReForge rootfs | Fresh source build and ARM QEMU integration pass, including live Moonraker API and source-built Mainsail. | Updated distribution, not stock rootfs equality; one full fresh build, not two-image reproducibility certification. |
| Optional Klipper 13 firmware | Two clean newlib/MCU closures reproduce all 12 packaged files; matching host package also builds. | Intentional v13 upgrade, not the factory MCU firmware. Same source-built compiler binaries were reused across the repeat-build test. |

The integrated Buildroot kernel uses GCC 15. The stock-identical kernel delivery
comes from the separate historical-toolchain recipe. These outputs have distinct
provenance even though the integrated device DTB now matches stock exactly.

## G01 — boot0 source label and derived checksum (CLOSED with explicit build-version input)

**Closed for byte-identical packaging (49,152 / 49,152 bytes match); original
Git commit remains unrecovered.** Two independent clean builds with opt-in
`BOOT0_COMMIT_LABEL=5224261` / `--commit-label 5224261` (reference-free 4-arg
mode in `tools/build/build-stock-boot0.sh`) produce SHA-256
`f9397c286a0faba8cf19d7583b8f508470ce5e2ea1e6c53621d77d9f9b66093e`, matching
factory `boot0.bin` byte-for-byte with regenerated additive checksum
`0x778af875`. Default archive-only mode (no label) is preserved and produces
SHA-256 `dcc60dce4700e9658f3f8c5d25ccdde1d5424b5cbeed16910ea1200779f45cc4`.

Provenance note: the local Tina SDK archive had no `brandy-2.0/spl/.git` and
public mirrors stripped Allwinner's internal Gerrit history. Label `5224261` is
explicitly supplied as a documented factory build-version input; the original
source commit remains unrecovered. See
[the boot0 recipe and source provenance](../../tools/build/README-stock-boot0.md).

## G02 — OP-TEE runtime, layout and original build inputs

**Standalone SRAM standby (8,400 B) and its 16-KiB carrier wrapper are 100%
byte-identical; main carrier matches exact stock size (`300,248` B, 0-byte
delta, 0 compiler warnings) with `1,219 / 1,229` (99.2%) `.ARM.exidx` functions
matched.** Original Allwinner carrier: 300,248 bytes, SHA-256
`7ccd7a54ae2142f68d6bac60e3e2b36ccbfa2ec677aa6ce84342cc6f1b821c99`. Current clean
source candidate (Stage 6, patches 0019–0032):
- **Size & determinism:** **300,248 bytes** (**0-byte size delta**), default
  SHA-256 `b5b422315b729792b889593af98609985a038339d8b9d116c04fa480e53fc92b`
  (`OPTEE_STOCK_METADATA=1` SHA-256
  `31cf07dbae4f72ab78bf54baadc74ed8f1656addc7e7f2434e10eb932f41f566`), **0
  compiler warnings** under `WARNS=3`, dual clean builds `cmp -s` exit 0.
- **Exact sections & metadata:** `.rodata` at `0x41b34000`, `ldelf` at `0x348c4`,
  `.data` at `0x41b49000` (`0x4d8` B, **0 non-pointer word diffs**), 16-KiB
  standby wrapper (`0x4000..0x7fff`) **0 differing bytes**, TA RSA public key
  (`0x39c64`) 100% byte-identical to upstream `keys/default_ta.pem`, and
  opt-in `OPTEE_STOCK_METADATA=1` reproduces the exact stock version banner
  (`53fe17e2-dirty #6 Fri Feb 18 08:54:51 UTC 2022`).
- **Functions:** **1,217 / 1,229** default (**1,219 / 1,229** with
  `OPTEE_STOCK_METADATA=1`), with the first 240 functions (`0x41b02000..0x41b108dc`)
  at exact stock VAs; `vendor-ce-sid/` **46/49 exact** (`sunxi_efuse.c` 13/13,
  `sunxi_ce.c` 9/9, `sunxi_can*.c` 9/9, `sunxi_hash.c` 3/3; `.data` 688/688 B
  exact) and `sunxi_utils.c` **4/5 exact**. Only 4 near-exact pure-C functions
  (`tee_shm_phys_to_virt` 19 diffs, `sunxi_ta_preprocess` 81 diffs,
  `secure_object_down` 94 hw diffs, `sunxi_keybox_store` 688/696 B) and 10
  remaining `.ARM.exidx` entries (`__tee_entry_fast` 724 vs 756 B + adjacent
  vendor entries) remain before 100% whole-file byte identity.

Remaining work:

- **Standalone SRAM standby program (CLOSED — 100% byte-identical):** original carrier offsets `0x4000..0x60cf`
  contain an 8,400-byte independently linked initialized image for SRAM address
  `0x20000`. Its 240-byte parameter header precedes ARM entry at `0x200f0`.
  All initialized code/data build from reconstructed C/ARM source plus the
  published division runtime. The [source recipe](../../tools/build/build-stock-optee-standby.sh)
  now reproduces **all 8,400 bytes 100% byte-identically** (SHA-256
  `4b3d43d353d9419e107d556a2e4ded905ad658a59816ae0c18097b8b67decdca`, zero size delta,
  zero differing bytes, independently verified across two clean builds;
  `standby.elf` SHA-256 `cd994954b2d2af2851a5bddd5aff79932b29fe7c38c723741978c5cd5bc0716b`).
  The earlier 16-byte BSS gap (444 vs 460 bytes) is closed by Allwinner's authentic
  `mctl_standby` declaration `static unsigned int reg[110];` (440 bytes, `0x1b8`),
  bumped from `reg[100]` (400 bytes in D1 `sun20iw1p1` `mctl_standby-sun8iw20.S` from
  `cc-t113/lichee_brandy-2.0_opensbi`) when `reg[100..105]` were added on `sun8iw20p1`
  and directly confirmed by DWARF debug info (`DW_AT_name: reg`, `DW_AT_upper_bound: 109`,
  size `0x1b8`) in Allwinner's `mctl_standby-sun300iw1p1.c`
  (`sam-yangjj/tina-v821-v1.3-rtos` `libdram_standby.a`). The `cc-t113` `sunxi-standby`
  tree also confirms the inclusive BSS clear loop (`while (tmp_ptr <= (char *)&__bss_end)`)
  and 12-byte `standby_twi.c` BSS (`TwiClkRegBak`, `TwiCtlRegBak`, `twi_reg`).
  With `standby_dram_state[110]` in `vendor/optee/standby-src/dram-state.{c,h}`,
  every BSS symbol matches stock exactly (`0x220d0` saved SP, `0x220d4` DRAM state,
  `0x2228c` clock auxiliary word, `0x22290` TWI state, `0x2229c` `__bss_end`).
  Exact hashes and provenance are in the [complete-image proof](stock-optee-standby-full-proof.json).
  The 240-byte initialized parameter area matches all bytes. Its DRAM prefix
  follows the BSP type; some extension meanings and original debug names remain
  unknown. Both copied-source builds reproduce every object and the ELF/bin,
  and the strict checker rejects byte or trailing-length mismatches.
  ARM tests exercise snapshot/write/restore behavior in four virtual MMIO banks,
  prior clock/TWI/register/regulator paths and real source division/stack helpers.
  Entry, privileged CP15/WFI, PLL lock and full DRAM resume execution remain
  untested. The source SRAM image is embedded in the main secure-OS
  carrier through a source assembly wrapper (`0008-source-standby-wrapper.patch`).
  Its 12 ARM NOPs arise from 256-byte alignment, followed by zero alignment to the
  16 KiB boundary. All 7,984 alignment-tail bytes already matched stock, so the
  **entire 16,384-byte standby wrapper (`0x4000..0x7fff`) in `optee.bin` is now
  100% byte-identical to stock**; no stock executable bytes are used as build inputs.
  Two independent source builds produce identical `optee.bin` and `tee.bin`. Their
  debug ELFs differ; every allocated section's content and attributes (excluding
  file offset) match between builds.
  The stock caller's SRAM copy and entry sequence is identified, but its service
  bindings/resume integration are unfinished. Whole carrier equality remains
  false. No physical suspend/resume test ran.
  [Wrapper proof](stock-optee-standby-wrapper-proof.json) records hashes,
  section-level repeat checks and the unnormalized stock comparison.
  [Source history](../../vendor/optee/standby-src/README.md) retains the
  instruction/data/relocation proofs and limitations.
- **Vendor services:** the 172-byte hash-list installer is now reconstructed as
  readable Thumb source with genuine symbolic relocations. All bytes outside its
  eleven real relocation fields match the original, and its unwind descriptor
  also matches. ARM QEMU verifies copying, count/log updates, allocation failure
  and zero entries. The 400-byte SMC routine is also reconstructed, including
  its real MMIO constants, twelve symbolic relocation fields and exact unwind
  descriptor. QEMU verifies region selection, split/rounded mappings, 64-bit
  offsets and exhaustion against a simulated register bank.
  The 336-byte hardware-identification routine is now source-built with its
  original XOR data, return paths and `CANTUNWIND` policy. Fifteen QEMU cases
  preserve original acceptance/rejection, diagnostics and edge behavior.
  Remaining service integration still requires complete instruction/data
  verification, especially SRAM standby and its callers.
  The suspend caller's five host cache/MMU helpers now have retained Thumb
  source: 198 bytes, with all 190 non-external-call bytes matching directly
  under an independent test link. Two external `dcache_op_all` call fields
  are genuine relocations. Its 20-byte upstream entry body matches stock.
  Six QEMU cases execute the real delay; privileged paths remain unexecuted.
  The caller invokes D-cache disable before SRAM, then MMU enable followed by
  MMU disable on return; this observed order is retained for further caller
  reconstruction, not silently rearranged. [Host helper proof](stock-optee-host-mmu-proof.json)
  records addresses, source hash, relocation checks and execution limits.
  The 532-byte suspend caller now also has retained source, with all 380 bytes
  outside its 38 genuine call/data relocations matching. Ten QEMU cases verify
  parameter/header/wrapper copies, twelve diagnostics and entry/return order
  using explicit test substitutes for the SRAM program and privileged services.
  This does not exercise actual DRAM or CP15 behavior. Resume/configuration
  recovery and production wiring are still open.
  [Caller evidence](stock-optee-host-suspend-proof.json) records the boundary.
  The 52-byte standby-type reader is now source-built too: 36 bytes match
  outside four genuine relocations. All 1,024 tested flag combinations confirm
  only request bit 3 selects audio standby, with its original diagnostic and
  no request mutation. The ten caller cases now use this actual reader.
  [Type-reader proof](stock-optee-host-type-proof.json) also identifies the
  resume pointer as an ARM branch to the separate routine at `0x41b0c52c`;
  the request producer remains unfinished. The ARM resume vector and 156-byte
  reset-style routine now have retained source: all 100 bytes outside fourteen
  genuine body relocations match stock. Independent linking checks every ARM,
  Thumb and conditional-park target. All three setup bodies are now identified/reconstructed;
  no empty implementations are supplied. Four upstream helper bodies (92 bytes)
  match stock directly and can be reused. Restoring stock `TTBCR_N_VALUE=5`
  (upstream uses 7) reduces `core_init_mmu_regs` raw differences from 31 to 11.
  Outside its six genuine relocation fields only the panic-line immediate
  differs: stock 253 versus upstream 249. No line-number override is applied.
  This restores the 128 MiB TTBR0 split and 512-byte per-thread user L1 tables.
  [MMU split proof](stock-optee-mmu-split-proof.json) records two matching
  deployable builds and the whole-carrier comparison, which still fails.
  [Resume evidence](stock-optee-host-resume-proof.json) records each binding
  comparison. This path has not executed; full service integration remains open.
  Two vendor calls are now identified as `plat_cpu_reset_late` and `console_init`.
  The late-reset hook has 232 retained source bytes; all 196 bytes outside nine
  real relocations match, including a matching compact unwind descriptor.
  It is integrated as a strong platform hook, replacing the upstream weak
  default; the primary reset path calls the real implementation. Existing
  console C source is reused, with 128 host test cases for UART selection,
  diagnostic arguments and registration. Its instruction shape is not yet
  identical. Primary resume source is now recovered; full suspend dispatch remains open.
  [Late reset and console evidence](stock-optee-late-reset-proof.json) records
  two clean deployable repeats and the exact execution/identity limits.
  The final call is `generic_boot_resume_primary`, established by its own
  diagnostic (the earlier secondary-init description was incorrect). Its
  84-byte unit matches all 44 bytes outside ten genuine relocations; unwind
  policy also matches. Sixteen QEMU cases exercise its instructions with an
  explicit NSACR model and thread/monitor/GIC recorders, preserving other bits,
  call order, diagnostic arguments and return. Two return-only hook bodies
  match their original two-byte instructions; original hook names are unknown.
  [Primary-resume evidence](stock-optee-resume-primary-proof.json) also records
  operation `0xb2000214`, whose dispatcher case supplies the saved resume entry.
  That producer and dispatcher are not yet reconstructed or wired into the
  carrier. No privileged hardware resume execution is claimed.
  Enabling the observed secondary-boot/PSCI input combination recovers four
  original functions directly from unmodified upstream source: core release,
  core entry lookup, standard SMC dispatch and PSCI dispatch. Their 330 bytes
  match outside 23 real relocation fields (238 other bytes). No spin-table
  source write was manually removed; the compiler eliminates it naturally
  when PSCI removes its last reader. Two clean builds repeat deployable bytes.
  [Secondary boot proof](stock-optee-secondary-boot-proof.json) records each
  relocation and all thirteen PSCI target bindings. One carrier override
  remains different from stock: system suspend, whose recovered wrapper still needs integration. They are not complete
  platform implementations yet; no physical secondary/power action ran.
  PSCI version and feature reporting now have C platform overrides. All 42
  instruction bytes match stock directly, without normalization or relocation
  exclusions, as do their unwind descriptors. The original response is PSCI
  1.0 and only four advertised IDs (VERSION, SYSTEM_RESET, FEATURES and
  SYSTEM_SUSPEND). QEMU checks 262,148 function IDs and the version response.
  [Identification proof](stock-optee-psci-identification-proof.json) records
  exact function hashes and two clean deployable repeats. The advertised
  power operations are still among the unresolved implementations.
  The `psci_system_suspend` wrapper is now retained C source. Its 28-byte unit
  matches all 16 bytes outside three real relocations and has the original
  unwind descriptor. Production headers confirm the monitor return-field ABI.
  Ten composed QEMU cases run wrapper → actual caller → actual type reader,
  with test-only privileged/SRAM services. Both saved resume fields are updated
  before standby; only `mon_lr` changes in the monitor context. The observed
  two-byte return-only hook is retained exactly. [System-suspend proof](stock-optee-system-suspend-proof.json)
  records the checks. This wrapper is not linked into the carrier yet: runtime
  configuration and dispatch remain incomplete. No PSCI override body remains unrecovered, but one carrier override remains unfinished including
  this wrapper's integration. No hardware suspend was attempted.
  CPU-on and affinity-info now have retained Thumb source, together with their
  outlined current-core query. The three units total 252 bytes; all 172 bytes
  outside twenty genuine relocations match stock. Both compact unwind
  descriptors and the twelve-byte current-core unwind payload match. QEMU
  passes 1,024 CPU-on, 6,288 affinity and one assertion case using private
  register banks. Tests preserve the low-byte CPU-ID check, ignored affinity
  level, ARM shift edges and the affinity query's control-bit side effect.
  [CPU-control proof](stock-optee-cpu-control-proof.json) records those exact
  limits. Both base producers are now verified in original `plat_init`:
  `cpucfg_base` maps `0x09010000`, and `rtc_base` maps `0x07000400`.
  Existing source initializes both identically; patch 0013 links the two strong
  overrides into the carrier. It also reuses the upstream 24-byte context setter,
  matching outside its sole real pointer relocation. Two clean builds repeat
  deployable bytes and the full unit suite passes. CPU suspend
  still needs source recovery; system-suspend/full dispatcher
  integration also remains open.
  The watchdog reset override is now linked too: its 32-byte text/literal unit
  matches all 28 bytes outside one real mapper-call relocation, and the
  twelve-byte unwind payload matches. The source already registers the original
  `0x07020800` IO region. Four QEMU cases check the original two writes and
  non-returning wait loop against private register banks, with signal-based
  loop termination. [Reset proof](stock-optee-system-reset-proof.json) records
  two clean deployable repeats and strict whole-carrier failure. No physical
  watchdog, host or printer reset ran. Remaining PSCI source recovery is CPU
  suspend; system-suspend and full standby/dispatcher wiring remain open.
  CPU-off is now linked as a strong override. Its 60-byte unit matches all
  36 bytes outside six genuine relocations; unwind metadata matches. It reuses
  unchanged upstream cache-shutdown (52 bytes, three relocations) and SMP-disable
  (20 bytes, no relocations) helpers. All other helper bytes match stock.
  Five invalid-core cases and four terminal CPU1 cases pass under QEMU with
  explicit cache/mask providers and signal-based wait termination.
  [CPU-off proof](stock-optee-cpu-off-proof.json) records two clean deployable
  repeats and the remaining whole-carrier mismatch. No physical CPU-off ran.
  CPU suspend is now a strong linked override too. Its 204-byte unit matches
  all 152 bytes outside thirteen real relocations, and its compact unwind
  descriptor matches. The associated 14-byte GIC-disable helper matches all
  instruction bytes directly. Ten rejected-state and eight terminal-path QEMU
  cases check both cores, all four affinity levels, RTC/GIC state and original
  call ordering using private register banks and explicit service models.
  [CPU-suspend proof](stock-optee-cpu-suspend-proof.json) records two clean
  deployable repeats. All eight platform PSCI override bodies are now retained
  source; seven are linked, while the system-suspend wrapper still needs full
  configuration/standby/dispatcher integration. Whole-image identity and
  physical suspend/resume remain unproven.
  The OEM ARISC wake handler is now source-linked through the fast dispatcher.
  Its 200-byte unit matches all 180 bytes outside five real relocations;
  its unwind record and original 16-byte settings initializer also match.
  The complete 1,024-IRQ bitmap is restored, including IRQ 35 selecting audio
  standby. The stock thread-count query establishes four threads, now restored
  as a real configuration input. The compiled dispatcher passes the wake
  domain replay and four-thread query under QEMU.
  [ARISC proof](stock-optee-arisc-wakeup-proof.json) records clean deployable
  repeats. The separate voltage/configuration buffer producer remains missing.
  The generic copy command `0xb2000213` maps both addresses through
  `phys_to_virt_io`, which searches secure/nonsecure IO regions; it does not
  establish a general secure-BSS writer. The mapper matches 28 bytes outside
  four call relocations. No direct ARM B/BL callers of the two kernel copy/
  resume wrappers occur in the verified kernel text; indirect callers and
  other images remain unchecked. [Producer investigation](stock-optee-config-producer-proof.json)
  records this limit. The configuration allocation extent remains unproven.
  Exact complete linked instruction/data comparison remains necessary.
  [Installer evidence](stock-optee-hash-installer-proof.json) and
  [SMC evidence](stock-optee-smc-proof.json) and
  [hardware-policy evidence](stock-optee-hardware-policy-proof.json) record the boundaries.
- **Complete core correspondence:** the pre-installer baseline mapped 913
  source/original functions covering 125,412 bytes, including normalized matches checked
  against 2,541 known-callee/string constraints with no contradictions. These
  partial mappings are not whole-program equality; the complete correspondence
  graph has not been regenerated after these service reconstructions. Unmatched MMU, TA/syscall,
  thread and vendor code still needs explanation.
  A fresh object-section comparison identifies 17 sections (2,860 bytes)
  whose sole remaining nonrelocation difference is one byte in a MOV/MOVW
  immediate. For example `tee_mmu_map_param` has 557 versus 558 and
  `copy_in_params` has 51 versus 52. These remain actual differences;
  source-line/build metadata overrides are not applied.
  [Immediate comparison](stock-optee-core-immediates-proof.json) records each
  section, real relocation fields and full decoded instruction. It does not
  certify relocation targets or original function boundaries. Larger unmatched
  core routines remain separate source/configuration work.
  The [target audit](stock-optee-core-targets-proof.json) checks 135 relocation
  targets: 55 direct callee bodies match outside their own relocations and 50
  strings match. It rejects the initial apparent `core_mmu_get_entry` mapping
  at `0x41b0d630` (actually the setter), then locates the real getter at
  `0x41b0d700` by its function-name string. All three getter callee bodies and
  all three strings match. Its stock assertion line 1363 versus source 1322
  has the same +41 shift as the setter. The single immediate-byte difference
  remains; original source edits must explain it. Nine other callee bodies
  differ, eleven definitions are ambiguous/missing and ten data targets remain
  unresolved. The regression checks both the correct identity and rejected
  lookalike. No production build inputs changed.
  Runtime memory-bound inputs are now restored in `core_pbuf_is`: core RAM
  spans 512 KiB, TA bounds use `tee_mm_sec_ddr.lo/hi`, and shared-memory bounds
  use the runtime shared-memory globals. All 164 bytes outside sixteen real
  relocation fields match the original 228-byte section. QEMU executes the
  production core function and buffer helper across 19,280 range samples,
  checks both sides of the core upper bound and empty/unknown attributes.
  The enum is taken verbatim from the production header. Two clean builds
  repeat deployable bytes and the full unit suite passes. The core VA size
  input also affects derived generic RAM layout; full map ordering and runtime
  integration still require comparison. [Memory-bounds proof](stock-optee-memory-bounds-proof.json)
  records the exact limits; no hardware memory mappings were changed.
- **Layout and integration:** all 16 recovered physical-map records match their
  names, types, addresses and lengths, but record order is not certified. The
  first 8,192 header bytes match except three genuine link-derived public-key
  offset words; those offsets follow the candidate's different symbol addresses.
  They must converge through correct code/data layout, not forced addresses.
- **Original provenance:** vendor revision `553fe17e2-dirty`, its dirty changes,
  build number 6 and February 18, 2022 build inputs have not been recovered.
  The recipe deliberately identifies itself as `3.7.0-reforge-reconstruction`.

The typed vendor header, 48-byte early reset routine, actual UART console,
log level 3 and physical mappings are now source-built. Twelve platform/helper
bodies, totalling 1,528 bytes, match outside genuine relocation fields. The other
eleven platform objects remain byte-identical after debug removal across the
hardware-policy change.
The candidate remains **research-only and not a verified deployable secure OS**.

A differential `-O2` core build approached the original size but lost 579
previous function matches / 67,018 matched bytes and gained none. It was rejected;
current `-Os` is retained. Current small-code crypto and memory permissions have
positive instruction/table evidence. Further blind option/size tuning is not a
substitute for missing-code recovery.

**To close:** compile the recovered standalone SRAM program, vendor services and
remaining authentic configuration/source changes; reproduce the carrier and
compare every byte with no permitted exceptions. See [the OP-TEE recipe](../../vendor/optee/stock-patches/README.md).

## G03 — DSP0 firmware and 1-MiB `dsp0.part` partition (CLOSED)

**Closed: both the 261,240-byte DSP0 ELF and the full 1,048,576-byte `dsp0.part`
flash partition now reproduce 100% byte-identically from source.** U-Boot loads
this firmware from p5.

- **Verified complete ELF:** 261,240 bytes, SHA-256
  `61ed4f199ca3b15f96c245a709282e1a4798b14d0f23a5e2930577487ebd20d1`.
  Recorded source version: `sun8iw20_fpga_v0.5.0-37-gfb1fe0d`. Reconstructed
  from pristine `pdscomp/oc-freertos-dsp-xt` commit
  `91148809209fa0d5eb4591273fd08233cf9cc48f` + `cohort-candidate.config` +
  `stock-dsp.patch` via Rebrew's `run_toolchain` and XCC 14.04
  (`reforge/xtensa-xcc:14.04-ri2020.4-aw_axi_cfg0`), stripped with `xt-strip`,
  and packed with upstream `freertos/pack/dsp_pack.c`.
- **Verified complete 1-MiB partition (`dsp0.part`):** 1,048,576 bytes, SHA-256
  `3ce7c4ff5b9953986c63193acde1ca8783fe6a0a1ef12df9f8983cbdc018efb1`. The 392
  non-zero tail bytes at `0x3fc78..0x3fe00` are exact stale bytes from 64 KiB
  earlier (`dsp0.elf[0x2fc78:0x2fe00]`) left by an unzeroed 64-KiB flash-writer
  buffer written out to a 512-byte sector boundary (`0x3fe00`), followed by
  zeroes through 1 MiB. Two independent clean builds (the second with no
  reference input) produce byte-identical `dsp0.elf` and `dsp0.part`; twelve
  controls reject 1-byte flips across key sections, the partition tail, and
  truncation. See the
  [full DSP recipe](../../lab/dsp-rebrew/README.md#complete-byte-identical-dsp0-elf),
  [patch](../../lab/dsp-rebrew/stock-dsp.patch), and
  [proof](../../lab/dsp-rebrew/dsp-proof.json).
- **Earlier component milestone (retained):** the stock-retained FreeRTOS C core
  and `heap_4` (58 functions, 10,305 initialized bytes, 263,152 BSS bytes) also
  remains verified independently via the
  [sealed kernel recipe](../../lab/dsp-rebrew/README.md#complete-kernel-c-component),
  [layout/input pins](../../lab/dsp-rebrew/kernel-layout.json),
  [proof](../../lab/dsp-rebrew/kernel-proof.json), and
  [version evidence](../../lab/dsp-rebrew/freertos-version-proof.json).
- A separate, earlier externally produced 257,240-byte candidate remains a
  historical [static comparison](stock-dsp-static-comparison-proof.json). No DSP
  firmware was flashed or tested on hardware (covered by G12).

## G04 — 2025 backup U-Boot and backup TOC DTB (CLOSED)

**Closed: both the April 18, 2025 backup U-Boot (`2018.05-g2a24076-dirty`) and
the backup TOC DTB now reproduce 100% byte-identically from source.**

- **2025 backup U-Boot:** `tools/build/build-stock-uboot.sh` (with
  `tools/build/patches/stock-uboot-2025-backup.patch`) reproduces all **966,656
  bytes** across two independent clean builds (`cmp` exit 0), matching factory
  `u-boot-backup.bin` SHA-256
  `b31940650d2072b403cd109b4def5e435abf1326f8fd1292d67c83d0898ecfe3` (0 differing
  bytes), while preserving 100% byte-identical 2023 primary U-Boot
  (`31aaa8a0...`).
- **Backup TOC DTB:** `br-external/board/reforge/stock/toc-backup.dts` (PWM7,
  padded to 59,392 bytes) reproduces SHA-256
  `9cc6dbe97217514628c34741d905224e75e28c0958745cc552cbe438fc7f1e04` (0
  differing bytes).

## G05 — complete primary/backup TOC packaging

**Container format, primary/backup U-Boot, and primary/backup DTBs are all 100%
byte-identical from source; only OP-TEE carrier closure (G02) remains.**
The source [TOC1 packer](../../tools/build/pack-stock-toc1.py) reproduces both
1,343,488-byte containers byte-for-byte using our source-built 2023/2025 U-Boot
and primary/backup DTBs (with reference OP-TEE only until G02 closes):

- Primary: 1,343,488 bytes, SHA-256
  `9345c28b17c90b994e7688bf611ca275b5be230ce6e9a0e9e74b8c7983f1bc07`.
- Golden backup: 1,343,488 bytes, SHA-256
  `8f6d733683e8e3bba479584983002be88fca56de01b08b4ddc8f0d84a9664849`.

**To close:** complete the remaining −8,928-byte OP-TEE carrier gap (G02) and
feed that source-built `optee.bin` into `pack-stock-toc1.py`. See
[the recipe](../../tools/build/README-stock-toc1.md).

## G06 — boot-resource FAT filesystem and inactive Android carrier

**100% active FAT16 structure and payload match verified; remaining 1,175,863
differing bytes are forensically confirmed unrecoverable machine-runtime
residuals.**

`tools/build/build-stock-boot-resource.py` implements Allwinner `fsbuild` FAT16
(`tot32=262144`, `vol_lab="Volumn"`, 2× 256-sector FATs, 4 sectors/cluster,
35,264,512 bytes). Across two independent clean builds in `--stock-layout` mode
audited against factory `boot-resource.part`, there are **0 differing bytes**
across the BPB, FAT1, FAT2, all active root entries `0..22`, trailing root
entries, `wavefile/` & `bat/` subdirs, and all 26 active file payloads
(20,261,769 bytes). All 1,175,863 differing bytes are strictly unrecoverable
historical/runtime residuals: deleted root entry `[23]` (`\xe5OOT    BMP`, 20 B),
`uImage` cluster 2883 slack (512 B), `lcd_compatible_index.txt` cluster 2911
slack (1,879 B of leaked live U-Boot DRAM heap/stack with `0x4486xxxx` pointers
and `[mmc`/`sunxi-mmc0` logs), and 626 unallocated clusters (1,173,452 B of
deleted BMP remnants). The inactive p4 Android `boot.img` remains separate.

## G07 — GPT, reserved areas and whole captured disk

**The entire 36-MiB reserved + GPT disk prefix (`reserved-gpt.bin`, 37,748,736
bytes) now reproduces 100% byte-identically.**

`tools/build/build-stock-reserved-gpt.py` reconstructs all 7 non-zero regions
across the 36 MiB prefix (protective MBR, primary GPT header with Allwinner
`reserved1=1` and computed CRC32s, 7 GPT entries, `boot0` primary @ `0x2000` &
backup @ `0x20000`, Allwinner `sdmmc_arg` `MMC_PRIV_INFO` 124-B record @ LBA
24504 with computed byte-sum `0x399c`, `sunxi-package` @ `0xc00000` & backup @
`0x1004000`, and 20-MiB `SUNXI_MMC_LOGICAL_OFFSET` MBR+GPT mirror @
`0x01400000`). Two independent clean builds match factory `reserved-gpt.bin`
byte-for-byte: SHA-256
`e5ac1cabf2b26e2b942dc44eaa4cc34ebba589f0cc11ece2d70cf680c97dd868`.

The original rootfs (`p6`) and UDISK (`p7`) ext4 filesystem snapshots
(allocation, timestamps, journals, logs, and user state) remain outside
source-only whole-disk equality.

## G08 — accepted kernel ELF/debug provenance residual

Natural raw Image differs in exactly 20 build-ID bytes at `0xacc154..0xacc167`;
all other raw bytes match. Its size delta is zero. The user-authorized patch
closes the delivery Image/zImage/uImage comparison, and the script verifies the
whole resulting Image hash before writing a new output.

This does **not** recover the original unstripped/pre-sort ELF. Original debug
sections, complete symbol/string tables, some compiler/assembler path/input
provenance and original ELF ordering are unavailable. The GNU build-ID algorithm
is understood and independently modelled; the unavailable original hash inputs
remain the gap. Further input-matrix/header tests have not produced the natural
stock ID.

**To close natural ELF identity:** obtain the original full ELF or recover all
original source/compiler/assembler/debug inputs and naturally reproduce it.
This residual is accepted for delivered kernel bring-up, not silently waived for
other components. See the detailed [kernel evidence record](stock-bringup-rebuild.md).

## G09 — historical toolchain/runtime source closure

Historical Linaro compiler binaries are pinned external build tools; their own
clean source bootstraps and cross-host repeatability have not been demonstrated.

**Boot0's concrete target-runtime dependency was closed on 2026-10-28.** The
three routines previously linked from distributed `libgcc.a` (`_udivsi3`,
`_divsi3`, `_dvmd_lnx`) now compile from retained, unmodified GNU ARM source.
All 1,332 text bytes match, and relinking preserves every byte of the previous
34,592-byte raw / 49,152-byte packed source candidate. The recipe links only the
new three-object archive, not compiler-provided target code. The private opaque
DRAM archive also remains excluded.
After restoring and hash-checking GCC 4.6.3, a complete clean source-archive
recipe run also reproduces the same candidate. Its link uses only the newly
compiled runtime archive; the unchanged eleven G01 provenance bytes still fail
the strict stock comparison.
See [source provenance](../../vendor/runtime/gcc-7.2.0-arm/README.md) and
[comparison evidence](stock-boot0-runtime-proof.json).

**Additional selected-runtime checks on 2026-10-28:** primary U-Boot's link map
selects only three members of its source-built `arch/arm/lib/lib.a`, with no
compiler-distributed archive members. A fresh OP-TEE core selects 193 members
from its own newly built archives; the compiler's `libgcc.a` is listed as an
input but contributes no selected member. OP-TEE implements its AEABI helpers
in source. [Audit evidence](stock-runtime-link-audit.json) records map hashes and
scope. Two clean OP-TEE builds inside/outside Reforge also reproduce the previous
candidate after bounding Git discovery; unrelated Reforge revisions can no
longer contaminate the exported-source OS revision response.

**Remaining audit:** a cross-stage audit confirmed 5/6 stages are target-runtime
source-closed (`boot0`, `u-boot`, `kernel`, `rtl8821cu`, and `optee` core +
`optee-standby`), while `dsp0` still links Cadence XCC 14.04 prebuilt target
archives (`libc.a`, `libm.a`, `libxtutil.a`, `libhal.a`, `libgcc.a`, LSP crt/xtos)
without retaining `dsp0.map`. A compiler executable bootstrap is a separate claim
from application/runtime source closure; neither the boot0 result nor the newer
Klipper13 compiler/newlib source builds certifies all historical tools. G01's
source-label/checksum mismatch is unchanged.

## G10 — factory MCU applications and retained IAP

The optional v13 source/repeatability result does not reproduce factory firmware:

| Factory artifact | Size | SHA-256 |
|---|---:|---|
| Mainboard-20230831.bin | 38,812 | `8b5d42a78de773c105bc037a49bf0fb5e4d30dcd378d1709b4e3ace7fac8dd3a` |
| Eboard-20231012.hex (OTA reference) | 94,590 | `c8621a4279770d1c13e0e32c17d608979536bc4eb3f4516443d15c13dd65bcac` |
| Decoded Eboard application | 33,608 | `fd56bf0baa636e254a5db4124b95f5416e9b6dbae54472a4d0a17b0d6979b3a8` |

Both identify strings give `?-20230317_182329-ubuntu20-virtual-machine`, with no
recoverable Git commit, GCC 9.2.1 and binutils 2.34. Their 144-MHz clock and
`0x20020000` initial stack pointer are N32-like despite the `stm32f103xe` label;
the public unmodified v0.11 STM32 selections do not explain these inputs.
The Eboard application starts at `0x08010000`; the retained first 64-KiB IAP is
absent from that application HEX and its source/build identity is unresolved.
The userspace `eboard_run` launcher is not that bootloader. A separate stock
`mcu.img` asset is a pixel image, not MCU executable firmware.

**To close:** recover the original N32-aware source/configuration/toolchain inputs
and reproduce both factory applications; separately identify/capture and source
rebuild the retained IAP. Forensic audit across all 27 stock OTA archives confirmed
the target is **Nationstech N32G455** (Cortex-M4F, FPU enabled, 144 MHz) compiled
outside Klipper's `Makefile` in an unpublished out-of-tree Nationstech N32G45x
StdPeriph SDK project (`newlib-nano`, `-mfpu=fpv4-sp-d16 -mfloat-abi=softfp`,
no `-flto`) reusing a single 2023-03-17 generated `compile_time_request.c`, with
unpublished proprietary Mainboard UART/DMA/float loadcell+TVOC spoofing code and
the Eboard 64-KiB IAP absent from all 27 OTAs (requiring SWD/JTAG dump or vendor
source). Do not infer source identity from matching public Klipper host sources or
substitute the intentionally different v13 firmware.

## G11 — remaining deployed components and updated userspace scope

The source audit has not certified every external module, firmware variant,
vendor userspace executable or data asset stored in the original rootfs.
The flat RTL8821CU result must not be generalized to its differently packaged
`/lib/modules/5.4.61` variant or unrelated components without comparison.
Built-in code in the verified stock raw kernel is already covered by that
whole-Image equality; no separate MCU UART Linux driver gap was found.

Updated ReForge services and v13 firmware deliberately target new versions.
Their successful builds and QEMU tests establish neither equality with original
FlashForge/modified userspace nor complete two-build rootfs reproducibility.
Stock proprietary userspace/state would require its own source/provenance audit
if included in a whole-machine stock-equality target.

## G12 — physical validation and end-to-end acceptance

No bootloader/environment write, flash operation, physical printer boot or new
MCU flashing was performed. QEMU validates userspace integration, not the T113
boot ROM, actual slot selection, SRAM suspend/resume, PMIC/DRAM timing, interrupt
routing, real module loading, MCU UART communication or calibration.
Matching zram vermagic/exports is useful static evidence, not a physical ABI test.

**Acceptance still required:** source-closed component builds, strict per-file
hashes, exact containers/partitions for the agreed target and a separately
recorded hardware bring-up/recovery test. Hardware success cannot waive a known
byte mismatch, and byte equality does not itself record an observed hardware test.

## Evidence and maintenance

Committed source/build entry points:

- [Boot0 source recipe](../../tools/build/build-stock-boot0.sh) and [packing source](../../tools/build/pack-stock-boot0.py).
- [OP-TEE recipe](../../tools/build/build-stock-optee.sh) and [source patches](../../vendor/optee/stock-patches/README.md).
- [Stock U-Boot recipe](../../tools/build/build-stock-uboot.sh).
- [Stock kernel recipe](../../tools/build/build-bsp-kernel-stock.sh), [build-ID patcher](../../tools/build/patch-stock-kernel-build-id.py), and [board-data recipe](../../tools/build/build-stock-board-data.py).

Local retained proof records (research state; not portable build inputs):

- `/tmp/reforge-boot0-source/closure-proof.json` and `build/stock-boot0-source-closure-check/manifest.json`.
- `/tmp/reforge-stock-optee/header-reconstruction/final-clean-proof.json` and `/tmp/reforge-optee-core-config/report.json`.
- Historical DSP compiler probes: `/tmp/reforge-stock-dsp/reproduction-status.json`
  and `docker-host-network-probe-results.json`. Current portable DSP recipe and
  proof are tracked under [`lab/dsp-rebrew/`](../../lab/dsp-rebrew/README.md).
- `/tmp/reforge-factory-mcu-audit/report.json`.
- `/tmp/reforge-rootfs-clean-proof/build-report.json`, `integration.log`, `full-stack-smoke.log` and `device-dtb-report.json`.

A gap closes only when its stated evidence is produced. Update this ledger when
new clean builds change hashes or comparisons; do not turn exploratory `/tmp`
results into a claimed verified recipe before sealing and rerunning that recipe.
