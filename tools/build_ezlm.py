#!/usr/bin/env python3
"""Compile ez75 plain-text (.txt or .txt.gz) language model into .ezlm binary format.

Input sections:
  [Unigrams]
  <word>\t<logProbQ>[\t<backoffQ>]

  [Bigrams]
  <prevWord>\t<curWord>\t<logProbQ>

All integers are little-endian; all table sections are 8-byte aligned.
logProbQ and backoffQ are quantized as int16(round(log10(P) * 1000)).
"""

from __future__ import annotations

import argparse
import gzip
from pathlib import Path
import struct
import sys
from typing import Dict, List, Tuple

MAGIC = b"EZ75LM01"
FORMAT_VERSION = 1
DEFAULT_UNIGRAM_Q = -8500
DEFAULT_BACKOFF_Q = -400

HEADER_STRUCT = struct.Struct("<8sIiiIIIQQQQ")
UNIGRAM_STRUCT = struct.Struct("<IHhhH")
BIGRAM_STRUCT = struct.Struct("<IIhH")

assert HEADER_STRUCT.size == 64
assert UNIGRAM_STRUCT.size == 12
assert BIGRAM_STRUCT.size == 12


def align8(buf: bytearray) -> int:
    rem = len(buf) & 7
    if rem:
        buf.extend(b"\x00" * (8 - rem))
    return len(buf)


def clamp_i16(val: int) -> int:
    if val < -32768:
        return -32768
    if val > 32767:
        return 32767
    return val


def open_text_source(path: Path):
    if path.suffix.lower() == ".gz":
        return gzip.open(path, "rt", encoding="utf-8")
    return path.open("rt", encoding="utf-8")


class StringPool:
    def __init__(self) -> None:
        self._buf = bytearray()
        self._offsets: Dict[bytes, int] = {}

    def intern(self, raw: bytes) -> int:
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


def compile_lm(input_path: Path, output_path: Path) -> None:
    section = ""
    unigrams: Dict[bytes, Tuple[int, int]] = {}
    bigrams: Dict[Tuple[bytes, bytes], int] = {}
    default_unigram_q = DEFAULT_UNIGRAM_Q
    default_backoff_q = DEFAULT_BACKOFF_Q

    with open_text_source(input_path) as f:
        for raw_line in f:
            line = raw_line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            if line.startswith("DefaultUnigramQ="):
                default_unigram_q = int(line[len("DefaultUnigramQ=") :])
                continue
            if line.startswith("DefaultBackoffQ="):
                default_backoff_q = int(line[len("DefaultBackoffQ=") :])
                continue
            if line == "[Unigrams]":
                section = "unigrams"
                continue
            if line == "[Bigrams]":
                section = "bigrams"
                continue

            parts = line.split("\t")
            if section == "unigrams" and len(parts) >= 2:
                word = parts[0]
                if not word:
                    continue
                word_b = word.encode("utf-8")
                if len(word_b) > 0xFFFF:
                    continue
                log_q = clamp_i16(int(parts[1]))
                bo_q = (
                    clamp_i16(int(parts[2]))
                    if len(parts) >= 3 and parts[2] != ""
                    else default_backoff_q
                )
                prev = unigrams.get(word_b)
                if prev is None or log_q > prev[0]:
                    unigrams[word_b] = (log_q, bo_q)
            elif section == "bigrams" and len(parts) >= 3:
                prev_w, cur_w = parts[0], parts[1]
                if not prev_w or not cur_w:
                    continue
                prev_b = prev_w.encode("utf-8")
                cur_b = cur_w.encode("utf-8")
                log_q = clamp_i16(int(parts[2]))
                key = (prev_b, cur_b)
                old = bigrams.get(key)
                if old is None or log_q > old:
                    bigrams[key] = log_q

    if not unigrams:
        raise ValueError(f"No [Unigrams] entries found in {input_path}")

    sorted_words = sorted(unigrams.keys())
    word_to_id: Dict[bytes, int] = {}
    pool = StringPool()

    unigram_bytes = bytearray()
    for idx, word_b in enumerate(sorted_words):
        word_to_id[word_b] = idx
        log_q, bo_q = unigrams[word_b]
        off = pool.intern(word_b)
        unigram_bytes.extend(
            UNIGRAM_STRUCT.pack(off, len(word_b), log_q, bo_q, 0)
        )

    bigram_items: List[Tuple[int, int, int]] = []
    for (prev_b, cur_b), log_q in bigrams.items():
        pid = word_to_id.get(prev_b)
        cid = word_to_id.get(cur_b)
        if pid is not None and cid is not None:
            bigram_items.append((pid, cid, log_q))
    bigram_items.sort()

    bigram_bytes = bytearray()
    for pid, cid, log_q in bigram_items:
        bigram_bytes.extend(BIGRAM_STRUCT.pack(pid, cid, log_q, 0))

    pool_bytes = pool.finish()

    out = bytearray(HEADER_STRUCT.size)
    unigram_offset = align8(out)
    out.extend(unigram_bytes)
    bigram_offset = align8(out)
    out.extend(bigram_bytes)
    string_pool_offset = align8(out)
    out.extend(pool_bytes)

    header = HEADER_STRUCT.pack(
        MAGIC,
        FORMAT_VERSION,
        default_unigram_q,
        default_backoff_q,
        len(sorted_words),
        len(bigram_items),
        0,
        unigram_offset,
        bigram_offset,
        string_pool_offset,
        len(pool_bytes),
    )
    out[: HEADER_STRUCT.size] = header

    output_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = output_path.with_suffix(output_path.suffix + ".tmp")
    tmp_path.write_bytes(out)
    tmp_path.replace(output_path)

    print(
        f"Built {output_path}: unigrams={len(sorted_words)}, "
        f"bigrams={len(bigram_items)}, pool={len(pool_bytes)} bytes, "
        f"total={len(out)} bytes"
    )


def main(argv: List[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compile ez75 .txt.gz language model into memory-mapped .ezlm"
    )
    parser.add_argument("input", type=Path, help="Input .txt or .txt.gz path")
    parser.add_argument("output", type=Path, help="Output .ezlm path")
    args = parser.parse_args(argv)
    compile_lm(args.input, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
