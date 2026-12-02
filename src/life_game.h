#pragma once
// ライフゲーム (コンウェイのライフゲーム)。
//
// ルール: 各セルは周囲 8 マスの生きているセルの数で次の世代が決まる
//   生きているセル … 2 か 3 なら生き残る、それ以外は死ぬ (過疎・過密)
//   死んでいるセル … ちょうど 3 なら生まれる
//
// 盤面は上下・左右の端がつながったループ (トーラス) にしている。
// 27x7 の小さな画面でも、グライダーなどが端で消えずに流れ続けるため。

#include <stdint.h>

#include "display.h"

namespace life_game {

// ランダムな初期配置から始める
void reset(uint32_t nowMs);

// 時間が来ていれば 1 世代進め、現在の盤面を描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs, display::Rgb color);

// 現在の世代数 (ログ用)
uint16_t generation();

}  // namespace life_game
