#include "test_pattern.h"

#include "config.h"
#include "display.h"

namespace test_pattern {

namespace {

using display::Rgb;

enum class Pattern : uint8_t {
    WiringChase,  // 配線順に 1 点が進む: 配線そのものの確認
    ColumnSweep,  // 縦線が左→右へ: 座標変換 (ジグザグ補正) の確認
    RowSweep,     // 横線が上→下へ: 同上
    ColorCycle,   // 全面 赤→緑→青→白: 各色の素子不良の確認
    AllWhite,     // 全面白: 最大電流・リミッタの確認
    Rainbow,      // 虹色グラデーション: 見た目の総合確認
    AllOff,       // 全消灯: 消え残り (データ化け) の確認
    Count,
};

const char* const NAMES[] = {
    "WIRING_CHASE", "COLUMN_SWEEP", "ROW_SWEEP", "COLOR_CYCLE",
    "ALL_WHITE",    "RAINBOW",      "ALL_OFF",
};

constexpr uint8_t FULL = 255;
constexpr Rgb WHITE = {FULL, FULL, FULL};
constexpr Rgb COLOR_CYCLE_COLORS[] = {
    {FULL, 0, 0}, {0, FULL, 0}, {0, 0, FULL}, WHITE,
};
constexpr uint8_t COLOR_CYCLE_COUNT =
    sizeof(COLOR_CYCLE_COLORS) / sizeof(COLOR_CYCLE_COLORS[0]);

// 各パターンの進む速さ
constexpr uint32_t CHASE_STEP_MS       = 60;    // 189個を約11秒で一周
constexpr uint32_t SWEEP_STEP_MS       = 150;
constexpr uint32_t COLOR_CYCLE_STEP_MS = 1000;
constexpr uint32_t RAINBOW_STEP_MS     = 20;

Pattern current = Pattern::WiringChase;

// 色相 (0〜255) → 鮮やかな色。虹表示用の簡易変換。
Rgb hueToRgb(uint8_t hue) {
    constexpr uint8_t SECTOR = 85;  // 256 を 3 区間に分ける
    if (hue < SECTOR) {
        return {static_cast<uint8_t>(FULL - hue * 3), static_cast<uint8_t>(hue * 3), 0};
    }
    if (hue < SECTOR * 2) {
        hue -= SECTOR;
        return {0, static_cast<uint8_t>(FULL - hue * 3), static_cast<uint8_t>(hue * 3)};
    }
    hue -= SECTOR * 2;
    return {static_cast<uint8_t>(hue * 3), 0, static_cast<uint8_t>(FULL - hue * 3)};
}

}  // namespace

void reset() {
    current = static_cast<Pattern>(0);
}

bool next() {
    const uint8_t n = static_cast<uint8_t>(current) + 1;
    const bool wrapped = n >= static_cast<uint8_t>(Pattern::Count);
    current = static_cast<Pattern>(wrapped ? 0 : n);
    return wrapped;
}

const char* currentName() {
    return NAMES[static_cast<uint8_t>(current)];
}

void render(uint32_t nowMs) {
    display::clear();

    switch (current) {
        case Pattern::WiringChase: {
            const uint16_t index = (nowMs / CHASE_STEP_MS) % config::LED_COUNT;
            display::setPixelByIndex(index, WHITE);
            break;
        }
        case Pattern::ColumnSweep: {
            const uint8_t x = (nowMs / SWEEP_STEP_MS) % config::MATRIX_WIDTH;
            for (uint8_t y = 0; y < config::MATRIX_HEIGHT; y++) {
                display::setPixel(x, y, {0, FULL, 0});
            }
            break;
        }
        case Pattern::RowSweep: {
            const uint8_t y = (nowMs / SWEEP_STEP_MS) % config::MATRIX_HEIGHT;
            for (uint8_t x = 0; x < config::MATRIX_WIDTH; x++) {
                display::setPixel(x, y, {0, 0, FULL});
            }
            break;
        }
        case Pattern::ColorCycle: {
            const uint8_t i = (nowMs / COLOR_CYCLE_STEP_MS) % COLOR_CYCLE_COUNT;
            display::fill(COLOR_CYCLE_COLORS[i]);
            break;
        }
        case Pattern::AllWhite:
            display::fill(WHITE);
            break;
        case Pattern::Rainbow: {
            // 列ごとに色相をずらし、時間とともに流す
            constexpr uint8_t HUE_PER_COLUMN = 256 / config::MATRIX_WIDTH;
            const uint8_t offset = nowMs / RAINBOW_STEP_MS;
            for (uint8_t x = 0; x < config::MATRIX_WIDTH; x++) {
                const Rgb c = hueToRgb(static_cast<uint8_t>(offset + x * HUE_PER_COLUMN));
                for (uint8_t y = 0; y < config::MATRIX_HEIGHT; y++) {
                    display::setPixel(x, y, c);
                }
            }
            break;
        }
        case Pattern::AllOff:
        default:
            break;  // clear() 済み
    }
}

}  // namespace test_pattern
