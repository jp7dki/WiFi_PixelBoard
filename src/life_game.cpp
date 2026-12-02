#include "life_game.h"

#include <Arduino.h>
#include <string.h>

#include "config.h"

namespace life_game {

namespace {

constexpr uint8_t W = config::MATRIX_WIDTH;
constexpr uint8_t H = config::MATRIX_HEIGHT;
static_assert(W <= 32, "1 行を uint32_t のビットで持つため、横は 32 以下であること");

// 盤面: 1 行 = uint32_t、bit x がセル (x, y)。189 セルが 28 バイトに収まる
struct Board {
    uint32_t rows[H];
};

// 同じ形の繰り返し (振動子・静止) を見つけるために覚えておく過去の盤面の数。
// この数までの周期の繰り返しを検出できる
constexpr uint8_t HISTORY = 16;

constexpr uint8_t PERCENT = 100;

// 生まれたばかりのセルの色 (指定色と白の中間にして、動きが分かるようにする)
constexpr uint8_t NEWBORN_WHITE_MIX = 128;  // 0〜255、大きいほど白に近い

Board    board;
Board    newborn;          // 直前の世代で生まれたセル (色分け用)
Board    history[HISTORY]; // 過去の盤面 (リングバッファ)
uint8_t  historyCount = 0;
uint8_t  historyHead  = 0;
uint16_t gen          = 0;
uint32_t lastStepMs   = 0;
bool     ending       = false;  // 終わりの形を見せている最中
uint32_t endingAtMs   = 0;

bool alive(const Board& b, int8_t x, int8_t y) {
    // 端をつなげる: -1 は反対側の端になる
    x = (x + W) % W;
    y = (y + H) % H;
    return (b.rows[y] >> x) & 1u;
}

uint8_t countNeighbors(const Board& b, uint8_t x, uint8_t y) {
    uint8_t n = 0;
    for (int8_t dy = -1; dy <= 1; dy++) {
        for (int8_t dx = -1; dx <= 1; dx++) {
            if ((dx != 0 || dy != 0) && alive(b, x + dx, y + dy)) {
                n++;
            }
        }
    }
    return n;
}

bool isEmpty(const Board& b) {
    for (uint8_t y = 0; y < H; y++) {
        if (b.rows[y] != 0) {
            return false;
        }
    }
    return true;
}

bool sameBoard(const Board& a, const Board& b) {
    return memcmp(a.rows, b.rows, sizeof(a.rows)) == 0;
}

// 過去に同じ形があったか (= 以後は同じ動きを繰り返すだけ)
bool seenBefore(const Board& b) {
    for (uint8_t i = 0; i < historyCount; i++) {
        if (sameBoard(history[i], b)) {
            return true;
        }
    }
    return false;
}

void remember(const Board& b) {
    history[historyHead] = b;
    historyHead          = (historyHead + 1) % HISTORY;
    if (historyCount < HISTORY) {
        historyCount++;
    }
}

void step() {
    Board next = {};
    Board born = {};
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            const uint8_t n   = countNeighbors(board, x, y);
            const bool    was = alive(board, x, y);
            const bool    now = was ? (n == 2 || n == 3) : (n == 3);
            if (now) {
                next.rows[y] |= 1u << x;
                if (!was) {
                    born.rows[y] |= 1u << x;
                }
            }
        }
    }
    remember(board);
    board   = next;
    newborn = born;
    gen++;
}

uint8_t mix(uint8_t from, uint8_t to, uint8_t amount) {
    return static_cast<uint8_t>(from + ((static_cast<int16_t>(to) - from) * amount) / 255);
}

}  // namespace

void reset(uint32_t nowMs) {
    memset(&board, 0, sizeof(board));
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            // esp_random() は Wi-Fi の無線ノイズを使う真の乱数なので、毎回違う配置になる
            if (esp_random() % PERCENT < config::LIFE_INITIAL_DENSITY) {
                board.rows[y] |= 1u << x;
            }
        }
    }
    memset(&newborn, 0, sizeof(newborn));
    historyCount = 0;
    historyHead  = 0;
    gen          = 0;
    lastStepMs   = nowMs;
    ending       = false;
}

void render(uint32_t nowMs, display::Rgb color) {
    if (ending) {
        // 終わりの形を少し見せてから、新しい配置でやり直す
        if (nowMs - endingAtMs >= config::LIFE_END_HOLD_MS) {
            Serial.printf("[life] restart after %u generations\n", gen);
            reset(nowMs);
        }
    } else if (nowMs - lastStepMs >= config::LIFE_STEP_MS) {
        lastStepMs = nowMs;
        step();
        if (isEmpty(board) || seenBefore(board) || gen >= config::LIFE_MAX_GENERATIONS) {
            ending     = true;
            endingAtMs = nowMs;
        }
    }

    constexpr uint8_t WHITE = 255;
    const display::Rgb bornColor = {mix(color.r, WHITE, NEWBORN_WHITE_MIX),
                                    mix(color.g, WHITE, NEWBORN_WHITE_MIX),
                                    mix(color.b, WHITE, NEWBORN_WHITE_MIX)};
    display::clear();
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            if (alive(board, x, y)) {
                display::setPixel(x, y, alive(newborn, x, y) ? bornColor : color);
            }
        }
    }
}

uint16_t generation() {
    return gen;
}

}  // namespace life_game
