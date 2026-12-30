#!/usr/bin/env python3
"""Synthesize the unified ez75-main.ezdict (v2) binary from pure 1-2 key
single-char codes and an offline Traditional Chinese language model ([Unigrams]).

CLI:
  python tools/build_ezsynth.py <chars.txt.gz> <lm.txt.gz> <output.ezdict>

Dual-mode layout inside a single .ezdict v2 file:
- FULL_CODE_BIT (0x80000000) = 1: single chars (1-2 keys), punctuation
  (1-4 keys), and full-code concatenated multi-char words (up to 10 keys).
  Queried by ContinuousStream via matchExactFullCode().
- FULL_CODE_BIT = 0: classic 3-char and 4-char first-key phrase abbreviations
  derived from LM unigrams. Queried only by Classic mode via matchExact().
"""

from __future__ import annotations

import argparse
import collections
import gzip
from pathlib import Path
import struct
import sys
from typing import Dict, List, Tuple

MAGIC = b"EZ75DICT"
FORMAT_VERSION = 2
FULL_CODE_BIT = 0x80000000
MAX_CODE_LEN = 10
MAX_VARIANTS_PER_WORD = 8
MAX_ABBREV_VARIANTS = 4
MAX_FULL_BUCKET_ITEMS = 16
MAX_ABBREV_BUCKET_ITEMS = 12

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


