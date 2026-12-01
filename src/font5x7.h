#pragma once
// 英数字用 5x7 ドットフォント (ASCII 0x20〜0x7E)。
// 1 文字 = 5 バイト = 左から 5 列。各バイトの bit0 が一番上、bit6 が一番下の行。
// 縦 7 ピクセルの表示板にちょうど収まるサイズを選んだ。

#include <stdint.h>

namespace font5x7 {

constexpr uint8_t GLYPH_WIDTH  = 5;
constexpr uint8_t GLYPH_HEIGHT = 7;
constexpr char    FIRST_CHAR   = 0x20;  // ' '
constexpr char    LAST_CHAR    = 0x7E;  // '~'

// 対応外の文字なら nullptr を返す
const uint8_t* glyph(uint32_t codepoint);

}  // namespace font5x7
