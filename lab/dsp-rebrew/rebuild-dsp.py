#!/usr/bin/env python3
# /// script
# requires-python = ">=3.15"
# dependencies = ["rebrew>=6.144.0"]
# ///
"""Reconstruct the complete stock Allwinner R528 FreeRTOS DSP ELF without reading stock bytes."""

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
from dataclasses import replace
from pathlib import Path

from rebrew import __version__ as REBREW_VERSION
from rebrew.compiler.toolchain import cached_image_digest, run_toolchain, unshare_image_id
from rebrew.compiler.toolchain_spec import ToolchainSpec

HERE = Path(__file__).resolve().parent
IMAGE = "reforge/xtensa-xcc:14.04-ri2020.4-aw_axi_cfg0"
SOURCE_COMMIT = "91148809209fa0d5eb4591273fd08233cf9cc48f"
STOCK_SHA256 = "61ed4f199ca3b15f96c245a709282e1a4798b14d0f23a5e2930577487ebd20d1"
STOCK_SIZE = 261240
PART_SHA256 = "3ce7c4ff5b9953986c63193acde1ca8783fe6a0a1ef12df9f8983cbdc018efb1"
PART_SIZE = 1048576


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def pack_partition(
    elf_bytes: bytes,
    *,
    partition_size: int = PART_SIZE,
    chunk_size: int = 65536,
    sector_size: int = 512,
) -> bytes:
    """Emit the 1-MiB dsp0 flash partition matching the 64-KiB unzeroed I/O buffer writer.

    The stock Allwinner flash writer reads the ELF in 64-KiB chunks into a reused
    unzeroed 64-KiB buffer and writes each chunk rounded up to a 512-byte sector
    boundary, leaving 392 stale bytes from the previous 64-KiB chunk (0x2fc78..0x2fe00)
    at 0x3fc78..0x3fe00, followed by zeroes through the 1-MiB partition.
    """
    buf = bytearray(chunk_size)
    out = bytearray()
    for off in range(0, len(elf_bytes), chunk_size):
        chunk = elf_bytes[off : off + chunk_size]
        buf[: len(chunk)] = chunk
        write_len = ((len(chunk) + sector_size - 1) // sector_size) * sector_size
        out.extend(buf[:write_len])
    if len(out) > partition_size:
        raise ValueError(f"packed partition {len(out)} exceeds {partition_size} bytes")
    out.extend(b"\x00" * (partition_size - len(out)))
    return bytes(out)


def parse_elf32_sections(data: bytes) -> list[dict[str, object]]:
    """Parse ELF32 little-endian section headers without external dependencies."""
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("expected little-endian ELF32")
    e_shoff = struct.unpack_from("<I", data, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 46)
    shstr_off, shstr_size = struct.unpack_from("<II", data, e_shoff + e_shstrndx * e_shentsize + 16)
    shstr = data[shstr_off : shstr_off + shstr_size]
    sections: list[dict[str, object]] = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size = struct.unpack_from(
            "<IIIIII", data, off
        )
        end = shstr.index(b"\x00", sh_name)
        name = shstr[sh_name:end].decode("ascii", errors="replace")
        sec_bytes = b"" if sh_type in (0, 8) else data[sh_offset : sh_offset + sh_size]
        sections.append(
            {
                "index": i,
                "name": name,
                "type": sh_type,
                "flags": sh_flags,
                "address": f"0x{sh_addr:08x}",
                "offset": sh_offset,
                "size": sh_size,
                "sha256": hashlib.sha256(sec_bytes).hexdigest(),
            }
        )
    return sections


def stage_source(source_root: Path, staged_root: Path) -> None:
    """Copy pristine oc-freertos-dsp-xt tree and apply the stock DSP reconstruction patch."""
    freertos_src = source_root / "freertos"
    rtos_hal_src = source_root / "rtos-hal"
    if not freertos_src.is_dir() or not rtos_hal_src.is_dir():
        raise ValueError(
            f"expected oc-freertos-dsp-xt root containing freertos/ and rtos-hal/: {source_root}"
        )
    staged_root.mkdir(parents=True, exist_ok=True)
    shutil.copytree(freertos_src, staged_root / "freertos", symlinks=True)
    shutil.copytree(rtos_hal_src, staged_root / "rtos-hal", symlinks=True)

    # Stock .comment records kernel/FreeRTOS/ paths rather than kernel/FreeRTOS_xtensa_v1.7/FreeRTOS/.
    shutil.copytree(
        staged_root / "freertos/kernel/FreeRTOS_xtensa_v1.7/FreeRTOS",
        staged_root / "freertos/kernel/FreeRTOS",
    )

    shutil.copy2(HERE / "cohort-candidate.config", staged_root / "freertos/.config")

    patch_path = HERE / "stock-dsp.patch"
    res = subprocess.run(
        ["patch", "-p1", "--batch", "--no-backup-if-mismatch", "-i", str(patch_path)],
        cwd=staged_root,
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        raise ValueError(f"failed to apply {patch_path.name}:\n{res.stdout}\n{res.stderr}")


def build(
    source_root: Path,
    output: Path,
    *,
    image: str = IMAGE,
    jobs: int = 4,
    backend: str = "docker",
) -> dict[str, object]:
    """Build the full packed DSP0 ELF from pristine source using Rebrew's XCC runner."""
    output.mkdir(parents=True, exist_ok=False)
    staged_root = output / "src"
    stage_source(source_root, staged_root)
    freertos_dir = staged_root / "freertos"

    spec = ToolchainSpec(
        "xtensa-dsp",
        image,
        binary="xt-make",
        runtime="native",
        flags_style="posix",
        image_entrypoint="xt-make",
    )
    image_id = (
        unshare_image_id(spec.image)
        if backend == "unshare"
        else cached_image_digest(spec.image, runtime=backend)
    )

    def tool(binary: str, args: list[str], *, workdir: Path, mounts: list[tuple[str, str]]) -> None:
        result = run_toolchain(
            replace(spec, binary=binary, image_entrypoint=binary),
            args,
            workdir=workdir,
            mounts=mounts,
            image_id=image_id,
            execution_backend=backend,
            timeout=300,
        )
        with (output / "build.log").open("a") as log:
            log.write(f"$ {binary} {' '.join(args)}\n")
            log.write(result.stdout + result.stderr)
        if result.returncode != 0:
            raise ValueError(f"{binary} failed (rc={result.returncode}); see {output / 'build.log'}")

    # Mount staged_root at /work so freertos/drivers/hal -> ../../rtos-hal/hal resolves inside /work.
    # Run inside /work/freertos via xt-make -C freertos.
    tool(
        "xt-make",
        ["-C", "freertos", "CONFIG_PROJECT_DIR=r528", f"-j{jobs}"],
        workdir=staged_root,
        mounts=[],
    )
    tool(
        "xt-strip",
        ["freertos/dsp0.elf", "-o", "freertos/dsp0.stripped.elf"],
        workdir=staged_root,
        mounts=[],
    )

    # Compile and run the upstream dsp_pack utility to populate .oemhead.text image_size.
    dsp_pack_bin = output / "dsp_pack"
    cc = os.environ.get("CC", "cc")
    cc_res = subprocess.run(
        [cc, "-O2", str(freertos_dir / "pack/dsp_pack.c"), "-o", str(dsp_pack_bin)],
        capture_output=True,
        text=True,
        check=False,
    )
    if cc_res.returncode != 0:
        raise ValueError(f"failed to compile dsp_pack.c:\n{cc_res.stderr}")

    packed_elf = output / "dsp0.elf"
    pack_res = subprocess.run(
        [str(dsp_pack_bin), "-S", str(freertos_dir / "dsp0.stripped.elf"), "-D", str(packed_elf)],
        capture_output=True,
        text=True,
        check=False,
    )
    if pack_res.returncode != 0:
        raise ValueError(f"dsp_pack failed:\n{pack_res.stdout}\n{pack_res.stderr}")

    shutil.copy2(freertos_dir / "dsp0.elf", output / "dsp0.unstripped.elf")
    shutil.copy2(freertos_dir / "dsp0.stripped.elf", output / "dsp0.stripped.elf")

    packed_part = output / "dsp0.part"
    packed_part.write_bytes(pack_partition(packed_elf.read_bytes()))

    info = {
        "rebrew_version": REBREW_VERSION,
        "compiler_image": image,
        "compiler_image_id": image_id,
        "source_commit": SOURCE_COMMIT,
        "config_sha256": digest(HERE / "cohort-candidate.config"),
        "patch_sha256": digest(HERE / "stock-dsp.patch"),
        "recipe_sha256": digest(Path(__file__).resolve()),
        "built_elf_size": packed_elf.stat().st_size,
        "built_elf_sha256": digest(packed_elf),
        "stripped_elf_sha256": digest(output / "dsp0.stripped.elf"),
        "built_part_size": packed_part.stat().st_size,
        "built_part_sha256": digest(packed_part),
    }
    (output / "buildinfo.json").write_text(json.dumps(info, indent=2) + "\n")
    return info


def verify(
    output: Path,
    reference: Path,
    *,
    reference_part: Path | None = None,
) -> dict[str, object]:
    """Compare the built packed DSP ELF (and optional 1-MiB dsp0.part) byte-for-byte against stock."""
    ref_bytes = reference.read_bytes()
    ref_sha = hashlib.sha256(ref_bytes).hexdigest()
    if ref_sha != STOCK_SHA256:
        raise ValueError(f"stock ELF SHA-256 mismatch: {ref_sha} != {STOCK_SHA256}")

    built_path = output / "dsp0.elf"
    built_bytes = built_path.read_bytes()
    built_sha = hashlib.sha256(built_bytes).hexdigest()

    ref_sections = parse_elf32_sections(ref_bytes)
    built_sections = parse_elf32_sections(built_bytes)
    if len(ref_sections) != len(built_sections):
        raise ValueError(
            f"section count differs: built {len(built_sections)} != stock {len(ref_sections)}"
        )

    section_report = []
    for ref_s, built_s in zip(ref_sections, built_sections, strict=True):
        equal = (
            ref_s["name"] == built_s["name"]
            and ref_s["address"] == built_s["address"]
            and ref_s["offset"] == built_s["offset"]
            and ref_s["size"] == built_s["size"]
            and ref_s["sha256"] == built_s["sha256"]
        )
        section_report.append({**built_s, "equal": equal})

    if len(built_bytes) != len(ref_bytes):
        raise ValueError(f"ELF size differs: built {len(built_bytes)} != stock {len(ref_bytes)}")
    if built_bytes != ref_bytes:
        first_diff = next(
            i for i, (a, b) in enumerate(zip(built_bytes, ref_bytes, strict=True)) if a != b
        )
        raise ValueError(
            f"ELF bytes differ at offset 0x{first_diff:x} (built 0x{built_bytes[first_diff]:02x} != stock 0x{ref_bytes[first_diff]:02x})"
        )

    part_verified = False
    if reference_part is not None:
        ref_part_bytes = reference_part.read_bytes()
        ref_part_sha = hashlib.sha256(ref_part_bytes).hexdigest()
        if ref_part_sha != PART_SHA256:
            raise ValueError(f"stock partition SHA-256 mismatch: {ref_part_sha} != {PART_SHA256}")
        built_part_bytes = (output / "dsp0.part").read_bytes()
        if len(built_part_bytes) != len(ref_part_bytes):
            raise ValueError(
                f"partition size differs: built {len(built_part_bytes)} != stock {len(ref_part_bytes)}"
            )
        if built_part_bytes != ref_part_bytes:
            first_diff = next(
                i
                for i, (a, b) in enumerate(zip(built_part_bytes, ref_part_bytes, strict=True))
                if a != b
            )
            raise ValueError(
                f"partition bytes differ at offset 0x{first_diff:x} "
                f"(built 0x{built_part_bytes[first_diff]:02x} != stock 0x{ref_part_bytes[first_diff]:02x})"
            )
        part_verified = True

    buildinfo = json.loads((output / "buildinfo.json").read_text())
    report = {
        "component": "Complete Allwinner R528 (sun8iw20) FreeRTOS DSP0 ELF and 1-MiB dsp0.part partition",
        "scope": (
            "Full 261,240-byte packed DSP0 ELF (all 31 sections, ELF header, 12 program headers, "
            "and section header table) plus the complete 1,048,576-byte dsp0.part flash partition "
            "(64-KiB unzeroed I/O buffer rounded to 512-byte sector writes, reproducing all 392 "
            "residual tail bytes at 0x3fc78..0x3fe00 and trailing zeroes)."
        ),
        "equal": True,
        "byte_identical": True,
        "size": len(built_bytes),
        "stock_sha256": ref_sha,
        "built_elf_sha256": built_sha,
        "partition_verified": part_verified,
        "stock_part_sha256": PART_SHA256 if part_verified else None,
        "section_count": len(section_report),
        "sections_all_equal": all(s["equal"] for s in section_report),
        "sections": section_report,
        **buildinfo,
    }
    (output / "dsp-proof.json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "source",
        type=Path,
        help="Path to pristine oc-freertos-dsp-xt checkout root (containing freertos/ and rtos-hal/)",
    )
    parser.add_argument("output", type=Path, help="New output directory for this build")
    parser.add_argument("--reference", type=Path, help="Optional stock.elf to verify after build")
    parser.add_argument(
        "--reference-part",
        type=Path,
        help="Optional 1-MiB stock dsp0.part to verify after build",
    )
    parser.add_argument("--image", default=IMAGE, help="Docker image tag for xt-xcc")
    parser.add_argument(
        "--backend",
        default="docker",
        choices=("docker", "unshare"),
        help="Rebrew execution backend (docker or unshare)",
    )
    parser.add_argument("-j", "--jobs", type=int, default=4, help="Parallel xt-make jobs")
    args = parser.parse_args()

    info = build(
        args.source.resolve(),
        args.output.resolve(),
        image=args.image,
        jobs=args.jobs,
        backend=args.backend,
    )
    if args.reference is not None:
        report = verify(
            args.output.resolve(),
            args.reference.resolve(),
            reference_part=args.reference_part.resolve() if args.reference_part else None,
        )
        part_msg = (
            f" + 1-MiB dsp0.part ({report['built_part_sha256']})"
            if report["partition_verified"]
            else ""
        )
        print(
            f"PASS: 100% byte-identical DSP0 ELF ({report['size']} bytes, "
            f"{report['section_count']}/{report['section_count']} sections, "
            f"SHA-256 {report['built_elf_sha256']}){part_msg}"
        )
    else:
        print(
            f"BUILT: {info['built_elf_size']} bytes (ELF {info['built_elf_sha256']}), "
            f"{info['built_part_size']} bytes (part {info['built_part_sha256']})"
        )


if __name__ == "__main__":
    main()
