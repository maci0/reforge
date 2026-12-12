#!/usr/bin/env python3
"""Extract FlashForge firmwareExe from a stock OTA tarball (.tgz/.tar/.zip).

Writes to build/firmwareexe-rebrew/firmwareExe by default (gitignored) and
verifies the pinned SHA-256 for Adventurer5MPro-5.2.0.tgz (or any known
release when --allow-any-sha256 is not set).
"""

from __future__ import annotations

import argparse
import hashlib
import io
import os
import re
import sys
import tarfile
import zipfile
from pathlib import Path

PINNED_SHA256 = {
    "Adventurer5MPro-5.2.0": "7cb00b58d26910948049ce7535f0b9fc30f1f7206572a73a7c4796f964e0c100",
    "Adventurer5M-5.2.0": "0a3543529ff38e0b8b5c30f4f4483d61cc0a46c790c43db85c9e978b61711f3b",
    "Adventurer5MPro-3.1.3": "473c0aa21ae37c551353644caa4959437bc6f494f61ac4ec44dc4650f4266c76",
    "Adventurer5MPro-2.3.1": "d90f10771960118ab8c606275e9acc54884a997b8972a2bc9b337ca0ac37f8b6",
}

DEFAULT_EXPECTED_SHA256 = PINNED_SHA256["Adventurer5MPro-5.2.0"]


def _extract_from_ota_tar(tar_obj: tarfile.TarFile) -> bytes:
    sw_member = None
    for member in tar_obj.getmembers():
        base = os.path.basename(member.name)
        if re.fullmatch(r"software-[0-9.]+\.tar(?:\.xz|\.gz)?", base):
            sw_member = member
            break
    if sw_member is None:
        raise FileNotFoundError("No software-*.tar* member found in OTA archive")

    sw_fh = tar_obj.extractfile(sw_member)
    if sw_fh is None:
        raise RuntimeError(f"Could not read {sw_member.name} from OTA archive")

    # Stock FlashForge software-*.tar.xz archives are often uncompressed GNU tar.
    sw_bytes = sw_fh.read()
    with tarfile.open(fileobj=io.BytesIO(sw_bytes), mode="r:*") as sw_tar:
        for member in sw_tar.getmembers():
            if os.path.basename(member.name) == "firmwareExe" and member.isfile():
                fh = sw_tar.extractfile(member)
                if fh is None:
                    raise RuntimeError("Could not extract firmwareExe from software archive")
                return fh.read()
    raise FileNotFoundError(f"firmwareExe not found inside {sw_member.name}")


def extract_firmwareexe(archive_path: Path) -> bytes:
    if zipfile.is_zipfile(archive_path):
        with zipfile.ZipFile(archive_path, "r") as zf:
            tgz_names = [n for n in zf.namelist() if n.endswith((".tgz", ".tar", ".tar.gz"))]
            if not tgz_names:
                raise FileNotFoundError(f"No inner .tgz/.tar found inside {archive_path}")
            inner_bytes = zf.read(tgz_names[0])
            with tarfile.open(fileobj=io.BytesIO(inner_bytes), mode="r:*") as tf:
                return _extract_from_ota_tar(tf)

    with tarfile.open(archive_path, mode="r:*") as tf:
        return _extract_from_ota_tar(tf)


def main(argv: list[str] | None = None) -> int:
    repo_root = Path(__file__).resolve().parents[2]
    default_out = repo_root / "build" / "firmwareexe-rebrew" / "firmwareExe"

    parser = argparse.ArgumentParser(
        description="Extract software/firmwareExe from a FlashForge OTA tarball into build/firmwareexe-rebrew/."
    )
    parser.add_argument(
        "ota_archive",
        type=Path,
        help="Path to stock OTA archive (e.g. Adventurer5MPro-5.2.0.tgz)",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=default_out,
        help=f"Output path (default: {default_out})",
    )
    parser.add_argument(
        "--expected-sha256",
        default=None,
        help="Expected SHA-256 hex digest (defaults to pinned digest for known archives, or Adventurer5MPro-5.2.0)",
    )
    parser.add_argument(
        "--allow-any-sha256",
        action="store_true",
        help="Skip SHA-256 verification (for inspecting other stock releases)",
    )
    args = parser.parse_args(argv)

    if not args.ota_archive.is_file():
        print(f"error: archive not found: {args.ota_archive}", file=sys.stderr)
        return 2

    data = extract_firmwareexe(args.ota_archive)
    digest = hashlib.sha256(data).hexdigest()

    expected = args.expected_sha256
    if expected is None and not args.allow_any_sha256:
        stem = args.ota_archive.stem
        expected = PINNED_SHA256.get(stem, DEFAULT_EXPECTED_SHA256)

    if not args.allow_any_sha256 and digest != expected:
        print(
            f"error: SHA-256 mismatch for {args.ota_archive.name}\n"
            f"  got:      {digest}\n"
            f"  expected: {expected}\n"
            f"Pass --expected-sha256 <hex> or --allow-any-sha256 for other releases.",
            file=sys.stderr,
        )
        return 1

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    os.chmod(args.output, 0o755)
    print(f"Extracted {len(data):,} bytes -> {args.output}")
    print(f"SHA-256: {digest} (verified)" if not args.allow_any_sha256 else f"SHA-256: {digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
