#include "web_server.h"

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>

#include <mutex>

#include "config.h"
#include "ota.h"
#include "web_page.h"
#include "wifi_manager.h"

namespace web_server {

namespace {

AsyncWebServer server(config::WEB_PORT);

constexpr size_t STATUS_MAX = 192;
constexpr int    HTTP_OK          = 200;
constexpr int    HTTP_BAD_REQUEST = 400;
constexpr int    HTTP_NOT_FOUND   = 404;

// ---- loop() と Web タスクで共有するデータ (必ず lock を取ってから触る) ----
std::mutex       lock;
settings::Values published   = {};
char             statusText[STATUS_MAX] = "";
settings::Values pendingDisplay = {};
bool             hasPendingDisplay = false;
char             pendingSsid[settings::SSID_MAX_LEN + 1] = "";
char             pendingPassword[settings::PASSWORD_MAX_LEN + 1] = "";
bool             hasPendingWifi = false;
uint8_t          drawingCopy[drawing::BYTES] = {};  // GET /api/draw で返す最新の絵
bool             hasPendingDrawing = false;

// "#RRGGBB" → Rgb。形式が違えば false
bool parseColor(const String& s, display::Rgb& out) {
    constexpr size_t COLOR_TEXT_LEN = 7;
    constexpr int    HEX_BASE       = 16;
    if (s.length() != COLOR_TEXT_LEN || s[0] != '#') {
        return false;
    }
    char* end = nullptr;
    const uint32_t v = strtoul(s.c_str() + 1, &end, HEX_BASE);
    if (*end != '\0') {
        return false;
    }
    out = {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8),
           static_cast<uint8_t>(v)};
    return true;
}

void sendJson(AsyncWebServerRequest* req, const JsonDocument& doc) {
    AsyncResponseStream* res = req->beginResponseStream("application/json");
    serializeJson(doc, *res);
    req->send(res);
}

void sendError(AsyncWebServerRequest* req, int code, const char* message) {
    JsonDocument doc;
    doc["ok"]    = false;
    doc["error"] = message;
    AsyncResponseStream* res = req->beginResponseStream("application/json");
    res->setCode(code);
    serializeJson(doc, *res);
    req->send(res);
}

// GET /api/settings : 現在の設定と状態
void handleGetSettings(AsyncWebServerRequest* req) {
    JsonDocument doc;
    {
        std::lock_guard<std::mutex> guard(lock);
        char color[8];
        snprintf(color, sizeof(color), "#%02X%02X%02X", published.color.r,
                 published.color.g, published.color.b);
        doc["message"]      = published.message;
        doc["color"]        = color;
        doc["brightness"]   = published.brightnessLevel + 1;  // 画面上は 1 始まり
        doc["scrollStepMs"] = published.scrollStepMs;
        doc["homeMode"]     = settings::homeModeKey(published.homeMode);
        doc["clockSeconds"] = published.clockShowSeconds;
        doc["ssid"]         = published.ssid;   // パスワードは返さない
        doc["status"]       = statusText;
    }
    doc["brightnessMax"]   = config::BRIGHTNESS_LEVEL_COUNT;
    doc["scrollStepMsMin"] = config::SCROLL_STEP_MS_MIN;
    doc["scrollStepMsMax"] = config::SCROLL_STEP_MS_MAX;
    doc["messageMaxBytes"] = config::TEXT_MAX_BYTES;
    sendJson(req, doc);
}

// POST /api/display : 表示設定の変更 (送られてきた項目だけ変える)
void handlePostDisplay(AsyncWebServerRequest* req) {
    std::lock_guard<std::mutex> guard(lock);
    // まだ loop() が受け取っていない変更があればそれに重ねる
    settings::Values v = hasPendingDisplay ? pendingDisplay : published;

    if (req->hasParam("message", true)) {
        const String& m = req->getParam("message", true)->value();
        if (m.length() > config::TEXT_MAX_BYTES) {
            sendError(req, HTTP_BAD_REQUEST, "message too long");
            return;
        }
        strncpy(v.message, m.c_str(), sizeof(v.message) - 1);
        v.message[sizeof(v.message) - 1] = '\0';
    }
    if (req->hasParam("color", true)) {
        if (!parseColor(req->getParam("color", true)->value(), v.color)) {
            sendError(req, HTTP_BAD_REQUEST, "bad color");
            return;
        }
    }
    if (req->hasParam("brightness", true)) {
        const long level = req->getParam("brightness", true)->value().toInt();
        if (level < 1 || level > config::BRIGHTNESS_LEVEL_COUNT) {
            sendError(req, HTTP_BAD_REQUEST, "bad brightness");
            return;
        }
        v.brightnessLevel = static_cast<uint8_t>(level - 1);
    }
    if (req->hasParam("scrollStepMs", true)) {
        v.scrollStepMs = static_cast<uint16_t>(
            req->getParam("scrollStepMs", true)->value().toInt());
    }
    if (req->hasParam("homeMode", true)) {
        const String& m = req->getParam("homeMode", true)->value();
        if (!settings::parseHomeMode(m.c_str(), v.homeMode)) {
            sendError(req, HTTP_BAD_REQUEST, "bad homeMode");
            return;
        }
    }
    if (req->hasParam("clockSeconds", true)) {
        v.clockShowSeconds = req->getParam("clockSeconds", true)->value() == "1";
    }
    settings::sanitize(v);

    pendingDisplay    = v;
    hasPendingDisplay = true;

    JsonDocument doc;
    doc["ok"] = true;
    sendJson(req, doc);
}

// POST /api/wifi : Wi-Fi 接続先の保存 (loop() 側で保存して再起動する)
void handlePostWifi(AsyncWebServerRequest* req) {
    if (!req->hasParam("ssid", true)) {
        sendError(req, HTTP_BAD_REQUEST, "ssid required");
        return;
    }
    const String& ssid = req->getParam("ssid", true)->value();
    const String  pass = req->hasParam("password", true)
                             ? req->getParam("password", true)->value()
                             : String();
    // WPA2 のパスワードは 8〜63 文字 (空 = 鍵なしネットワーク)
    constexpr size_t WPA_MIN = 8;
    constexpr size_t WPA_MAX = 63;
    if (ssid.length() == 0 || ssid.length() > settings::SSID_MAX_LEN) {
        sendError(req, HTTP_BAD_REQUEST, "bad ssid");
        return;
    }
    if (pass.length() != 0 && (pass.length() < WPA_MIN || pass.length() > WPA_MAX)) {
        sendError(req, HTTP_BAD_REQUEST, "password must be 8-63 chars");
        return;
    }
    {
        std::lock_guard<std::mutex> guard(lock);
        strncpy(pendingSsid, ssid.c_str(), sizeof(pendingSsid) - 1);
        strncpy(pendingPassword, pass.c_str(), sizeof(pendingPassword) - 1);
        pendingSsid[sizeof(pendingSsid) - 1]         = '\0';
        pendingPassword[sizeof(pendingPassword) - 1] = '\0';
        hasPendingWifi = true;
    }
    JsonDocument doc;
    doc["ok"] = true;
    sendJson(req, doc);
}

// GET /api/scan : 周囲の Wi-Fi 一覧。
// 検索には数秒かかるので待たずに開始だけして、画面側が完了まで繰り返し問い合わせる。
void handleScan(AsyncWebServerRequest* req) {
    JsonDocument doc;
    const int16_t n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true);  // true = 非同期 (待たない)
        doc["scanning"] = true;
    } else if (n == WIFI_SCAN_RUNNING) {
        doc["scanning"] = true;
    } else {
        doc["scanning"] = false;
        JsonArray list = doc["networks"].to<JsonArray>();
        for (int16_t i = 0; i < n; i++) {
            JsonObject o = list.add<JsonObject>();
            o["ssid"] = WiFi.SSID(i);
            o["rssi"] = WiFi.RSSI(i);
        }
        WiFi.scanDelete();  // 次回は新しく検索し直す
    }
    sendJson(req, doc);
}

