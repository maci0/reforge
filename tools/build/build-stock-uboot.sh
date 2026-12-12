#!/usr/bin/env bash
# Build a stock-comparison candidate from local SDK source; never flash it.
set -euo pipefail
profile=""
if (( $# >= 2 )) && [[ "$1" == "--profile" ]]; then
    profile=$2
    shift 2
fi
if [[ -n "$profile" && "$profile" != "2023-primary" && "$profile" != "2025-backup" ]]; then
    echo "unsupported profile: $profile (expected 2023-primary or 2025-backup)" >&2
    exit 2
fi
repo=$(cd "$(dirname "$0")/../.." && pwd)
reference=""
if [[ -n "$profile" && $# -eq 3 ]]; then
    # Reference-free clean build mode: --profile PROFILE STOCK_SOURCE_ZIP CROSS_PREFIX OUTPUT_DIR
    source_zip=$(realpath "$1")
    cross=$2
    out=$(realpath -m "$3")
elif (( $# >= 3 && $# <= 4 )); then
    source_zip=$(realpath "$1")
    cross=$2
    reference=$(realpath "$3")
    out=$(realpath -m "${4:-$repo/build/stock-uboot}")
else
    echo "usage: $0 [--profile 2023-primary|2025-backup] STOCK_SOURCE_ZIP CROSS_PREFIX [STOCK_UBOOT_BIN] OUTPUT_DIR" >&2
    exit 2
fi
[[ -f "$source_zip" ]] || { echo 'source archive or stock reference missing' >&2; exit 1; }
[[ -z "$reference" || -f "$reference" ]] || { echo 'source archive or stock reference missing' >&2; exit 1; }
for tool in gcc ld.bfd objcopy; do
    command -v "${cross}${tool}" >/dev/null || { echo "missing compiler tool: ${cross}${tool}" >&2; exit 1; }
done
# Make invokes the prefix after changing directories.
cross=$(dirname "$(realpath "$(command -v "${cross}gcc")")")/$(basename "$cross")
# A fresh output directory cannot contain symlinks or overwrite the reference.
mkdir -p "$(dirname "$out")"
mkdir "$out" || { echo 'output directory must be new; choose another path' >&2; exit 1; }
work=$(mktemp -d /tmp/reforge-stock-uboot.XXXXXX)
trap 'rm -rf "$work"' EXIT
selected_profile="${profile:-2023-primary}"
if [[ "$selected_profile" == "2025-backup" ]]; then
    source_patch="$repo/tools/build/patches/stock-uboot-2025-backup.patch"
else
    source_patch="$repo/tools/build/patches/stock-uboot-2023.patch"
fi
control_dts="$repo/br-external/board/reforge/stock/u-boot-control.dts"
python3 - "$source_zip" "$work" "$out" "$source_patch" "$selected_profile" "$reference" <<'PY'
import hashlib
import calendar
import json
from pathlib import Path
import re
import stat
import struct
import sys
from zipfile import ZipFile

archive_path, work, out, source_patch = map(Path, sys.argv[1:5])
profile = sys.argv[5]
reference = Path(sys.argv[6]) if sys.argv[6] else None
prefix = 'longan-t113-u-boot-2018-fc662c13f3fde9d8bda1a2ad3fc53ff827f92576/'
with archive_path.open('rb') as stream:
    archive_digest = hashlib.file_digest(stream, 'sha256').hexdigest()
if archive_digest != 'd4233e9c0f3695b5adf2ec8bb385b9f0f8e4b2e87748704a22367511ecd8b0ec':
    raise SystemExit('stock source archive SHA-256 mismatch; use the pinned source ZIP')
source = work / 'u-boot-2018'
source.mkdir()
with ZipFile(archive_path) as archive:
    for entry in archive.infolist():
        if not entry.filename.startswith(prefix) or entry.is_dir():
            continue
        relative = Path(entry.filename[len(prefix):])
        if not relative.parts or relative.parts[0] == '.git':
            continue
        destination = (source / relative).resolve()
        if not destination.is_relative_to(source):
            raise SystemExit(f'unsafe SDK source member: {entry.filename}')
        if stat.S_ISLNK(entry.external_attr >> 16):
            target = archive.read(entry).decode('utf-8')
            if not (destination.parent / target).resolve().is_relative_to(source):
                raise SystemExit(f'unsafe SDK symlink: {entry.filename}')
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.symlink_to(target)
            continue
        if destination.suffix in {'.a', '.o', '.bin', '.elf'}:
            raise SystemExit(f'prebuilt target member in source tree: {entry.filename}')
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(archive.read(entry))
        destination.chmod((entry.external_attr >> 16) & 0o777 or 0o644)
source_digest = hashlib.sha256()
for path in sorted(source.rglob('*')):
    if path.is_file() or path.is_symlink():
        source_digest.update(path.relative_to(source).as_posix().encode() + b'\0')
        source_digest.update(path.readlink().as_posix().encode() if path.is_symlink() else path.read_bytes())
        source_digest.update(b'\0')
# Suppress the vendor Makefile's unconditional binary toolchain extraction.
for name in ('gcc-linaro-7.2.1-2017.11-x86_64_arm-linux-gnueabi',
             'riscv64-linux-x86_64-20200528'):
    (work / 'tools/toolchain' / name).mkdir(parents=True)

# Non-executable build-time metadata recovered from the original factory builds:
# Allwinner's vendor Makefile otherwise fills sunxi_challenge[] from /dev/urandom
# and stamps the wall-clock build time and git-describe LOCALVERSION.
PROFILES = {
    '2023-primary': {
        'localversion': '',
        'date': 'Aug 25 2023',
        'time': '17:05:54',
        'zone': '+0800',
        'challenge_hex': (
            '619755eae44c72f3e84c64b4cee343abc32b5d3d17343b7e7adeb446ad10b031'
            '23c795b1d543e29f936963d32d84299863222ed6aee441c66fb2a1534d44bd6c'
            '0e2314ed574d2a2d288908dd6f8f1eac6b9b30fddf89ed818916e7477353b38a'
            '2869cb545e43c501884a1d556c4f53f8523816e181c85f06399bb4a8b0263ce6'
        ),
    },
    '2025-backup': {
        'localversion': '-g2a24076-dirty',
        'date': 'Apr 18 2025',
        'time': '11:25:23',
        'zone': '+0800',
        'challenge_hex': (
            'eacf05245228977091e96231de57e44695d041946ad885e711047467f8792371'
            'bbde5c27dc852212879e0148008f9bb70820d66d617bb1cd798dc045ef1271c4'
            'fe13b2dc648516584c2f2c861cab0f2e2127ccaaad5aadd70eea57604389cd21'
            '0ced18b61b4f158bdce04df5a1276b4fef8fbb344494d36568af98ae69469273'
        ),
    },
}

meta = PROFILES[profile]
challenge = bytes.fromhex(meta['challenge_hex'])
date, time, zone = meta['date'], meta['time'], meta['zone']
localversion = meta['localversion']
c_source = ('__attribute__((__used__))\nunsigned char sunxi_challenge[] = {\n'
            + ',\n'.join('  ' + ', '.join(f'0x{x:02x}' for x in challenge[n:n+8])
                         for n in range(0, 128, 8))
            + '\n};\n__attribute__((__used__))\nunsigned int sunxi_challenge_len = 128;\n')
(source / 'board/sunxi/sunxi_challenge.c').write_text(c_source)
(out / 'sunxi_challenge.c').write_text(c_source)

month, day, year = date.split()
month_number = list(calendar.month_abbr).index(month)
dmi_date = f'{month_number:02}/{int(day):02}/{year}'
build_date = f'{year}{month_number:02}{int(day):02}'
metadata = 'define filechk_timestamp.h\n(printf "%s\\n" '
metadata += ' '.join("'#define " + key + ' "' + value + '"' + "'" for key, value in
                     [('U_BOOT_DATE', date), ('U_BOOT_TIME', time), ('U_BOOT_TZ', zone),
                      ('U_BOOT_DMI_DATE', dmi_date)])
metadata += " '#define U_BOOT_BUILD_DATE 0x" + build_date + "')\nendef\n"
(out / 'build-metadata.mk').write_text(metadata)
(work / 'build-metadata.mk').write_text(metadata)
(work / 'host-version.h').write_text(f'#define PLAIN_VERSION "2018.05{localversion}"\n')
(work / 'localversion.txt').write_text(localversion)

manifest = {'status': 'candidate-unverified',
            'profile': profile,
            'defconfig': 'sun8iw20p1_auto_defconfig',
            'localversion': localversion,
            'source_archive_sha256': archive_digest,
            'source_commit': 'fc662c13f3fde9d8bda1a2ad3fc53ff827f92576',
            'source_patch': source_patch.name,
            'source_patch_sha256': hashlib.sha256(source_patch.read_bytes()).hexdigest(),
            'source_tree_sha256_before_generated_inputs': source_digest.hexdigest(),
            'reference_used_during_build': False,
            'challenge_sha256': hashlib.sha256(challenge).hexdigest(),
            'timestamp': f'{date} {time} {zone}',
            'control_dtb_source': 'br-external/board/reforge/stock/u-boot-control.dts (compiled from source)',
            'packing': '16-KiB alignment, 0xff fill, regenerated lengths and additive checksum',
            'limitations': ['Original complete FlashForge defconfig and historical Git repository remain unrecovered.',
                            '128-byte sunxi_challenge[] non-executable /dev/urandom build metadata and build timestamp are fixed to the factory values.',
                            'Boot0, OP-TEE and target blobs are not built or imported.']}
(out / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
PY
src="$work/u-boot-2018"
patch -d "$src" -p1 < "$source_patch" > "$out/patch.log"
localversion=$(cat "$work/localversion.txt")
common=(ARCH=arm "PWD=$src" "CROSS_COMPILE=$cross" "LICHEE_CHIP_CONFIG_DIR=$work/install" "LICHEE_PLAT_OUT=$work/install" "LOCALVERSION=$localversion")
mkdir -p "$work/install/bin"
{
    "${cross}gcc" --version
    "${cross}ld.bfd" --version
    sha256sum "${cross}gcc" "${cross}ld.bfd" "$("${cross}gcc" -print-prog-name=cc1)"
    printf 'profile: %s\n' "$selected_profile"
    printf 'candidate config: sun8iw20p1_auto_defconfig\n'
    printf 'build inputs: %s\n' "$out/inputs.json"
} > "$out/toolchain.txt"
make -C "$src" "${common[@]}" sun8iw20p1_auto_defconfig > "$out/configure.log" 2>&1
# Avoid modern host version.h collisions and the old dtc's -fno-common failure.
hostflags="-O2 -fcommon -include $work/host-version.h"
if ! make -C "$src" -f Makefile -f "$work/build-metadata.mk" "${common[@]}" \
    "HOSTCFLAGS=$hostflags" -j"${JOBS:-8}" > "$out/build.log" 2>&1; then
    tail -40 "$out/build.log" >&2
    exit 1
fi
cp "$src/.config" "$out/uboot.config"
for artifact in u-boot u-boot-nodtb.bin u-boot.map; do
    cp "$src/$artifact" "$out/$artifact"
done
# Compile the recovered board control DTS from source, then apply image packing.
cp "$control_dts" "$out/stock-control.dts"
"$src/scripts/dtc/dtc" -I dts -O dtb -o "$out/u-boot.dtb" \
    "$out/stock-control.dts" 2> "$out/dtc.log"
python3 "$repo/tools/build/stock-uboot-image.py" pack-standalone \
    "$out/u-boot-nodtb.bin" "$out/u-boot.dtb" "$out/u-boot.bin"
if [[ -n "$reference" ]]; then
    python3 - "$out" "$reference" <<'PY'
import hashlib
import json
from pathlib import Path
import sys
out, reference = map(Path, sys.argv[1:])
a, b = reference.read_bytes(), (out / 'u-boot.bin').read_bytes()
report = {'status': 'identical' if a == b else 'different',
          'reference_bytes': len(a), 'candidate_bytes': len(b),
          'size_delta': len(b) - len(a), 'size_matches': len(a) == len(b),
          'packing_fill_bytes': len(b) - (out / 'u-boot-nodtb.bin').stat().st_size - (out / 'u-boot.dtb').stat().st_size,
          'reference_sha256': hashlib.sha256(a).hexdigest(),
          'candidate_sha256': hashlib.sha256(b).hexdigest(),
          'overlapping_mismatched_bytes': sum(x != y for x, y in zip(a, b)),
          'first_difference': next((n for n, (x, y) in enumerate(zip(a, b)) if x != y), None)}
(out / 'comparison.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report))
if a != b:
    raise SystemExit('SOURCE BUILD SUCCEEDED, BYTE-IDENTICAL REPRODUCTION FAILED; see comparison.json')
PY
else
    python3 - "$out" "$selected_profile" <<'PY'
import hashlib
import json
from pathlib import Path
import sys
out, profile = Path(sys.argv[1]), sys.argv[2]
b = (out / 'u-boot.bin').read_bytes()
report = {'status': 'built-standalone', 'profile': profile,
          'candidate_bytes': len(b),
          'packing_fill_bytes': len(b) - (out / 'u-boot-nodtb.bin').stat().st_size - (out / 'u-boot.dtb').stat().st_size,
          'candidate_sha256': hashlib.sha256(b).hexdigest()}
(out / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report))
PY
fi
