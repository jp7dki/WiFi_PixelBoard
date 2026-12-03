#include "snake.h"

#include <Arduino.h>
#include <string.h>

#include "config.h"
#include "scroller.h"
#include "settings.h"

namespace snake {

namespace {

constexpr uint8_t  W         = config::MATRIX_WIDTH;
constexpr uint8_t  H         = config::MATRIX_HEIGHT;
constexpr uint16_t MAX_CELLS = config::LED_COUNT;  // 体が画面を埋め尽くすまで伸びられる

enum class State : uint8_t {
    Title,     // 「SNAKE  HI 12  レバーでスタート」
    Playing,
    Dying,     // 当たった瞬間: 体を点滅させる
    GameOver,  // 「GAME OVER  SCORE 5  HI 12」
};

// 向き: 時計回りの順に並べる (右に曲がる = +1, 左に曲がる = -1)
enum Dir : uint8_t { RIGHT = 0, DOWN = 1, LEFT = 2, UP = 3 };
constexpr uint8_t DIR_COUNT = 4;
constexpr int8_t  DX[DIR_COUNT] = {1, 0, -1, 0};
constexpr int8_t  DY[DIR_COUNT] = {0, 1, 0, -1};

struct Cell {
    int8_t x;
    int8_t y;
};

// 体は「頭から尻尾まで」をリングバッファで持つ (伸び縮みで全体をずらさなくて済む)
Cell     body[MAX_CELLS];
uint16_t headIndex = 0;  // body 内の頭の位置
uint16_t length    = 0;

// 1 マス進む間にレバーが 2 回倒されても取りこぼさないよう、曲がる予約を 2 つまで貯める
constexpr uint8_t TURN_QUEUE = 2;
int8_t   turns[TURN_QUEUE];
uint8_t  turnCount = 0;

State    state       = State::Title;
uint8_t  dir         = RIGHT;
Cell     food        = {0, 0};
uint16_t score       = 0;
uint16_t highScore   = 0;
bool     newRecord   = false;
uint32_t stepMs      = config::SNAKE_STEP_MS_START;
uint32_t lastStepMs  = 0;
uint32_t stateAtMs   = 0;
char     message[64];

constexpr uint32_t DYING_MS          = 1500;  // 当たった後に点滅を見せる時間
constexpr uint32_t DYING_BLINK_MS    = 150;
constexpr uint32_t FOOD_BLINK_MS     = 250;
constexpr display::Rgb FOOD_COLOR    = {255, 0, 0};
constexpr display::Rgb FOOD_DIM      = {90, 0, 0};
constexpr display::Rgb HEAD_COLOR    = {255, 255, 255};
constexpr uint8_t TAIL_MIN_LEVEL     = 70;  // 尻尾側の明るさ (頭 = 255) 。体の向きが分かるように

Cell& cellAt(uint16_t i) {  // i = 0 が頭、length-1 が尻尾
    return body[(headIndex + MAX_CELLS - i) % MAX_CELLS];
}

bool occupied(int8_t x, int8_t y, bool ignoreTail) {
    const uint16_t n = ignoreTail ? length - 1 : length;
    for (uint16_t i = 0; i < n; i++) {
        const Cell& c = cellAt(i);
        if (c.x == x && c.y == y) {
            return true;
        }
    }
    return false;
}

// 空いているマスからランダムに餌を置く。空きが無ければ false (= 画面を埋め尽くした)
bool placeFood() {
    const uint16_t freeCells = MAX_CELLS - length;
    if (freeCells == 0) {
        return false;
    }
    uint16_t pick = esp_random() % freeCells;
    for (int8_t y = 0; y < H; y++) {
        for (int8_t x = 0; x < W; x++) {
            if (!occupied(x, y, false)) {
                if (pick == 0) {
                    food = {x, y};
                    return true;
                }
                pick--;
            }
        }
    }
    return false;
}

void setState(State s, uint32_t now) {
    state     = s;
    stateAtMs = now;
    if (s == State::Title) {
        snprintf(message, sizeof(message), "SNAKE  HI %u  レバーでスタート", highScore);
        scroller::setText(message, now);
    } else if (s == State::GameOver) {
        snprintf(message, sizeof(message), "GAME OVER  SCORE %u  %s%u", score,
                 newRecord ? "NEW RECORD! HI " : "HI ", highScore);
        scroller::setText(message, now);
    }
}

void startGame(uint32_t now) {
    // 中央の行に、右向きで置く
    length    = config::SNAKE_START_LENGTH;
    headIndex = length - 1;
    const int8_t y = H / 2;
    for (uint16_t i = 0; i < length; i++) {
        body[i] = {static_cast<int8_t>(2 + i), y};  // body[length-1] が頭
    }
    dir        = RIGHT;
    turnCount  = 0;
    score      = 0;
    newRecord  = false;
    stepMs     = config::SNAKE_STEP_MS_START;
    lastStepMs = now;
    placeFood();
    setState(State::Playing, now);
    Serial.println("[snake] start");
}

void gameOver(uint32_t now) {
    if (score > highScore) {
        highScore = score;
        newRecord = true;
        settings::saveSnakeHighScore(highScore);  // 記録更新時だけ書き込む
    }
    Serial.printf("[snake] game over: score=%u high=%u\n", score, highScore);
    setState(State::Dying, now);
}

void step(uint32_t now) {
    if (turnCount > 0) {
        dir = (dir + DIR_COUNT + turns[0]) % DIR_COUNT;
        turns[0]  = turns[1];
        turnCount--;
    }

    const Cell& head = cellAt(0);
    int8_t nx = head.x + DX[dir];
    int8_t ny = head.y + DY[dir];
    if (config::SNAKE_WRAP) {
        nx = (nx + W) % W;
        ny = (ny + H) % H;
    } else if (nx < 0 || ny < 0 || nx >= W || ny >= H) {
        gameOver(now);
        return;
    }

    const bool eating = (nx == food.x && ny == food.y);
    // 食べないときは尻尾が同時に動くので、今の尻尾の位置へは進んでよい
    if (occupied(nx, ny, !eating)) {
        gameOver(now);
        return;
    }

    headIndex = (headIndex + 1) % MAX_CELLS;
    body[headIndex] = {nx, ny};
    if (eating) {
        length++;
        score++;
        if (stepMs > config::SNAKE_STEP_MS_MIN + config::SNAKE_SPEEDUP_MS) {
            stepMs -= config::SNAKE_SPEEDUP_MS;
        } else {
            stepMs = config::SNAKE_STEP_MS_MIN;
        }
        if (!placeFood()) {
            gameOver(now);  // 画面を埋め尽くした (完全制覇)
        }
    }
}

void drawSnake(display::Rgb color) {
    for (uint16_t i = length; i-- > 0;) {  // 尻尾から描き、頭を最後に上書き
        const Cell& c = cellAt(i);
        if (i == 0) {
            display::setPixel(c.x, c.y, HEAD_COLOR);
            continue;
        }
        // 頭に近いほど明るく
        const uint8_t level = 255 - (255 - TAIL_MIN_LEVEL) * i / (length > 1 ? length - 1 : 1);
        display::setPixel(c.x, c.y,
                          {static_cast<uint8_t>(color.r * level / 255),
                           static_cast<uint8_t>(color.g * level / 255),
                           static_cast<uint8_t>(color.b * level / 255)});
    }
}

}  // namespace

void enter(uint32_t nowMs) {
    highScore = settings::loadSnakeHighScore();
    setState(State::Title, nowMs);
}

void onLever(bool clockwise, uint32_t nowMs) {
    switch (state) {
        case State::Title:
            startGame(nowMs);
            break;
        case State::GameOver:
            if (nowMs - stateAtMs >= config::SNAKE_INPUT_GUARD_MS) {
                startGame(nowMs);
            }
            break;
        case State::Playing:
            if (turnCount < TURN_QUEUE) {
                turns[turnCount++] = clockwise ? 1 : -1;
            }
            break;
        case State::Dying:
            break;
    }
}

void render(uint32_t nowMs, display::Rgb color) {
    switch (state) {
        case State::Title:
        case State::GameOver:
            scroller::render(nowMs);
            return;

        case State::Playing:
            if (nowMs - lastStepMs >= stepMs) {
                lastStepMs = nowMs;
                step(nowMs);
            }
            break;

        case State::Dying:
            if (nowMs - stateAtMs >= DYING_MS) {
                setState(State::GameOver, nowMs);
                scroller::render(nowMs);
                return;
            }
            break;
    }

    display::clear();
    const bool blinkOn = ((nowMs / FOOD_BLINK_MS) % 2) == 0;
    if (state == State::Playing) {
        display::setPixel(food.x, food.y, blinkOn ? FOOD_COLOR : FOOD_DIM);
        drawSnake(color);
    } else {
        // 当たった瞬間: 体を赤白で点滅
        const bool on = ((nowMs - stateAtMs) / DYING_BLINK_MS) % 2 == 0;
        drawSnake(on ? FOOD_COLOR : color);
    }
}

}  // namespace snake
