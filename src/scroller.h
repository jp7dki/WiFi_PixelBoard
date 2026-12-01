#pragma once
// 文字列の表示方法を自動で選ぶ:
//   画面 (27 列) に収まる → 中央に固定表示
//   収まらない            → 右から左へスクロール (左に消えたら右から再登場)

#include <stdint.h>

#include "display.h"

namespace scroller {

// 表示する文字列を設定する (内部にコピーするので呼び出し側のバッファは使い回してよい)。
// スクロール位置は先頭に戻る。
void setText(const char* utf8, uint32_t nowMs);

void setColor(display::Rgb color);

// 1 ピクセル進む間隔 [ms]。小さいほど速い。
void setStepMs(uint32_t stepMs);

// 現在時刻に応じたフレームを描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs);

bool isScrolling();

}  // namespace scroller
