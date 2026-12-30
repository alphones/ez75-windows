#!/usr/bin/env python3
"""Compile ez75 plain-text (.txt or .txt.gz) dictionary into .ezdict binary format.

Strict invariants:
1. Preserve exact input line order within each code group (originalIndex).
2. Do not drop '/' stroke codes or 3-char symbol codes.
3. Reverse single-CJK index excludes '\\' codes and codes longer than 4 chars,
   preferring non-'/' short codes (1-char, then 2-char, then earliest <= 4).
4. All integers are little-endian; all table sections are 8-byte aligned.
"""

from __future__ import annotations

import argparse
import gzip
from pathlib import Path
import struct
import sys
from typing import Dict, List, Tuple

MAGIC = b"EZ75DICT"
FORMAT_VERSION = 2
FULL_CODE_BIT = 0x80000000

HEADER_STRUCT = struct.Struct("<8sII16sIIIIQQQQQ")
CODE_INDEX_STRUCT = struct.Struct("<IIHH")
WORD_ENTRY_STRUCT = struct.Struct("<II")
REVERSE_ENTRY_STRUCT = struct.Struct("<II")

assert HEADER_STRUCT.size == 88
assert CODE_INDEX_STRUCT.size == 12
assert WORD_ENTRY_STRUCT.size == 8
assert REVERSE_ENTRY_STRUCT.size == 8


def is_cjk_codepoint(cp: int) -> bool:
    return (0x4E00 <= cp <= 0x9FFF) or (0x3400 <= cp <= 0x4DBF)


def align8(buf: bytearray) -> int:
    rem = len(buf) & 7
    if rem:
        buf.extend(b"\x00" * (8 - rem))
    return len(buf)


def open_text_source(path: Path):
    if path.suffix.lower() == ".gz":
        return gzip.open(path, "rt", encoding="utf-8")
    return path.open("rt", encoding="utf-8")


def build_keycode_bitmap(key_code: str) -> bytes:
    bitmap = bytearray(16)
    for ch in key_code:
        cp = ord(ch)
        if cp < 128:
            bitmap[cp >> 3] |= 1 << (cp & 7)
    return bytes(bitmap)


class StringPool:
    def __init__(self) -> None:
        self._buf = bytearray()
        self._offsets: Dict[bytes, int] = {}

    def intern(self, text: str) -> int:
        raw = text.encode("utf-8")
        off = self._offsets.get(raw)
        if off is not None:
            return off
        off = len(self._buf)
        self._offsets[raw] = off
        self._buf.extend(raw)
        self._buf.append(0)
        return off

    def finish(self) -> bytes:
        if not self._buf:
            return b"\x00"
        return bytes(self._buf)


