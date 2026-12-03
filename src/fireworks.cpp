#include "fireworks.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "display.h"

namespace fireworks {

namespace {

constexpr uint8_t W = config::MATRIX_WIDTH;
constexpr uint8_t H = config::MATRIX_HEIGHT;

// ---- 物理パラメータ (単位: ピクセル, 秒) ----
// 本物の花火は「①全方向へ同じ速さで飛び出して丸く広がる → ②空気抵抗で止まる →
// ③重力でゆっくり垂れ下がりながら消える」という順に見える。これを次の考え方で再現する:
//  - 粒は全部ほぼ同じ速さ・等間隔の角度で飛ばす (速さがバラバラだと円ではなく塊に見える)
//  - 広がっている間は空気抵抗を強く、重力はほぼ効かせない (形が崩れず円のまま広がる)
//  - 広がり終わってから重力を効かせ、空気抵抗を弱めて垂れ下がらせる
constexpr float GRAVITY          = 7.0f;   // 打ち上げ玉の減速 [px/s^2]
constexpr float ROCKET_SPEED_MIN = 7.0f;   // 打ち上げの初速 [px/s] (上向き)
constexpr float ROCKET_SPEED_MAX = 9.0f;
constexpr float BURST_Y_MIN      = 2.6f;   // 弾ける高さ (0 = 最上段)。円が上下に収まるよう中央付近
constexpr float BURST_Y_MAX      = 3.4f;
constexpr float RADIUS_MIN       = 2.6f;   // 広がりきったときの円の半径 [px]
constexpr float RADIUS_MAX       = 3.6f;
constexpr float RADIUS_WIDE_MAX  = 1.5f;   // 横長の画面を活かして横にこの倍率まで広げることがある
constexpr float SPEED_JITTER     = 0.06f;  // 粒ごとの速さのばらつき (円が完全すぎると機械的に見える)
constexpr float EXPAND_DRAG      = 6.0f;   // 広がる間の空気抵抗 [1/s] (大きいほど早く止まる)
constexpr float EXPAND_TIME      = 0.45f;  // 広がる時間 [s] (この間は重力を徐々に効かせる)
constexpr float FALL_GRAVITY     = 4.0f;   // 垂れ下がるときの重力 [px/s^2]
constexpr float FALL_DRAG        = 1.2f;   // 垂れ下がるときの空気抵抗 [1/s]
constexpr float PARTICLE_LIFE_MIN = 1.3f;  // 粒が光っている時間 [s]
constexpr float PARTICLE_LIFE_MAX = 1.9f;
constexpr float FADE_START       = 0.45f;  // 寿命のこの割合までは明るさを保ち、そこから消えていく
constexpr float MAX_DT           = 0.05f;  // 処理が遅れても 1 回に進める時間の上限 [s]

constexpr uint8_t PARTICLES_PER_BURST_MIN = 18;
constexpr uint8_t PARTICLES_PER_BURST_MAX = 26;
constexpr uint8_t MAX_PARTICLES           = 80;

// 残像: 毎コマ、前のコマの明るさにこの値 /256 を掛ける (小さいほど残像が短い)。
// 長すぎると円の内側が塗りつぶされて「丸い輪」に見えなくなるので短めにする
constexpr uint16_t TRAIL_FADE = 150;

constexpr float TWO_PI_F   = 6.2831853f;
constexpr uint32_t MS_PER_SEC = 1000;

struct Rocket {
    bool  active;
    float x, y;       // 位置
    float vy;         // 縦の速さ (負 = 上向き)
    float burstY;     // この高さまで上がったら弾ける
    uint8_t hue;      // 弾けたときの色
};

struct Particle {
    bool  active;
    float x, y, vx, vy;
    float age, life;  // 経過時間と寿命 [s]
    uint8_t hue;
};

Rocket   rockets[config::FIREWORKS_MAX_ROCKETS];
Particle particles[MAX_PARTICLES];
// 残像を残すための自前の画面 (R, G, B)
uint8_t  canvas[H][W][3];
uint32_t lastMs       = 0;
uint32_t nextLaunchMs = 0;

float randf(float lo, float hi) {
    // esp_random() は 32bit の乱数。0〜1 に直してから範囲に合わせる
    return lo + (hi - lo) * (esp_random() / 4294967295.0f);
}

uint32_t randRange(uint32_t lo, uint32_t hi) {
    return lo + esp_random() % (hi - lo + 1);
}

// 色相 (0〜255) → 鮮やかな色
void hueToRgb(uint8_t hue, uint8_t rgb[3]) {
    constexpr uint8_t SECTOR = 85;
    constexpr uint8_t FULL   = 255;
    if (hue < SECTOR) {
        rgb[0] = FULL - hue * 3; rgb[1] = hue * 3; rgb[2] = 0;
    } else if (hue < SECTOR * 2) {
        hue -= SECTOR;
        rgb[0] = 0; rgb[1] = FULL - hue * 3; rgb[2] = hue * 3;
    } else {
        hue -= SECTOR * 2;
        rgb[0] = hue * 3; rgb[1] = 0; rgb[2] = FULL - hue * 3;
    }
}

// 1 マスに光を足す (粒が重なると明るくなる。255 で頭打ち)
void addToCell(int x, int y, const uint8_t rgb[3], float level) {
    if (x < 0 || y < 0 || x >= W || y >= H || level <= 0) {
        return;
    }
    for (uint8_t c = 0; c < 3; c++) {
        const uint16_t v = canvas[y][x][c] + static_cast<uint16_t>(rgb[c] * level);
        canvas[y][x][c] = v > 255 ? 255 : v;
    }
}

// 粒の光を、位置に応じて周りの 4 マスに分けて置く (level は 0〜1)。
// 27x7 の粗い画面でも粒がマスの間をなめらかに動き、広がる円の形が分かりやすくなる
void addLight(float fx, float fy, const uint8_t rgb[3], float level) {
    const float x0f = floorf(fx);
    const float y0f = floorf(fy);
    const float ax  = fx - x0f;  // 右のマスへ分ける割合
    const float ay  = fy - y0f;  // 下のマスへ分ける割合
    const int   x0  = static_cast<int>(x0f);
    const int   y0  = static_cast<int>(y0f);
    addToCell(x0,     y0,     rgb, level * (1 - ax) * (1 - ay));
    addToCell(x0 + 1, y0,     rgb, level * ax * (1 - ay));
    addToCell(x0,     y0 + 1, rgb, level * (1 - ax) * ay);
    addToCell(x0 + 1, y0 + 1, rgb, level * ax * ay);
}

void launch() {
    for (Rocket& r : rockets) {
        if (!r.active) {
            r.active = true;
            r.x      = randf(2, W - 3);
            r.y      = H - 1;
            r.vy     = -randf(ROCKET_SPEED_MIN, ROCKET_SPEED_MAX);
            r.burstY = randf(BURST_Y_MIN, BURST_Y_MAX);
            r.hue    = static_cast<uint8_t>(esp_random());
            return;
        }
    }
}

void burst(const Rocket& r) {
    const uint8_t count = randRange(PARTICLES_PER_BURST_MIN, PARTICLES_PER_BURST_MAX);
    // 空気抵抗 k で減速する粒は、初速 v0 のとき最終的に v0 / k だけ進む。
    // そこから逆算して、狙った半径でぴたりと止まる初速にする
    const float radius = randf(RADIUS_MIN, RADIUS_MAX);
    const float speed0 = radius * EXPAND_DRAG;
    const float wide   = randf(1.0f, RADIUS_WIDE_MAX);
    const float angle0 = randf(0, TWO_PI_F);  // 毎回同じ向きに粒が並ばないよう全体を回す
    uint8_t made = 0;
    for (Particle& p : particles) {
        if (made >= count) {
            break;
        }
        if (p.active) {
            continue;
        }
        // 等間隔の角度に飛ばす (ランダムな角度だと偏って円が欠ける)
        const float angle = angle0 + TWO_PI_F * made / count;
        const float speed = speed0 * randf(1.0f - SPEED_JITTER, 1.0f + SPEED_JITTER);
        p.active = true;
        p.x      = r.x;
        p.y      = r.y;
        p.vx     = cosf(angle) * speed * wide;
        p.vy     = sinf(angle) * speed;
        p.age    = 0;
        p.life   = randf(PARTICLE_LIFE_MIN, PARTICLE_LIFE_MAX);
        // 少しだけ色をばらつかせて、単色より華やかにする
        constexpr int HUE_JITTER = 12;
        p.hue = static_cast<uint8_t>(r.hue + static_cast<int>(randf(-HUE_JITTER, HUE_JITTER)));
        made++;
    }
}

void update(float dt) {
    // 打ち上げ玉
    for (Rocket& r : rockets) {
        if (!r.active) {
            continue;
        }
        r.vy += GRAVITY * dt;
        r.y += r.vy * dt;
        // 狙った高さに届いたか、勢いがなくなったら弾ける
        if (r.y <= r.burstY || r.vy >= 0) {
            burst(r);
            r.active = false;
        }
    }
    // 光の粒
    for (Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        p.age += dt;
        if (p.age >= p.life || p.y > H + 1) {
            p.active = false;
            continue;
        }
        // 広がる段階 (0) → 垂れる段階 (1) へなめらかに移す。急に切り替えるとカクッと見える
        float phase = p.age / EXPAND_TIME;
        if (phase > 1.0f) {
            phase = 1.0f;
        }
        phase *= phase;
        const float dragK = EXPAND_DRAG + (FALL_DRAG - EXPAND_DRAG) * phase;
        // expf で減速させると、dt が多少ばらついても進む距離が変わらない
        const float keep = expf(-dragK * dt);
        p.vx *= keep;
        p.vy = p.vy * keep + FALL_GRAVITY * phase * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
}

void draw() {
    // 前のコマを暗くする (これが残像になる)
    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            for (uint8_t c = 0; c < 3; c++) {
                canvas[y][x][c] = canvas[y][x][c] * TRAIL_FADE / 256;
            }
        }
    }
    // 打ち上げ玉: 暖かい白の点
    static const uint8_t ROCKET_COLOR[3] = {255, 200, 120};
    constexpr float ROCKET_LEVEL = 0.8f;
    for (const Rocket& r : rockets) {
        if (r.active) {
            addLight(r.x, r.y, ROCKET_COLOR, ROCKET_LEVEL);
        }
    }
    // 粒: 弾けた直後は白っぽく、だんだん本来の色になりながら暗くなる
    for (const Particle& p : particles) {
        if (!p.active) {
            continue;
        }
        const float t = p.age / p.life;  // 0 → 1
        uint8_t rgb[3];
        hueToRgb(p.hue, rgb);
        constexpr float FLASH_TIME = 0.15f;  // 白く光る時間の割合
        if (t < FLASH_TIME) {
            const float w = 1.0f - t / FLASH_TIME;
            for (uint8_t c = 0; c < 3; c++) {
                rgb[c] = static_cast<uint8_t>(rgb[c] + (255 - rgb[c]) * w);
            }
        }
        // しばらくは明るいまま広がり、垂れ始めてから消えていく
        float level = 1.0f;
        if (t > FADE_START) {
            level = 1.0f - (t - FADE_START) / (1.0f - FADE_START);
        }
        addLight(p.x, p.y, rgb, level);
    }
}

}  // namespace

void reset(uint32_t nowMs) {
    memset(rockets, 0, sizeof(rockets));
    memset(particles, 0, sizeof(particles));
    memset(canvas, 0, sizeof(canvas));
    lastMs       = nowMs;
    nextLaunchMs = nowMs;  // すぐに 1 発目を上げる
}

void render(uint32_t nowMs) {
    float dt = (nowMs - lastMs) / static_cast<float>(MS_PER_SEC);
    lastMs   = nowMs;
    if (dt > MAX_DT) {
        dt = MAX_DT;  // Wi-Fi 処理などで間が空いても、粒が一気に飛ばないようにする
    }

    if (static_cast<int32_t>(nowMs - nextLaunchMs) >= 0) {
        launch();
        nextLaunchMs = nowMs + randRange(config::FIREWORKS_LAUNCH_MIN_MS,
                                         config::FIREWORKS_LAUNCH_MAX_MS);
    }
    update(dt);
    draw();

    for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++) {
            display::setPixel(x, y, {canvas[y][x][0], canvas[y][x][1], canvas[y][x][2]});
        }
    }
}

}  // namespace fireworks
