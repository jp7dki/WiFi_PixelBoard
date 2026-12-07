#pragma once
// 雪のアニメーション。
// 奥の雪は小さく暗くゆっくり、手前の雪は明るく速く落ちる (奥行きを出すため)。
// 雪は左右にゆらゆら揺れながら、ときどき吹く風に流される。
// 地面 (一番下) には雪が少しずつ積もり、積もりすぎないよう少しずつ解ける。

#include <stdint.h>

namespace snow {

// 空を空にして最初から降らせる
void reset(uint32_t nowMs);

// 時間を進めて、現在の様子を描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs);

}  // namespace snow
