#pragma once
// 花火のスクリーンセーバー。
// 下から打ち上がった玉が上空で弾け、色とりどりの星が球状に広がってから垂れ下がって消えていく。
// 粒の軌跡は「前のコマを少しずつ暗くして重ねる」ことで残像として表現する。

#include <stdint.h>

namespace fireworks {

// 夜空を空にして最初から始める
void reset(uint32_t nowMs);

// 時間を進めて、現在の様子を描画バッファに書き込む (送信はしない)
void render(uint32_t nowMs);

}  // namespace fireworks
