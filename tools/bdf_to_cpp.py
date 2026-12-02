#!/usr/bin/env python3
"""美咲フォント (BDF 形式) を、ファームウェアに組み込む C++ のデータに変換する。

使い方:
    python3 tools/bdf_to_cpp.py misaki_gothic_2nd.bdf src/font_misaki.cpp

出力形式 (表示板の縦 7 ドットに合わせる):
    - 1 文字 = 8 バイト。1 バイト = 1 列で、bit0 が一番上の行 (5x7 英数字フォントと同じ向き)
    - 美咲フォントは 8x8 だが、かな・漢字は上 7 行に収まっているので 8 行目は捨てる
      (8 行目を使うのは罫線・ブロック記号の一部だけ)
    - 英数字 (ASCII) は見やすい 5x7 フォントを使うので収録しない
    - 文字コード順に並べ、ファームウェア側は二分探索で探す
"""

import sys

DISPLAY_ROWS = 7     # 表示板の縦ドット数
GLYPH_COLS = 8       # 美咲フォントの全角幅
ASCII_END = 0x80     # これより前 (ASCII) は 5x7 フォントを使う
MAX_CODEPOINT = 0xFFFF


def parse_bdf(path):
    """BDF を読み、{文字コード: (DWIDTH, 8x8 の点の有無)} を返す。"""
    glyphs = {}
    ascent = 7
    cur = {}
    with open(path, encoding="latin-1") as f:
        lines = iter(f)
        for line in lines:
            parts = line.split()
            if not parts:
                continue
            key = parts[0]
            if key == "FONT_ASCENT":
                ascent = int(parts[1])
            elif key == "STARTCHAR":
                cur = {}
            elif key == "ENCODING":
                cur["code"] = int(parts[1])
            elif key == "DWIDTH":
                cur["dwidth"] = int(parts[1])
            elif key == "BBX":
                cur["bbx"] = tuple(int(v) for v in parts[1:5])
            elif key == "BITMAP":
                rows = []
                for bitmap_line in lines:
                    if bitmap_line.startswith("ENDCHAR"):
                        break
                    rows.append(int(bitmap_line.strip(), 16))
                cur["rows"] = rows
                glyphs[cur["code"]] = (cur["dwidth"], to_grid(cur, ascent))
    return glyphs


def to_grid(glyph, ascent):
    """BBX (幅, 高さ, x オフセット, ベースラインからの y オフセット) を 8x8 の格子に展開する。
    grid[y][x]、y=0 が一番上。"""
    width, height, x_off, y_off = glyph["bbx"]
    bytes_per_row = (width + 7) // 8
    grid = [[False] * GLYPH_COLS for _ in range(GLYPH_COLS)]
    for r, value in enumerate(glyph["rows"]):
        # BDF の行 r は上から数える。ベースラインは上から ascent 行目の下端
        y = ascent - 1 - (y_off + height - 1 - r)
        for c in range(width):
            if value & (1 << (bytes_per_row * 8 - 1 - c)):
                x = x_off + c
                if 0 <= y < GLYPH_COLS and 0 <= x < GLYPH_COLS:
                    grid[y][x] = True
    return grid


def columns(grid):
    """格子 → 列ごとのバイト (bit0 = 一番上の行、上 7 行のみ)。"""
    cols = []
    for x in range(GLYPH_COLS):
        bits = 0
        for y in range(DISPLAY_ROWS):
            if grid[y][x]:
                bits |= 1 << y
        cols.append(bits)
    return cols


def glyph_width(dwidth, cols):
    """表示に使う列数。右端の 1 列は文字間の空きなので、使っていなければ省く
    (表示側で文字間に 1 列空けるため)。罫線など右端まで使う文字はそのまま残す。"""
    if cols[dwidth - 1] != 0:
        return dwidth
    return dwidth - 1


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    src, dst = sys.argv[1], sys.argv[2]
    glyphs = parse_bdf(src)
    codes = sorted(c for c in glyphs if ASCII_END <= c <= MAX_CODEPOINT)

    out = []
    out.append("// このファイルは tools/bdf_to_cpp.py で自動生成したもの。直接編集しないこと。")
    out.append(f"// 元データ: 美咲フォント ({src.split('/')[-1]})  Copyright (C) 2002-2021 Num Kadoma")
    out.append("// ライセンス: fonts/MISAKI_LICENSE.txt (自由に利用・改変・再配布可能)")
    out.append("")
    out.append('#include "font_misaki.h"')
    out.append("")
    out.append("namespace font_misaki {")
    out.append("")
    out.append(f"const uint16_t GLYPH_COUNT = {len(codes)};")
    out.append("")
    out.append("// 文字コード (昇順。二分探索するため)")
    out.append("const uint16_t CODES[] = {")
    for i in range(0, len(codes), 12):
        out.append("    " + ", ".join(f"0x{c:04X}" for c in codes[i:i + 12]) + ",")
    out.append("};")
    out.append("")
    out.append("// 表示幅 [列] (全角 7、半角 3、罫線など 8)")
    out.append("const uint8_t WIDTHS[] = {")
    widths = []
    data = []
    for c in codes:
        dwidth, grid = glyphs[c]
        cols = columns(grid)
        widths.append(glyph_width(dwidth, cols))
        data.append((c, cols))
    for i in range(0, len(widths), 32):
        out.append("    " + ",".join(str(w) for w in widths[i:i + 32]) + ",")
    out.append("};")
    out.append("")
    out.append("// 字形 (1 文字 8 列、bit0 = 一番上の行)")
    out.append(f"const uint8_t GLYPHS[][{GLYPH_COLS}] = {{")
    for c, cols in data:
        ch = chr(c)
        # 制御文字などはコメントに出すと壊れるので文字コードだけ書く
        label = ch if ch.isprintable() and ch not in "\\" else ""
        out.append("    {" + ",".join(f"0x{v:02X}" for v in cols) + f"}},  // U+{c:04X} {label}")
    out.append("};")
    out.append("")
    out.append("}  // namespace font_misaki")
    out.append("")

    with open(dst, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print(f"{len(codes)} glyphs -> {dst}")


if __name__ == "__main__":
    main()
