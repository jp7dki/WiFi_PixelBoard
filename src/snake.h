#pragma once
// スネークゲーム。
//   レバー CW (右) … 進行方向から見て右に曲がる
//   レバー CCW (左) … 進行方向から見て左に曲がる
// 餌 (赤く点滅) を食べると 1 マス伸び、少し速くなる。自分の体に当たると終わり。
// タイトル画面・ゲームオーバー画面でレバーを倒すとゲーム開始。

#include <stdint.h>

#include "display.h"

namespace snake {

// モードに入ったとき (タイトル画面から始める)
void enter(uint32_t nowMs);

// レバー操作。clockwise = true なら右 (CW)
void onLever(bool clockwise, uint32_t nowMs);

// 時間を進めて描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs, display::Rgb color);

}  // namespace snake
