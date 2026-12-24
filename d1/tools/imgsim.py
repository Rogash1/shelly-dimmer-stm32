#!/usr/bin/env python3
"""Aligned image similarity: bytes of the original that also occur in the
build at the same position *after alignment* (difflib longest-matching-block
alignment), so an address shift costs only the shifted region's real
differences.  Complements the absolute position-by-position comparison.

usage: imgsim.py BUILD.bin ORIGINAL.bin
"""
import difflib
import sys

a = open(sys.argv[1], "rb").read()
b = open(sys.argv[2], "rb").read()
sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
same = sum(m.size for m in sm.get_matching_blocks())
regions = sum(1 for op in sm.get_opcodes() if op[0] != "equal")
print(f"aligned similarity: {same} of {len(b)} original bytes match "
      f"({100.0 * same / len(b):.2f} %), {regions} differing regions")
