#pragma once
// LED への出力を担当するモジュール。
// 色データはいったんこのモジュール内のバッファに貯め、show() でまとめて送信する。
// 送信時に必ず電流リミッタを通すので、呼び出し側は電流を気にしなくてよい。

#include <stdint.h>

namespace display {

struct Rgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// LED ドライバ (RMT) を初期化し、全消灯する
void begin();

// 配線順の番号 (0 = 左上の1個目) で 1 ピクセルの色を設定する
void setPixelByIndex(uint16_t index, Rgb color);

// 全ピクセルを消灯色にする (送信は show() で行う)
void clear();

// バッファの内容を電流リミッタを通して LED に送信する。
// 送信自体はハードウェア (RMT) が行うので CPU はすぐ戻ってくる。
void show();

// 直近の show() で見積もった LED 電流 [mA] (リミッタ適用後)
uint32_t lastEstimatedCurrentMa();

}  // namespace display
