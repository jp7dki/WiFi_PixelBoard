#pragma once
// 文字列の描画。入力は UTF-8。
// 英数字は 5x7 フォント、日本語 (かな・漢字・記号) は美咲フォントで描く。
// どちらのフォントにも無い文字 (絵文字など) は '?' で表示する。

#include <stdint.h>

#include "display.h"

namespace text {

// 文字列を描画したときの横幅 [ピクセル]
int16_t width(const char* utf8);

// (x, y) を左上として文字列を描画する。画面外にはみ出した部分は自動で切り捨てられる。
void draw(int16_t x, int16_t y, const char* utf8, display::Rgb color);

}  // namespace text
