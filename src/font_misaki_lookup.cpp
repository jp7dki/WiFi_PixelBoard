#include "font_misaki.h"

namespace font_misaki {

bool find(uint32_t codepoint, const uint8_t*& cols, uint8_t& width) {
    // 約 7000 文字を二分探索 (最大 13 回の比較で見つかる)
    int32_t lo = 0;
    int32_t hi = static_cast<int32_t>(GLYPH_COUNT) - 1;
    while (lo <= hi) {
        const int32_t mid = (lo + hi) / 2;
        const uint32_t c  = CODES[mid];
        if (c == codepoint) {
            cols  = GLYPHS[mid];
            width = WIDTHS[mid];
            return true;
        }
        if (c < codepoint) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return false;
}

}  // namespace font_misaki