def synthesize_dict(chars_path: Path, lm_path: Path, output_path: Path) -> None:
    key_code = ""
    char_to_codes: Dict[str, List[str]] = collections.defaultdict(list)
    char_order: Dict[str, int] = {}
    all_char_pairs: List[Tuple[str, str]] = []
    reverse_best: Dict[int, Tuple[Tuple[int, int, int], str]] = {}
    in_data = False
    order_idx = 0

    with open_text_source(chars_path) as f:
        for raw_line in f:
            line = raw_line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            if not in_data:
                if line.startswith("KeyCode="):
                    key_code = line[len("KeyCode=") :]
                elif line == "[Data]":
                    in_data = True
                continue
            parts = line.split(" ", 1)
            if len(parts) != 2:
                continue
            code, ch = parts
            if not code or not ch:
                continue
            is_single_cjk = (len(ch) == 1 and is_cjk_codepoint(ord(ch)))
            if is_single_cjk:
                if len(code) > 2:
                    continue
                all_char_pairs.append((code, ch))
                if ch not in char_order:
                    char_order[ch] = order_idx
                cs = char_to_codes[ch]
                if code not in cs:
                    cs.append(code)
                cp = ord(ch)
                rank = (
                    1 if code.startswith(("/", "\\")) else 0,
                    0 if len(code) == 1 else 1,
                    order_idx,
                )
                prev = reverse_best.get(cp)
                if prev is None or rank < prev[0]:
                    reverse_best[cp] = (rank, code)
            else:
                # Non-CJK punctuation & paired symbols (1..4 key codes, 1..2 chars)
                if 1 <= len(code) <= 4 and 1 <= len(ch) <= 2:
                    all_char_pairs.append((code, ch))
                    if ch not in char_order:
                        char_order[ch] = order_idx
            order_idx += 1

    if not in_data:
        raise ValueError(f"Missing [Data] section in {chars_path}")

    # Load [Unigrams] from LM
    word_logq: Dict[str, int] = {}
    section = ""
    with open_text_source(lm_path) as f:
        for raw_line in f:
            line = raw_line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            if line == "[Unigrams]":
                section = "u"
                continue
            if line == "[Bigrams]":
                section = "b"
                continue
            if section == "u":
                parts = line.split("\t")
                if len(parts) >= 2:
                    w = parts[0]
                    if 1 <= len(w) <= 5:
                        word_logq[w] = int(parts[1])

    # Synthesize unified buckets: code -> (code_str, {word: (logq, ord_hint, is_full_code)})
    # Note: sort key = (logq DESC, is_full_code DESC, order_idx ASC)
    buckets: Dict[bytes, Tuple[str, Dict[str, Tuple[int, int, bool]]]] = {}

    def add_entry(
        code: str, word: str, logq: int, ord_hint: int, is_full: bool
    ) -> None:
        if len(code) > MAX_CODE_LEN:
            return
        cb = code.encode("utf-8")
        bucket = buckets.get(cb)
        if bucket is None:
            buckets[cb] = (code, {word: (logq, ord_hint, is_full)})
        else:
            prev = bucket[1].get(word)
            if prev is None:
                bucket[1][word] = (logq, ord_hint, is_full)
            else:
                prev_logq, prev_ord, prev_full = prev
                bucket[1][word] = (
                    max(prev_logq, logq),
                    min(prev_ord, ord_hint),
                    prev_full or is_full,
                )

    def char_first_keys(ch: str) -> List[str]:
        cs = char_to_codes[ch]
        non_slash = [c for c in cs if not c.startswith(("/", "\\"))]
        picked = non_slash[:2] if non_slash else cs[:1]
        keys: List[str] = []
        for c in picked:
            k = c[0]
            if k not in keys:
                keys.append(k)
        return keys

    synth_ord = 0
    for w, logq in word_logq.items():
        if not all(ch in char_to_codes for ch in w):
            continue
        variants = [""]
        for ch in w:
            cs = char_to_codes[ch][:2]
            nxt: List[str] = []
            for pref in variants:
                for c in cs:
                    if len(pref) + len(c) <= MAX_CODE_LEN:
                        nxt.append(pref + c)
                    if len(nxt) >= MAX_VARIANTS_PER_WORD:
                        break
                if len(nxt) >= MAX_VARIANTS_PER_WORD:
                    break
            variants = nxt
            if not variants:
                break
        for code in variants:
            if len(code) >= 2 and code.startswith("\\"):
                continue
            add_entry(code, w, logq, synth_ord, True)

        # Classic 3-char and 4-char first-key abbreviations (FULL_CODE_BIT = 0)
        if len(w) in (3, 4):
            abbrev_variants = [""]
            for ch in w:
                fkeys = char_first_keys(ch)
                nxt_ab: List[str] = []
                for pref in abbrev_variants:
                    for k in fkeys:
                        nxt_ab.append(pref + k)
                        if len(nxt_ab) >= MAX_ABBREV_VARIANTS:
                            break
                    if len(nxt_ab) >= MAX_ABBREV_VARIANTS:
                        break
                abbrev_variants = nxt_ab
                if not abbrev_variants:
                    break
            for code in abbrev_variants:
                add_entry(code, w, logq, synth_ord, False)

        synth_ord += 1

    # Ensure every single char & symbol from chars.txt.gz is present even if missing from LM
    for code, ch in all_char_pairs:
        logq = word_logq.get(ch, -8500)
        add_entry(code, ch, logq, char_order.get(ch, synth_ord), True)

    sorted_codes = sorted(buckets.keys())
    pool = StringPool()
    code_index_bytes = bytearray()
    word_entries_bytes = bytearray()
    first_entry_idx = 0
    orig_index = 0
    full_entry_count = 0
    abbrev_entry_count = 0

    for cb in sorted_codes:
        code_str, word_map = buckets[cb]
        if len(code_str) <= 2:
            # Sort by logq DESC, is_full DESC, ord_hint ASC
            ranked = sorted(
                word_map.items(),
                key=lambda kv: (-kv[1][0], 0 if kv[1][2] else 1, kv[1][1]),
            )
            # Keep top MAX_FULL_BUCKET_ITEMS plus ALL single-char entries for 1-2 key codes
            kept_items: List[Tuple[str, bool]] = []
            seen_w: set[str] = set()
            for w, (_, _, is_full) in ranked[:MAX_FULL_BUCKET_ITEMS]:
                kept_items.append((w, is_full))
                seen_w.add(w)
            for w, (_, _, is_full) in ranked[MAX_FULL_BUCKET_ITEMS:]:
                if len(w) == 1 and w not in seen_w:
                    kept_items.append((w, is_full))
                    seen_w.add(w)
        else:
            # Cap full-code and abbreviated entries independently so neither evicts the other
            full_ranked = sorted(
                ((w, meta) for w, meta in word_map.items() if meta[2]),
                key=lambda kv: (-kv[1][0], kv[1][1]),
            )[:MAX_FULL_BUCKET_ITEMS]
            abbrev_ranked = sorted(
                ((w, meta) for w, meta in word_map.items() if not meta[2]),
                key=lambda kv: (-kv[1][0], kv[1][1]),
            )[:MAX_ABBREV_BUCKET_ITEMS]
            merged = sorted(
                full_ranked + abbrev_ranked,
                key=lambda kv: (-kv[1][0], 0 if kv[1][2] else 1, kv[1][1]),
            )
            kept_items = [(w, meta[2]) for w, meta in merged]

        if len(kept_items) > 0xFFFF:
            kept_items = kept_items[:0xFFFF]

        code_off = pool.intern(code_str)
        code_index_bytes.extend(
            CODE_INDEX_STRUCT.pack(
                code_off, first_entry_idx, len(kept_items), len(cb)
            )
        )
        for w, is_full in kept_items:
            word_off = pool.intern(w)
            packed_idx = (orig_index | FULL_CODE_BIT) if is_full else orig_index
            word_entries_bytes.extend(WORD_ENTRY_STRUCT.pack(word_off, packed_idx))
            if is_full:
                full_entry_count += 1
            else:
                abbrev_entry_count += 1
            orig_index += 1
        first_entry_idx += len(kept_items)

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
        MAX_CODE_LEN,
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
        f"Built {output_path}: unified v{FORMAT_VERSION} codes={len(sorted_codes)}, "
        f"entries={first_entry_idx} (full={full_entry_count}, abbrev={abbrev_entry_count}), "
        f"reverse={len(reverse_best)}, pool={len(pool_bytes)} bytes, total={len(out)} bytes"
    )


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Synthesize unified ez75-main.ezdict (v2: full-code + classic 3/4-key abbreviations)"
    )
    parser.add_argument("chars", type=Path, help="Input ez75-chars.txt.gz path")
    parser.add_argument("lm", type=Path, help="Input ez75-lm.txt.gz path")
    parser.add_argument("output", type=Path, help="Output ez75-main.ezdict path")
    args = parser.parse_args(argv)
    synthesize_dict(args.chars, args.lm, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