def compile_dictionary(input_path: Path, output_path: Path) -> None:
    key_code = ""
    max_code_len = 6
    in_data = False

    # Preserve input order within every code bucket!
    groups: Dict[bytes, Tuple[str, List[Tuple[str, int]]]] = {}
    reverse_best: Dict[int, Tuple[Tuple[int, int, int], str]] = {}
    # Pass 1: collect all raw entries to identify single-char full codes
    # (1..2 chars, non-zhuyin, non-stroke-query '?') for continuous-stream decoding.
    raw_entries: List[Tuple[str, str, int]] = []
    char_codes: Dict[str, set[str]] = {}
    original_index = 0

    with open_text_source(input_path) as f:
        for raw_line in f:
            line = raw_line.rstrip("\r\n")
            if not line:
                continue
            if not in_data:
                if line.startswith("KeyCode="):
                    key_code = line[len("KeyCode=") :]
                elif line.startswith("Length="):
                    max_code_len = int(line[len("Length=") :])
                elif line == "[Data]":
                    in_data = True
                continue

            parts = line.split(" ", 1)
            if len(parts) != 2:
                continue
            code, word = parts
            if not code or not word:
                continue

            raw_entries.append((code, word, original_index))
            if (
                len(word) == 1
                and 1 <= len(code) <= 2
                and code[0] not in ("\\", "?")
            ):
                cs = char_codes.get(word)
                if cs is None:
                    char_codes[word] = {code}
                else:
                    cs.add(code)

            code_bytes = code.encode("utf-8")
            bucket = groups.get(code_bytes)
            if bucket is None:
                groups[code_bytes] = (code, [(word, original_index)])
            else:
                bucket[1].append((word, original_index))

            if len(word) == 1:
                cp = ord(word)
                if (
                    is_cjk_codepoint(cp)
                    and not code.startswith("\\")
                    and len(code) <= 4
                ):
                    rank = (
                        1 if code.startswith("/") else 0,
                        0 if len(code) == 1 else (1 if len(code) == 2 else 2),
                        original_index,
                    )
                    prev = reverse_best.get(cp)
                    if prev is None or rank < prev[0]:
                        reverse_best[cp] = (rank, code)

            original_index += 1

    if not in_data:
        raise ValueError(f"Missing [Data] section in {input_path}")

    def is_full_code_entry(code: str, word: str) -> bool:
        if not code or code[0] in ("\\", "?"):
            return False
        wlen = len(word)
        clen = len(code)
        if wlen == 1 and 1 <= clen <= 2:
            return True
        if wlen == 2 and 2 <= clen <= 4:
            c0 = char_codes.get(word[0])
            c1 = char_codes.get(word[1])
            if not c0 or not c1:
                return False
            for k in range(1, clen):
                if code[:k] in c0 and code[k:] in c1:
                    return True
        return False

    sorted_codes = sorted(groups.keys())
    pool = StringPool()

    code_index_bytes = bytearray()
    word_entries_bytes = bytearray()
    first_entry_idx = 0
    full_code_count = 0

    for code_bytes in sorted_codes:
        code_str, entries = groups[code_bytes]
        if len(entries) > 0xFFFF:
            raise ValueError(
                f"Code {code_str!r} has {len(entries)} entries (> 65535)"
            )
        if len(code_bytes) > 0xFFFF:
            raise ValueError(
                f"Code {code_str!r} byte length {len(code_bytes)} (> 65535)"
            )
        code_off = pool.intern(code_str)
        code_index_bytes.extend(
            CODE_INDEX_STRUCT.pack(
                code_off, first_entry_idx, len(entries), len(code_bytes)
            )
        )
        for word, orig_idx in entries:
            if orig_idx >= FULL_CODE_BIT:
                raise ValueError(f"original_index overflow: {orig_idx}")
            packed_idx = orig_idx
            if is_full_code_entry(code_str, word):
                packed_idx |= FULL_CODE_BIT
                full_code_count += 1
            word_off = pool.intern(word)
            word_entries_bytes.extend(WORD_ENTRY_STRUCT.pack(word_off, packed_idx))
        first_entry_idx += len(entries)

    reverse_bytes = bytearray()
    for cp in sorted(reverse_best.keys()):
        _, rev_code = reverse_best[cp]
        code_off = pool.intern(rev_code)
        reverse_bytes.extend(REVERSE_ENTRY_STRUCT.pack(cp, code_off))

    pool_bytes = pool.finish()
    bitmap = build_keycode_bitmap(key_code)

    out = bytearray(HEADER_STRUCT.size)
    code_index_offset = align8(out)
    out.extend(code_index_bytes)
    word_entry_offset = align8(out)
    out.extend(word_entries_bytes)
    reverse_index_offset = align8(out)
    out.extend(reverse_bytes)
    string_pool_offset = align8(out)
    out.extend(pool_bytes)

    header = HEADER_STRUCT.pack(
        MAGIC,
        FORMAT_VERSION,
        max_code_len,
        bitmap,
        len(sorted_codes),
        first_entry_idx,
        len(reverse_best),
        0,
        code_index_offset,
        word_entry_offset,
        reverse_index_offset,
        string_pool_offset,
        len(pool_bytes),
    )
    out[: HEADER_STRUCT.size] = header

    output_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = output_path.with_suffix(output_path.suffix + ".tmp")
    tmp_path.write_bytes(out)
    tmp_path.replace(output_path)

    print(
        f"Built {output_path}: v{FORMAT_VERSION} codes={len(sorted_codes)}, "
        f"entries={first_entry_idx}, full_code={full_code_count}, "
        f"reverse={len(reverse_best)}, pool={len(pool_bytes)} bytes, "
        f"total={len(out)} bytes"
    )


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compile ez75 .txt.gz dictionary into memory-mapped .ezdict"
    )
    parser.add_argument("input", type=Path, help="Input .txt or .txt.gz path")
    parser.add_argument("output", type=Path, help="Output .ezdict path")
    args = parser.parse_args(argv)
    compile_dictionary(args.input, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
