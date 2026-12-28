#!/usr/bin/env python3
"""Bundle multiple PNG icons into a Windows PNG-in-ICO (.ico) file.

Uses only the Python standard library (no Pillow required).
"""

from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys
from typing import List

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
DEFAULT_SIZES = (16, 22, 24, 48, 64)


def default_png_paths(repo_root: Path) -> List[Path]:
    return [
        repo_root / "icons" / "hicolor" / f"{sz}x{sz}" / "apps" / "fcitx-easy-large.png"
        for sz in DEFAULT_SIZES
    ]


def read_png_entry(path: Path):
    data = path.read_bytes()
    if len(data) < 24 or data[:8] != PNG_SIGNATURE:
        raise ValueError(f"Not a valid PNG file: {path}")
    if data[12:16] != b"IHDR":
        raise ValueError(f"Missing IHDR chunk in PNG file: {path}")
    width, height = struct.unpack(">II", data[16:24])
    if width == 0 or height == 0 or width > 256 or height > 256:
        raise ValueError(f"Unsupported icon dimensions {width}x{height} in {path}")
    return width, height, data


def build_ico(png_paths: List[Path], output_path: Path) -> None:
    if not png_paths:
        raise ValueError("No input PNG files specified")

    entries = [read_png_entry(p) for p in png_paths]
    count = len(entries)

    # ICONDIR: reserved(2)=0, type(2)=1 (icon), count(2)
    header = struct.pack("<HHH", 0, 1, count)
    dir_entries = bytearray()
    payload = bytearray()

    offset = 6 + count * 16
    for width, height, data in entries:
        b_width = 0 if width == 256 else width
        b_height = 0 if height == 256 else height
        # bWidth, bHeight, bColorCount, bReserved, wPlanes, wBitCount, dwBytesInRes, dwImageOffset
        dir_entries.extend(
            struct.pack(
                "<BBBBHHII",
                b_width,
                b_height,
                0,
                0,
                1,
                32,
                len(data),
                offset,
            )
        )
        payload.extend(data)
        offset += len(data)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = output_path.with_suffix(output_path.suffix + ".tmp")
    tmp_path.write_bytes(header + bytes(dir_entries) + bytes(payload))
    tmp_path.replace(output_path)

    dims = ", ".join(f"{w}x{h}" for w, h, _ in entries)
    print(f"Built {output_path}: {count} frames ({dims}), {offset} bytes")


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Pack PNG files into a multi-resolution Windows .ico file"
    )
    parser.add_argument(
        "inputs",
        nargs="*",
        type=Path,
        help="Input PNG paths (defaults to repo icons/hicolor/*/apps/fcitx-easy-large.png)",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        required=True,
        help="Output .ico file path",
    )
    args = parser.parse_args(argv)

    if args.inputs:
        pngs = args.inputs
    else:
        repo_root = Path(__file__).resolve().parent.parent
        pngs = default_png_paths(repo_root)

    build_ico(pngs, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
