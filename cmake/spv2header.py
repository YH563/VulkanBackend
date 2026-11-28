#!/usr/bin/env python3
"""把 SPIR-V 二进制转成 C++ 的 uint32_t 数组头文件。

用法: spv2header.py <input.spv> <output.hpp> <variable_name>
"""

import struct
import sys


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: spv2header.py <input.spv> <output.hpp> <variable_name>", file=sys.stderr)
        return 2

    spv_path, out_path, var_name = sys.argv[1], sys.argv[2], sys.argv[3]

    with open(spv_path, "rb") as handle:
        data = handle.read()

    if len(data) % 4 != 0:
        print("SPIR-V size is not a multiple of 4", file=sys.stderr)
        return 1

    words = struct.unpack("<%dI" % (len(data) // 4), data)

    lines = [
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        f"inline constexpr std::array<std::uint32_t, {len(words)}> {var_name} = {{",
    ]
    for i in range(0, len(words), 8):
        chunk = ", ".join(f"0x{word:08x}u" for word in words[i : i + 8])
        lines.append("    " + chunk + ",")
    lines.append("};")
    lines.append("")

    with open(out_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
