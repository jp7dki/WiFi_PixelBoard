#include "snow.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "display.h"

namespace snow {

namespace {

constexpr uint8_t W = config::MATRIX_WIDTH;
constexpr uint8_t H = config::MATRIX_HEIGHT;

// ---- 雪の動き (単位: ピクセル, 秒) ----
// 1 粒ごとに「奥行き」d (0 = 奥, 1 = 手前) を持たせ、速さ・明るさ・揺れ幅を d で変える。
// 本物の雪も、近くの雪ほど速く大きく動いて見え、遠くの雪はゆっくり小さく見える
constexpr float FALL_SPEED_FAR   = 0.8f;   // 奥の雪が落ちる速さ [px/s]
constexpr float FALL_SPEED_NEAR  = 2.6f;   // 手前の雪が落ちる速さ [px/s]
constexpr float FALL_JITTER      = 0.15f;  // 落ちる速さのばらつき (割合)
constexpr float SWAY_MIN         = 0.3f;   // 左右に揺れる速さの最大値の範囲 [px/s]
constexpr float SWAY_MAX         = 1.0f;
constexpr float SWAY_FREQ_MIN    = 1.0f;   // 揺れの速さ [rad/s] (1 往復 ≒ 2.5〜6 秒)
constexpr float SWAY_FREQ_MAX    = 2.5f;
constexpr float LEVEL_FAR        = 0.3f;   // 奥の雪の明るさ (0〜1)
constexpr float LEVEL_NEAR       = 0.85f;  // 手前の雪の明るさ
constexpr float NEAR_DEPTH       = 0.5f;   // これより手前の雪だけが地面に積もる (奥の雪は地面の向こうへ消える)
constexpr float MAX_DT           = 0.05f;  // 処理が遅れても 1 回に進める時間の上限 [s]

// ---- 風 ----
// ときどき風向きと強さを変え、ゆっくりその風に近づける (急に変わると不自然なため)
constexpr float    WIND_MAX       = 1.6f;  // 一番強い風 [px/s]
constexpr float    WIND_TAU       = 2.0f;  // 新しい風に近づく速さ (時定数) [s]
constexpr uint32_t WIND_CHANGE_MIN_MS = 4000;   // 風が変わる間隔 [ms]
constexpr uint32_t WIND_CHANGE_MAX_MS = 10000;

// ---- 降り方の強さ ----
constexpr uint32_t INTENSITY_CHANGE_MIN_MS = 8000;   // 小降り⇔大降りが変わる間隔 [ms]
constexpr uint32_t INTENSITY_CHANGE_MAX_MS = 20000;
constexpr uint32_t SPAWN_INTERVAL_MS       = 150;    // 雪を増やすときは少しずつ (一度に増えると不自然)

// ---- 積雪 ----
// 手前の雪が 1 粒落ちるごとに少し積もり、積もった高さに比例して解ける。
// 大降りのときは高く、小降りのときは低いところで釣り合う
constexpr float PILE_PER_FLAKE  = 0.2f;    // 1 粒で積もる高さ [段]
constexpr float MELT_RATE       = 0.03f;   // 1 秒あたり、積もった高さのこの割合が解ける
constexpr float PILE_SLIDE      = 0.6f;    // 隣との段差がこれを超えたら崩れて隣へ流れる [段]
constexpr float PILE_LEVEL      = 0.45f;   // 積もった雪の明るさ (降る雪より控えめにして主役を目立たせる)

constexpr uint8_t  MAX_FLAKES = config::SNOW_FLAKES_MAX;
constexpr uint32_t MS_PER_SEC = 1000;
constexpr float    TWO_PI_F   = 6.2831853f;

// 雪の色: 手前は真っ白、奥は少し青みがかった色にして遠さを出す
constexpr float NEAR_RGB[3] = {255, 255, 255};
constexpr float FAR_RGB[3]  = {150, 180, 255};
constexpr float PILE_RGB[3] = {210, 225, 255};

struct Flake {
    bool  active;
    float x, y;
    float depth;      // 0 = 奥, 1 = 手前
    float vy;         // 落ちる速さ
    float sway;       // 揺れの大きさ [px/s]
    float swayFreq;   // 揺れの速さ [rad/s]
    float phase;      // 揺れの位相
};

Flake    flakes[MAX_FLAKES];
float    pile[W];                 // 各列に積もった高さ [段]
float    canvas[H][W][3];         // 1 コマ分の明るさを足し合わせる場所
float    wind        = 0;         // いまの風 [px/s] (正 = 右向き)
float    windTarget  = 0;
uint8_t  targetCount = 0;         // いま降らせたい雪の数
uint32_t lastMs = 0, nextWindMs = 0, nextIntensityMs = 0, nextSpawnMs = 0;

float randf(float lo, float hi) {
    // esp_random() は 32bit の乱数。0〜1 に直してから範囲に合わせる
    return lo + (hi - lo) * (esp_random() / 4294967295.0f);
}

uint32_t randRange(uint32_t lo, uint32_t hi) {
    return lo + esp_random() % (hi - lo + 1);
}

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

// 新しい雪を 1 粒作る。y を指定しないときは画面のすぐ上から降らせる
void spawn(Flake& f, float y) {
    f.active   = true;
    f.depth    = randf(0, 1);
    f.x        = randf(0, W);
    f.y        = y;
    f.vy       = lerp(FALL_SPEED_FAR, FALL_SPEED_NEAR, f.depth) *
                 randf(1.0f - FALL_JITTER, 1.0f + FALL_JITTER);
    f.sway     = randf(SWAY_MIN, SWAY_MAX) * lerp(0.5f, 1.0f, f.depth);
    f.swayFreq = randf(SWAY_FREQ_MIN, SWAY_FREQ_MAX);
    f.phase    = randf(0, TWO_PI_F);
}

uint8_t activeCount() {
    uint8_t n = 0;
    for (const Flake& f : flakes) {
        n += f.active ? 1 : 0;
    }
    return n;
}

// 1 マスに光を足す
void addToCell(int x, int y, const float rgb[3], float level) {
    // 横は画面の端がつながっている (風で右へ流れた雪は左から入ってくる)
    x = (x % W + W) % W;
    if (y < 0 || y >= H || level <= 0) {
        return;
    }
    for (uint8_t c = 0; c < 3; c++) {
        canvas[y][x][c] += rgb[c] * level;
    }
}

// 隣のマスへ分ける割合を「近い方へ寄せる」。均等に分けると雪が 2x2 のぼやけた塊に見えるので、
// ほとんどの間は 1 マスだけを光らせ、マスの境目を通るときだけ隣と分け合う
float sharpen(float a) {
    const float a3 = a * a * a;
    const float b  = 1 - a;
    const float b3 = b * b * b;
    return a3 / (a3 + b3);
}

// 雪の光を、位置に応じて周りの 4 マスに分けて置く。
// ゆっくり落ちる雪がマスの間をなめらかに動いて見える (1 マスずつカクカク動かない)
void addLight(float fx, float fy, const float rgb[3], float level) {
    const float x0f = floorf(fx);
    const float y0f = floorf(fy);
    const float ax  = sharpen(fx - x0f);
    const float ay  = sharpen(fy - y0f);
    const int   x0  = static_cast<int>(x0f);
    const int   y0  = static_cast<int>(y0f);
    addToCell(x0,     y0,     rgb, level * (1 - ax) * (1 - ay));
    addToCell(x0 + 1, y0,     rgb, level * ax * (1 - ay));
    addToCell(x0,     y0 + 1, rgb, level * (1 - ax) * ay);
    addToCell(x0 + 1, y0 + 1, rgb, level * ax * ay);
}

void updateWeather(uint32_t nowMs, float dt) {
    if (static_cast<int32_t>(nowMs - nextWindMs) >= 0) {
        // 2 乗して弱い風を出やすくする (いつも強風だと落ち着かない)
        const float r = randf(-1, 1);
        windTarget = WIND_MAX * r * fabsf(r);
        nextWindMs = nowMs + randRange(WIND_CHANGE_MIN_MS, WIND_CHANGE_MAX_MS);
    }
    wind += (windTarget - wind) * (1.0f - expf(-dt / WIND_TAU));

    if (static_cast<int32_t>(nowMs - nextIntensityMs) >= 0) {
        targetCount     = randRange(config::SNOW_FLAKES_MIN, config::SNOW_FLAKES_MAX);
        nextIntensityMs = nowMs + randRange(INTENSITY_CHANGE_MIN_MS, INTENSITY_CHANGE_MAX_MS);
    }
    // 少なければ少しずつ増やす (多すぎるときは、画面の下に着いた雪を補充しないことで減らす)
    if (activeCount() < targetCount && static_cast<int32_t>(nowMs - nextSpawnMs) >= 0) {
        for (Flake& f : flakes) {
            if (!f.active) {
                spawn(f, -1.0f);
                break;
            }
        }
        nextSpawnMs = nowMs + SPAWN_INTERVAL_MS;
    }
}

void updateFlakes(float dt) {
    bool tooMany = activeCount() > targetCount;
    for (Flake& f : flakes) {
        if (!f.active) {
            continue;
        }
        f.phase += f.swayFreq * dt;
        if (f.phase > TWO_PI_F) {
            f.phase -= TWO_PI_F;
        }
        // 奥の雪ほど風の影響が小さく見える
        f.x += (wind * lerp(0.4f, 1.0f, f.depth) + f.sway * sinf(f.phase)) * dt;
        f.x  = fmodf(f.x + W, W);
        f.y += f.vy * dt;

        // 地面 (積もった雪の上) に着いたか
        const int  col    = static_cast<int>(f.x + 0.5f) % W;
        const bool isNear = f.depth >= NEAR_DEPTH;
        const float ground = isNear ? H - pile[col] : H;
        if (f.y + 0.5f >= ground) {
            if (isNear && config::SNOW_PILE_MAX > 0) {
                pile[col] += PILE_PER_FLAKE;
                if (pile[col] > config::SNOW_PILE_MAX) {
                    pile[col] = config::SNOW_PILE_MAX;
                }
            }
            // 減らしたいときは補充しない。それ以外は上から降らせ直す
            if (tooMany) {
                f.active = false;
                tooMany  = activeCount() > targetCount;
            } else {
                spawn(f, -1.0f);
            }
        }
    }
}

void updatePile(float dt) {
    const float keep = expf(-MELT_RATE * dt);
    for (uint8_t x = 0; x < W; x++) {
        pile[x] *= keep;
    }
    // 段差が大きいところは崩して隣へ流す (1 列だけ高く尖った山にならないように)
    for (uint8_t x = 0; x < W; x++) {
        const uint8_t right = (x + 1) % W;
        const float   diff  = pile[x] - pile[right];
        if (fabsf(diff) > PILE_SLIDE) {
            const float move = (fabsf(diff) - PILE_SLIDE) * 0.5f * (diff > 0 ? 1 : -1);
            pile[x]     -= move;
            pile[right] += move;
        }
    }
}

void draw() {
    memset(canvas, 0, sizeof(canvas));
    for (const Flake& f : flakes) {
        if (!f.active) {
            continue;
        }
        float rgb[3];
        for (uint8_t c = 0; c < 3; c++) {
            rgb[c] = lerp(FAR_RGB[c], NEAR_RGB[c], f.depth);
        }
        addLight(f.x, f.y, rgb, lerp(LEVEL_FAR, LEVEL_NEAR, f.depth));
    }
    // 積もった雪は手前にあるので、奥の雪より上に描く (奥の雪は積雪の向こうに隠れる)
    for (uint8_t x = 0; x < W; x++) {
        for (uint8_t k = 0; k < H; k++) {
            float fill = pile[x] - k;  // この段がどれだけ埋まっているか (0〜1)
            if (fill <= 0) {
                break;
            }
            fill = fill > 1 ? 1 : fill;
            const uint8_t y = H - 1 - k;
            for (uint8_t c = 0; c < 3; c++) {
                // 埋まっている割合だけ積雪の色に置き換える
                canvas[y][x][c] = lerp(canvas[y][x][c], PILE_RGB[c] * PILE_LEVEL, fill);
            }
        }
    }
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            uint8_t px[3];
            for (uint8_t c = 0; c < 3; c++) {
                const float v = canvas[y][x][c];
                px[c] = v > 255 ? 255 : static_cast<uint8_t>(v);
            }
            display::setPixel(x, y, {px[0], px[1], px[2]});
        }
    }
}

}  // namespace

