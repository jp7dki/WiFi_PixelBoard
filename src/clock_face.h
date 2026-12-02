#pragma once
// 時計の描画 (24 時間表示)。
//   秒あり "12:34:56" … 3x7 の細い数字で、幅ちょうど 27 列
//   秒なし "12:34"    … 5x7 の通常の数字で、コロンを 0.5 秒ごとに点滅

#include <stdint.h>

#include "display.h"

namespace clock_face {

// 現在時刻のフレームを描画バッファに書き込む (送信はしない)
void render(bool showSeconds, display::Rgb color);

}  // namespace clock_face
