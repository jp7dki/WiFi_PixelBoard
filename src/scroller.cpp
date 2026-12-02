#include "scroller.h"

#include <string.h>

#include "config.h"
#include "text.h"

namespace scroller {

namespace {

char         buffer[config::TEXT_MAX_BYTES + 1] = "";
int16_t      textWidth = 0;
display::Rgb color     = {config::TEXT_COLOR_DEFAULT_R, config::TEXT_COLOR_DEFAULT_G,
                          config::TEXT_COLOR_DEFAULT_B};
uint32_t     stepMs    = config::SCROLL_STEP_MS_DEFAULT;
uint32_t     startMs   = 0;

// 文字列の上下位置。フォントの高さ = 表示板の高さなので 0 (上端) から描く。
constexpr int16_t TEXT_Y = 0;

}  // namespace

void setText(const char* utf8, uint32_t nowMs) {
    // 長すぎる文字列は切り詰める。UTF-8 の途中で切ると文字化けするので、
    // 文字の先頭バイト (10xxxxxx 以外) の位置まで戻してから切る。
    size_t len = strlen(utf8);
    if (len > config::TEXT_MAX_BYTES) {
        len = config::TEXT_MAX_BYTES;
        while (len > 0 && (static_cast<uint8_t>(utf8[len]) & 0xC0) == 0x80) {
            len--;
        }
    }
    memcpy(buffer, utf8, len);
    buffer[len] = '\0';

    textWidth = text::width(buffer);
    startMs   = nowMs;
}

void setColor(display::Rgb c) {
    color = c;
}

void setStepMs(uint32_t ms) {
    stepMs = (ms == 0) ? 1 : ms;  // 0 除算防止
}

bool isScrolling() {
    return textWidth > config::MATRIX_WIDTH;
}

void render(uint32_t nowMs) {
    display::clear();

    if (!isScrolling()) {
        const int16_t x = (config::MATRIX_WIDTH - textWidth) / 2;
        text::draw(x, TEXT_Y, buffer, color);
        return;
    }

    // 経過時間から位置を計算する。フレームごとに 1 ずつ足す方式と違い、
    // Wi-Fi 処理などで loop() が一瞬遅れても速度がブレない。
    // 1 周 = 右端の外から登場して、左端の外へ完全に消えるまで。
    const uint32_t cycle  = config::MATRIX_WIDTH + textWidth;
    const uint32_t offset = ((nowMs - startMs) / stepMs) % cycle;
    const int16_t  x      = config::MATRIX_WIDTH - static_cast<int16_t>(offset);
    text::draw(x, TEXT_Y, buffer, color);
}

}  // namespace scroller
