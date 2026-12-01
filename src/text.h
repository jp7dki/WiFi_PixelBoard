#pragma once
// 文字列の描画。入力は UTF-8 (Web から日本語が来ても壊れないよう今から UTF-8 前提にしておく)。
// 現状 ASCII 以外の文字は '?' で表示する (日本語フォントは Step 4 で追加)。

#include <stdint.h>

#include "display.h"

namespace text {

// 文字列を描画したときの横幅 [ピクセル]
int16_t width(const char* utf8);

// (x, y) を左上として文字列を描画する。画面外にはみ出した部分は自動で切り捨てられる。
void draw(int16_t x, int16_t y, const char* utf8, display::Rgb color);

}  // namespace text
