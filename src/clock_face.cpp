#include "clock_face.h"

#include "config.h"
#include "font5x7.h"
#include "time_keeper.h"

namespace clock_face {

namespace {

// 3x7 の細い数字 (秒あり表示専用)。1 バイト = 1 列、bit0 が一番上の行。
// 5x7 だと "12:34:56" が 33 列になり 27 列に収まらないため専用に用意した。
constexpr uint8_t NARROW_WIDTH = 3;
const uint8_t NARROW_DIGITS[10][NARROW_WIDTH] = {
    {0x3E, 0x41, 0x3E},  // 0
    {0x42, 0x7F, 0x40},  // 1
    {0x79, 0x49, 0x4F},  // 2
    {0x49, 0x49, 0x7F},  // 3
    {0x0F, 0x08, 0x7F},  // 4
    {0x4F, 0x49, 0x79},  // 5
    {0x7F, 0x49, 0x79},  // 6
    {0x01, 0x01, 0x7F},  // 7
    {0x7F, 0x49, 0x7F},  // 8
    {0x4F, 0x49, 0x7F},  // 9
};
// 1 列のコロン (上から 3 行目と 5 行目)
constexpr uint8_t NARROW_COLON = 0x14;

// 5x7 フォントの ':' から実際にドットがある 2 列だけ使う
constexpr uint8_t WIDE_COLON_FIRST_COL = 1;
constexpr uint8_t WIDE_COLON_WIDTH     = 2;

constexpr uint8_t  GAP             = 1;  // 文字間の空き列
constexpr uint8_t  GLYPH_ROWS      = 7;
constexpr uint32_t BLINK_ON_USEC   = 500000;  // 秒の前半 0.5 秒だけコロンを点灯

// 1 列分のビットを縦に描く
void drawColumn(int16_t x, uint8_t bits, display::Rgb color) {
    for (uint8_t row = 0; row < GLYPH_ROWS; row++) {
        if (bits & (1u << row)) {
            display::setPixel(x, row, color);
        }
    }
}

// 複数列を描いて、次の描画位置を返す
int16_t drawColumns(int16_t x, const uint8_t* cols, uint8_t count, display::Rgb color) {
    for (uint8_t i = 0; i < count; i++) {
        drawColumn(x + i, cols[i], color);
    }
    return x + count + GAP;
}

int16_t drawNarrowNumber(int16_t x, int value, display::Rgb color) {
    x = drawColumns(x, NARROW_DIGITS[value / 10], NARROW_WIDTH, color);
    return drawColumns(x, NARROW_DIGITS[value % 10], NARROW_WIDTH, color);
}

int16_t drawWideNumber(int16_t x, int value, display::Rgb color) {
    x = drawColumns(x, font5x7::glyph('0' + value / 10), font5x7::GLYPH_WIDTH, color);
    return drawColumns(x, font5x7::glyph('0' + value % 10), font5x7::GLYPH_WIDTH, color);
}

// 秒あり: 3+1+3 +1+1+1 +3+1+3 +1+1+1 +3+1+3 = 27 列
constexpr int16_t WIDTH_WITH_SECONDS =
    3 * (2 * NARROW_WIDTH + GAP) + 2 * (1 + 2 * GAP);
// 秒なし: 5+1+5 +1+2+1 +5+1+5 = 26 列
constexpr int16_t WIDTH_WITHOUT_SECONDS =
    2 * (2 * font5x7::GLYPH_WIDTH + GAP) + WIDE_COLON_WIDTH + 2 * GAP;

static_assert(WIDTH_WITH_SECONDS <= config::MATRIX_WIDTH, "秒あり表示が画面に収まらない");
static_assert(WIDTH_WITHOUT_SECONDS <= config::MATRIX_WIDTH, "秒なし表示が画面に収まらない");

void renderUnknown(display::Rgb color) {
    // 時刻が未取得: "--:--" の代わりに中央に横棒を 2 つ出す
    constexpr uint8_t DASH = 0x08;  // 中央の行だけ
    const uint8_t dash[font5x7::GLYPH_WIDTH] = {DASH, DASH, DASH, DASH, DASH};
    int16_t x = (config::MATRIX_WIDTH - WIDTH_WITHOUT_SECONDS) / 2;
    x = drawColumns(x, dash, font5x7::GLYPH_WIDTH, color);
    x = drawColumns(x, dash, font5x7::GLYPH_WIDTH, color);
    x = drawColumns(x, font5x7::glyph(':') + WIDE_COLON_FIRST_COL, WIDE_COLON_WIDTH, color);
    x = drawColumns(x, dash, font5x7::GLYPH_WIDTH, color);
    drawColumns(x, dash, font5x7::GLYPH_WIDTH, color);
}

}  // namespace

void render(bool showSeconds, display::Rgb color) {
    display::clear();

    if (!time_keeper::isValid()) {
        renderUnknown(color);
        return;
    }

    struct tm t;
    uint32_t  usec;
    time_keeper::now(t, usec);

    if (showSeconds) {
        int16_t x = (config::MATRIX_WIDTH - WIDTH_WITH_SECONDS) / 2;
        x = drawNarrowNumber(x, t.tm_hour, color);
        x = drawColumns(x, &NARROW_COLON, 1, color);
        x = drawNarrowNumber(x, t.tm_min, color);
        x = drawColumns(x, &NARROW_COLON, 1, color);
        drawNarrowNumber(x, t.tm_sec, color);
        return;
    }

    int16_t x = (config::MATRIX_WIDTH - WIDTH_WITHOUT_SECONDS) / 2;
    x = drawWideNumber(x, t.tm_hour, color);
    if (usec < BLINK_ON_USEC) {
        drawColumns(x, font5x7::glyph(':') + WIDE_COLON_FIRST_COL, WIDE_COLON_WIDTH, color);
    }
    x += WIDE_COLON_WIDTH + GAP;
    drawWideNumber(x, t.tm_min, color);
}

}  // namespace clock_face