// 0〜15 の 16 進数字 1 文字を数値に。16 進でなければ -1
int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

constexpr size_t HEX_PER_BYTE = 2;

// GET /api/draw : 現在の絵 ("RRGGBB" を左上から横方向に 189 個並べた文字列)
void handleGetDrawing(AsyncWebServerRequest* req) {
    static const char HEX_CHARS[] = "0123456789ABCDEF";
    String hex;
    hex.reserve(drawing::BYTES * HEX_PER_BYTE);
    {
        std::lock_guard<std::mutex> guard(lock);
        for (size_t i = 0; i < drawing::BYTES; i++) {
            hex += HEX_CHARS[drawingCopy[i] >> 4];
            hex += HEX_CHARS[drawingCopy[i] & 0x0F];
        }
    }
    JsonDocument doc;
    doc["width"]  = config::MATRIX_WIDTH;
    doc["height"] = config::MATRIX_HEIGHT;
    doc["pixels"] = hex;
    sendJson(req, doc);
}

// POST /api/draw : 新しい絵 (形式は GET と同じ)
void handlePostDrawing(AsyncWebServerRequest* req) {
    if (!req->hasParam("pixels", true)) {
        sendError(req, HTTP_BAD_REQUEST, "pixels required");
        return;
    }
    const String& hex = req->getParam("pixels", true)->value();
    if (hex.length() != drawing::BYTES * HEX_PER_BYTE) {
        sendError(req, HTTP_BAD_REQUEST, "bad pixels length");
        return;
    }
    uint8_t rgb[drawing::BYTES];
    for (size_t i = 0; i < drawing::BYTES; i++) {
        const int hi = hexDigit(hex[i * HEX_PER_BYTE]);
        const int lo = hexDigit(hex[i * HEX_PER_BYTE + 1]);
        if (hi < 0 || lo < 0) {
            sendError(req, HTTP_BAD_REQUEST, "bad pixels");
            return;
        }
        rgb[i] = static_cast<uint8_t>(hi << 4 | lo);
    }
    {
        std::lock_guard<std::mutex> guard(lock);
        memcpy(drawingCopy, rgb, sizeof(drawingCopy));
        hasPendingDrawing = true;
    }
    JsonDocument doc;
    doc["ok"] = true;
    sendJson(req, doc);
}

