#include "text.h"

#include "config.h"
#include "font5x7.h"
#include "font_misaki.h"

namespace text {

namespace {

constexpr uint8_t  CHAR_SPACING     = 1;  // 文字と文字の間の空き列
constexpr uint8_t  SPACE_WIDTH      = 3;  // 空白文字の幅 (5 だと間延びするため)
constexpr uint32_t REPLACEMENT_CHAR = '?';

// UTF-8 を 1 文字ずつ取り出す。p は次の文字の先頭まで進む。
// 壊れたバイト列は 1 バイト読み飛ばして REPLACEMENT_CHAR を返す (表示を止めないため)。
uint32_t nextCodepoint(const char*& p) {
    const uint8_t c0 = static_cast<uint8_t>(*p++);
    if (c0 < 0x80) {
        return c0;  // ASCII
    }
    uint8_t  extra;
    uint32_t cp;
    if ((c0 & 0xE0) == 0xC0) {
        extra = 1;
        cp    = c0 & 0x1F;
    } else if ((c0 & 0xF0) == 0xE0) {
        extra = 2;
        cp    = c0 & 0x0F;
    } else if ((c0 & 0xF8) == 0xF0) {
        extra = 3;
        cp    = c0 & 0x07;
    } else {
        return REPLACEMENT_CHAR;
    }
    for (uint8_t i = 0; i < extra; i++) {
        const uint8_t c = static_cast<uint8_t>(*p);
        if ((c & 0xC0) != 0x80) {
            return REPLACEMENT_CHAR;  // 途中で切れている (終端 '\0' もここで止まる)
        }
        cp = (cp << 6) | (c & 0x3F);
        p++;
    }
    return cp;
}

bool isDigit(uint32_t cp) {
    return cp >= '0' && cp <= '9';
}

// 描画する字形と、その中で実際に使う列の範囲 [first, first+count) を求める。
//   英数字 (ASCII) … 5x7 フォント。英字は空白列を詰めて (プロポーショナル)、
//                     27 列により多くの文字が入るようにする。
//                     数字は時計表示などで桁がガタつかないよう 5 列固定にする。
//   それ以外       … 美咲フォント (日本語・記号)。全角は 7 列固定で、文字間 1 列と合わせて
//                     8 列ごとに並ぶ (詰めると漢字の形が崩れて読みにくくなるため)。
//   どちらにも無い … '?' を表示
struct GlyphSpan {
    const uint8_t* columns;  // nullptr なら空白
    uint8_t        first;
    uint8_t        count;
};

GlyphSpan resolveGlyph(uint32_t cp) {
    if (cp == ' ') {
        return {nullptr, 0, SPACE_WIDTH};
    }
    const uint8_t* g = font5x7::glyph(cp);
    if (g == nullptr) {
        const uint8_t* cols;
        uint8_t        w;
        if (font_misaki::find(cp, cols, w)) {
            return {cols, 0, w};
        }
        g  = font5x7::glyph(REPLACEMENT_CHAR);
        cp = REPLACEMENT_CHAR;
    }
    if (isDigit(cp)) {
        return {g, 0, font5x7::GLYPH_WIDTH};
    }
    uint8_t first = 0;
    uint8_t last  = font5x7::GLYPH_WIDTH - 1;
    while (first < last && g[first] == 0) {
        first++;
    }
    while (last > first && g[last] == 0) {
        last--;
    }
    return {g, first, static_cast<uint8_t>(last - first + 1)};
}

}  // namespace

int16_t width(const char* utf8) {
    int16_t w = 0;
    bool    firstChar = true;
    while (*utf8 != '\0') {
        const GlyphSpan s = resolveGlyph(nextCodepoint(utf8));
        if (!firstChar) {
            w += CHAR_SPACING;
        }
        w += s.count;
        firstChar = false;
    }
    return w;
}

void draw(int16_t x, int16_t y, const char* utf8, display::Rgb color) {
    bool firstChar = true;
    while (*utf8 != '\0') {
        const GlyphSpan s = resolveGlyph(nextCodepoint(utf8));
        if (!firstChar) {
            x += CHAR_SPACING;
        }
        firstChar = false;

        // 画面より右に出たら以降は見えないので打ち切る (長い文字列でも処理を軽くする)
        if (x >= config::MATRIX_WIDTH) {
            break;
        }
        // 画面より左で完全に隠れている文字は描かずに進むだけ
        if (s.columns != nullptr && x + s.count > 0) {
            for (uint8_t col = 0; col < s.count; col++) {
                const uint8_t bits = s.columns[s.first + col];
                for (uint8_t row = 0; row < font5x7::GLYPH_HEIGHT; row++) {
                    if (bits & (1u << row)) {
                        display::setPixel(x + col, y + row, color);
                    }
                }
            }
        }
        x += s.count;
    }
}

}  // namespace text