void reset(uint32_t nowMs) {
    memset(flakes, 0, sizeof(flakes));
    memset(pile, 0, sizeof(pile));
    wind = windTarget = 0;
    targetCount = (config::SNOW_FLAKES_MIN + config::SNOW_FLAKES_MAX) / 2;
    // 始めから画面全体に雪がある状態にする (上から降り始めるのを待たなくてよいように)
    for (uint8_t i = 0; i < targetCount; i++) {
        spawn(flakes[i], randf(-1.0f, H));
    }
    lastMs          = nowMs;
    nextWindMs      = nowMs + randRange(WIND_CHANGE_MIN_MS, WIND_CHANGE_MAX_MS);
    nextIntensityMs = nowMs + randRange(INTENSITY_CHANGE_MIN_MS, INTENSITY_CHANGE_MAX_MS);
    nextSpawnMs     = nowMs;
}

void render(uint32_t nowMs) {
    float dt = (nowMs - lastMs) / static_cast<float>(MS_PER_SEC);
    lastMs   = nowMs;
    if (dt > MAX_DT) {
        dt = MAX_DT;  // Wi-Fi 処理などで間が空いても、雪が一気に飛ばないようにする
    }
    updateWeather(nowMs, dt);
    updateFlakes(dt);
    updatePile(dt);
    draw();
}

}  // namespace snow
