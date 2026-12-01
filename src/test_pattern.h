#pragma once
// Step 2 用のテストパターン。配線順・座標変換・色・電流リミッタを目で確認するためのもの。

#include <stdint.h>

namespace test_pattern {

// パターンを次に進める (押しボタン短押しで呼ぶ)
void next();

// 現在のパターン名 (ログ用)
const char* currentName();

// 現在時刻に応じたフレームを描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs);

}  // namespace test_pattern
