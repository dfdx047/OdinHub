#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 DFD (dfdx047)

"""Converts a compiled SPIR-V binary into a C++ uint32_t array header."""
import struct
import sys
from pathlib import Path

def main() -> int:
    if len(sys.argv) != 4:
        sys.stderr.write("Usage: spv_to_header.py <input.spv> <output.h> <symbol>\n")
        return 1
    spv_path = Path(sys.argv[1])
    out_path = Path(sys.argv[2])
    symbol = sys.argv[3]
    data = spv_path.read_bytes()
    if len(data) % 4 != 0:
        sys.stderr.write("Invalid SPIR-V length\n")
        return 1
    words = struct.unpack(f"<{len(data) // 4}I", data)
    lines = [
        "#pragma once",
        "#include <cstdint>",
        "#include <cstddef>",
        "",
        f"static constexpr uint32_t {symbol}[] = {{",
    ]
    for i in range(0, len(words), 8):
        chunk = ", ".join(f"0x{w:08x}u" for w in words[i : i + 8])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append(f"static constexpr size_t {symbol}_size = sizeof({symbol});")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