// 更新ページと書き込みはパスワード必須 (同じ Wi-Fi の第三者に書き換えさせないため)
bool authorized(AsyncWebServerRequest* req) {
    return req->authenticate(config::OTA_USER, config::OTA_PASSWORD);
}

// GET /update : 更新ページ
void handleUpdatePage(AsyncWebServerRequest* req) {
    if (!authorized(req)) {
        req->requestAuthentication();
        return;
    }
    req->send(HTTP_OK, "text/html; charset=utf-8", web_page::UPDATE_HTML);
}

// POST /update : ファイルを受け取り終わった後に呼ばれる (結果を返す)
void handleUpdateDone(AsyncWebServerRequest* req) {
    if (!authorized(req)) {
        req->requestAuthentication();
        return;
    }
    JsonDocument doc;
    const bool ok = ota::state() == ota::State::Success;
    doc["ok"] = ok;
    if (!ok) {
        doc["error"] = ota::lastError()[0] ? ota::lastError() : "update failed";
    }
    AsyncResponseStream* res = req->beginResponseStream("application/json");
    res->setCode(ok ? HTTP_OK : HTTP_BAD_REQUEST);
    serializeJson(doc, *res);
    req->send(res);
}

// POST /update : ファイルの一部が届くたびに呼ばれる (index = これまでに届いたバイト数)
void handleUpdateUpload(AsyncWebServerRequest* req, const String& filename, size_t index,
                        uint8_t* data, size_t len, bool final) {
    if (!authorized(req)) {
        return;  // 認証なしのデータは捨てる (応答は handleUpdateDone で 401 を返す)
    }
    if (index == 0) {
        Serial.printf("[web] update upload: %s\n", filename.c_str());
        if (!ota::webBegin()) {
            return;
        }
    }
    if (len > 0 && !ota::webWrite(data, len, index, req->contentLength())) {
        return;
    }
    if (final) {
        ota::webEnd();
    }
}

void handleNotFound(AsyncWebServerRequest* req) {
    // AP モードでは、スマホが接続確認に使う URL などをすべて設定画面へ誘導する
    // (これで「ログインが必要です」の通知から設定画面が開く)
    if (wifi_manager::isApActive()) {
        req->redirect(String("http://") + WiFi.softAPIP().toString() + "/");
        return;
    }
    req->send(HTTP_NOT_FOUND, "text/plain", "Not found");
}

}  // namespace

void begin() {
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(HTTP_OK, "text/html; charset=utf-8", web_page::INDEX_HTML);
    });
    server.on("/api/settings", HTTP_GET, handleGetSettings);
    server.on("/api/display", HTTP_POST, handlePostDisplay);
    server.on("/api/wifi", HTTP_POST, handlePostWifi);
    server.on("/api/scan", HTTP_GET, handleScan);
    server.on("/draw", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(HTTP_OK, "text/html; charset=utf-8", web_page::DRAW_HTML);
    });
    server.on("/api/draw", HTTP_GET, handleGetDrawing);
    server.on("/api/draw", HTTP_POST, handlePostDrawing);
    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
    server.onNotFound(handleNotFound);
    server.begin();
    Serial.printf("[web] server started on port %u\n", config::WEB_PORT);
}

void publish(const settings::Values& values, const char* status) {
    std::lock_guard<std::mutex> guard(lock);
    published = values;
    strncpy(statusText, status, sizeof(statusText) - 1);
    statusText[sizeof(statusText) - 1] = '\0';
}

bool takeDisplayUpdate(settings::Values& out) {
    std::lock_guard<std::mutex> guard(lock);
    if (!hasPendingDisplay) {
        return false;
    }
    out               = pendingDisplay;
    hasPendingDisplay = false;
    return true;
}

bool takeWifiUpdate(char* ssid, size_t ssidSize, char* password, size_t passwordSize) {
    std::lock_guard<std::mutex> guard(lock);
    if (!hasPendingWifi) {
        return false;
    }
    strncpy(ssid, pendingSsid, ssidSize - 1);
    ssid[ssidSize - 1] = '\0';
    strncpy(password, pendingPassword, passwordSize - 1);
    password[passwordSize - 1] = '\0';
    hasPendingWifi = false;
    return true;
}

void publishDrawing(const uint8_t* rgb) {
    std::lock_guard<std::mutex> guard(lock);
    memcpy(drawingCopy, rgb, sizeof(drawingCopy));
}

bool takeDrawingUpdate(uint8_t* out) {
    std::lock_guard<std::mutex> guard(lock);
    if (!hasPendingDrawing) {
        return false;
    }
    memcpy(out, drawingCopy, sizeof(drawingCopy));
    hasPendingDrawing = false;
    return true;
}

}  // namespace web_server
