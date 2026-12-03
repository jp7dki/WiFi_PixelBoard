#pragma once
// お絵かき: スマホの /draw ページで描いた 27x7 の絵を表示する。
// 絵は NVS に保存するので電源を切っても残る (描き終えて少したってからまとめて保存)。

#include <stddef.h>
#include <stdint.h>

#include "config.h"

namespace drawing {

// 1 コマ分のデータ量 (R, G, B を左上から横方向に並べる)
constexpr size_t BYTES = static_cast<size_t>(config::LED_COUNT) * 3;

// NVS から絵を読み込む
void begin();

// 新しい絵を受け取る (保存は少し後で行う)
void set(const uint8_t* rgb, uint32_t nowMs);

// 現在の絵 (BYTES バイト)
const uint8_t* pixels();

// 保存時刻になっていれば NVS に書き込む (loop() から毎回呼ぶ)
void update(uint32_t nowMs);

// 保存待ちがあれば今すぐ保存する (再起動の直前に呼ぶ)
void flush();

// 描画バッファに書き込む (送信はしない)
void render();

}  // namespace drawing
