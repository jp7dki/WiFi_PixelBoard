#pragma once
// 日本語フォント (美咲ゴシック第2、8x8 ドット)。かな・カタカナ・JIS 第一/第二水準漢字・記号を収録。
// データ本体 font_misaki.cpp は tools/bdf_to_cpp.py で生成している。

#include <stdint.h>

namespace font_misaki {

extern const uint16_t GLYPH_COUNT;
extern const uint16_t CODES[];
extern const uint8_t  WIDTHS[];
extern const uint8_t  GLYPHS[][8];

// 文字コードから字形を探す。見つかれば cols (列データ) と width (使う列数) を返す。
bool find(uint32_t codepoint, const uint8_t*& cols, uint8_t& width);

}  // namespace font_misaki
