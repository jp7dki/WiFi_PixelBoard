#pragma once
// LED への出力を担当するモジュール。
// 色データはいったんこのモジュール内のバッファに貯め、show() でまとめて送信する。
// 送信時に必ず「輝度 → 電流リミッタ」の順で補正するので、
// 呼び出し側は電流を気にせず本来の色で描画してよい。

#include <stdint.h>

namespace display {

struct Rgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// LED ドライバ (RMT) を初期化し、全消灯する
void begin();

// 画面座標 (x: 0=左, y: 0=上) で 1 ピクセルの色を設定する。範囲外は無視。
void setPixel(int16_t x, int16_t y, Rgb color);

// 配線順の番号 (0 = 左上の1個目) で 1 ピクセルの色を設定する (配線確認用)
void setPixelByIndex(uint16_t index, Rgb color);

// 全ピクセルを同じ色にする
void fill(Rgb color);

// 全ピクセルを消灯色にする (送信は show() で行う)
void clear();

// 全体の明るさ (0〜255)。show() 時に掛け算される。
void setBrightness(uint8_t value);
uint8_t brightness();

// バッファの内容を 輝度→電流リミッタ を通して LED に送信する。
// 送信自体はハードウェア (RMT) が行うので CPU はすぐ戻ってくる。
void show();

// 直近の show() で見積もった LED 電流 [mA] (リミッタ適用後)
uint32_t lastEstimatedCurrentMa();

// 直近の show() で電流リミッタが働いたか
bool isLimiting();

// 画面座標 → 配線順の番号。縦ジグザグ配線の変換をここ1か所に閉じ込める。
uint16_t xyToIndex(uint8_t x, uint8_t y);

}  // namespace display
