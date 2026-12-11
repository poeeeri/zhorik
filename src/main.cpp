#include <Arduino.h>
#include <WiFi.h>
#include <WebSocketsClient.h>
#include "network_config.h"
#include <TFT_eSPI.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <cstdio>
#include "font.h"
#include "protocol.h"
#include "zhurik_sprites.h"

static_assert(sizeof(GLYPHS) / sizeof(GLYPHS[0]) == 161, "Font and Unicode lookup must match");
TFT_eSPI tft;
constexpr int TOUCH_CLK = 25, TOUCH_MOSI = 32, TOUCH_MISO = 39, CYD_TOUCH_CS = 33, TOUCH_IRQ = 36;
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen touch(CYD_TOUCH_CS, TOUCH_IRQ);
char input[BUF_SIZE], displayed[BUF_SIZE];
size_t count = 0;
unsigned lines = 0, page = 0;
bool dropped = false;
uint32_t lastBlink = 0;
bool blinking = false;

constexpr uint16_t BODY_BG = 0x08C4;
constexpr uint16_t TEXT_COLOR = 0xEF7D;
constexpr uint16_t MUTED_TEXT = 0xA67A;
constexpr uint16_t ACCENT_COLOR = 0x3738;
constexpr int HEADER_HEIGHT = 60;
constexpr int FOOTER_Y = 208;
constexpr int ROW_TOP = 63;
constexpr int ROW_STEP = 16;
constexpr int PREV_X = 12, NEXT_X = 220, BUTTON_WIDTH = 88;
static_assert(ROW_TOP + (PAGE_ROWS - 1) * ROW_STEP + 16 <= FOOTER_Y,
              "Text rows must fit above the footer");

void writeRow(const char*& p, int x, int y, uint16_t color) {
    for (; *p && *p != '\x1e'; x += 8) {
        int index = glyph_index(utf8_glyph(p));
        if (index >= 0) tft.drawBitmap(x, y, GLYPHS[index], 8, 16, color);
    }
    if (*p) ++p;
}

void drawPortrait(const uint16_t* sprite) {
    tft.pushImage(12, 3, ZHURIK_SIZE, ZHURIK_SIZE, sprite);
}

void drawHeader(bool hasAnswer) {
    tft.fillRect(0, 0, 320, HEADER_HEIGHT - 1, ZHURIK_HEADER_BG);
    tft.drawFastHLine(0, HEADER_HEIGHT - 1, 320, ACCENT_COLOR);
    drawPortrait(hasAnswer ? ZHURIK_ANSWER : ZHURIK_IDLE);
    const char* title = "ЖОРИК";
    const char* status = hasAnswer ? "Ответ ассистента" : "Жду сообщение";
    writeRow(title, 76, 12, TEXT_COLOR);
    writeRow(status, 76, 32, MUTED_TEXT);
}

unsigned pageCount() {
    return (lines + PAGE_ROWS - 1) / PAGE_ROWS;
}

void drawPageButton(int x, const char* caption, bool enabled) {
    tft.fillRoundRect(x, FOOTER_Y + 2, BUTTON_WIDTH, 28, 5, enabled ? ACCENT_COLOR : BODY_BG);
    writeRow(caption, x + 16, FOOTER_Y + 8, enabled ? BODY_BG : MUTED_TEXT);
}

void drawPage() {
    tft.fillRect(0, HEADER_HEIGHT, 320, FOOTER_Y - HEADER_HEIGHT, BODY_BG);
    const char* p = displayed;
    for (unsigned i = 0; *p && i < page * PAGE_ROWS; ++i) {
        while (*p && *p != '\x1e') ++p;
        if (*p) ++p;
    }
    for (unsigned i = 0; *p && i < PAGE_ROWS; ++i) {
        writeRow(p, 12, ROW_TOP + i * ROW_STEP, TEXT_COLOR);
    }

    const unsigned pages = pageCount();
    tft.fillRect(0, FOOTER_Y, 320, 240 - FOOTER_Y, ZHURIK_HEADER_BG);
    if (pages > 1) {
        drawPageButton(PREV_X, "< Назад", page > 0);
        drawPageButton(NEXT_X, "Далее >", page + 1 < pages);
    }
    char counter[16];
    std::snprintf(counter, sizeof(counter), "%02u / %02u", page + 1, pages);
    const char* label = counter;
    writeRow(label, 132, FOOTER_Y + 5, MUTED_TEXT);
    constexpr int progressWidth = 72;
    tft.drawFastHLine(124, FOOTER_Y + 24, progressWidth, BODY_BG);
    tft.drawFastHLine(124, FOOTER_Y + 24, progressWidth * (page + 1) / pages, ACCENT_COLOR);
}

void handleTouch(uint32_t now) {
    static uint32_t lastPoll = 0, lastContact = 0;
    static bool held = false;
    if (now - lastPoll < 20) return;
    lastPoll = now;
    if (!touch.touched()) {
        if (now - lastContact >= 65) held = false;
        return;
    }
    lastContact = now;
    if (held) return;
    held = true;
    const unsigned pages = pageCount();
    if (pages <= 1) return;

    const TS_Point point = touch.getPoint();
    const int x = constrain(map(point.x, 200, 3700, 0, 319), 0, 319);
    const int y = constrain(map(point.y, 240, 3800, 0, 239), 0, 239);
    if (y < FOOTER_Y) return;
    if (x >= PREV_X - 8 && x < PREV_X + BUTTON_WIDTH + 8 && page > 0) {
        --page;
    } else if (x >= NEXT_X - 8 && x < NEXT_X + BUTTON_WIDTH + 8 && page + 1 < pages) {
        ++page;
    } else {
        return;
    }
    drawPage();
}

void showMessage(const char* text, size_t length, unsigned rows) {
    std::memcpy(displayed, text, length);
    if (!lines) drawHeader(true);
    else if (blinking) drawPortrait(ZHURIK_ANSWER);
    blinking = false;
    lastBlink = millis();
    lines = rows;
    page = 0;
    drawPage();
}

void animatePortrait(uint32_t now) {
    if (!lines || now - lastBlink < (blinking ? 170u : 4600u)) return;
    blinking = !blinking;
    lastBlink = now;
    drawPortrait(blinking ? ZHURIK_BLINK : ZHURIK_ANSWER);
}

WebSocketsClient ws;
bool wsStarted = false;
uint32_t lastWifiAttempt = 0;

void onSocket(WStype_t type, uint8_t* payload, size_t length) {
    if (type == WStype_CONNECTED) Serial.println("WiFi WebSocket connected");
    if (type != WStype_TEXT) return;
    static char networkFrame[BUF_SIZE];
    if (length && payload[length-1] == '\n') --length;
    if (length >= BUF_SIZE || memchr(payload, 0, length)) {
        ws.sendTXT("ERR invalid frame"); return;
    }
    memcpy(networkFrame, payload, length);
    networkFrame[length] = 0;
    unsigned n = check_frame(networkFrame);
    if (!n) { ws.sendTXT("ERR invalid SHOW frame"); return; }
    showMessage(networkFrame + 5, length - 4, n);
    String reply = "OK " + String(n);
    ws.sendTXT(reply);
}

void networkLoop() {
    static uint32_t lastDebug = 0;

    // Диагностика каждые 5 секунд
    if (millis() - lastDebug >= 5000) {
        lastDebug = millis();

        Serial.printf("[WiFi] Status: %d\n", WiFi.status());

        if (WiFi.status() == WL_CONNECTED) {
            Serial.print("[WiFi] IP: ");
            Serial.println(WiFi.localIP());

            Serial.printf("[WiFi] RSSI: %d dBm\n", WiFi.RSSI());
            Serial.printf("[WS] Connected: %d\n", ws.isConnected());
        }
    }

    // Проверяем подключение к Wi-Fi
    if (WiFi.status() != WL_CONNECTED) {
        if (millis() - lastWifiAttempt >= 15000) {
            lastWifiAttempt = millis();
            WiFi.reconnect();
        }
        return;
    }

    if (!wsStarted) {
        Serial.printf("[TCP] Testing %s:8000\n", SERVER_HOST);

        // Проверяем обычное TCP-соединение
        WiFiClient probe;

        if (probe.connect(SERVER_HOST, 8000)) {
            Serial.println("[TCP] SUCCESS");
            probe.stop();
        } else {
            Serial.println("[TCP] FAILED");
        }

        // Запускаем WebSocket
        Serial.println("[WS] Connecting...");
        ws.begin(SERVER_HOST, 8000, "/ws");
        ws.onEvent(onSocket);
        ws.setReconnectInterval(5000);
        wsStarted = true;
    }

    ws.loop();
}

void setup() {
    Serial.setRxBufferSize(BUF_SIZE + 16);
    Serial.begin(115200);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    tft.init();
    tft.setRotation(1);
    touchSPI.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, CYD_TOUCH_CS);
    touch.begin(touchSPI);
    touch.setRotation(1);
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, TFT_BACKLIGHT_ON);
    tft.setSwapBytes(true);
    tft.fillScreen(BODY_BG);
    drawHeader(false);
    const char* hint = "Отправь ответ по USB или Wi-Fi.";
    writeRow(hint, 12, ROW_TOP, MUTED_TEXT);
}

void loop() {
    networkLoop();
    while (Serial.available()) {
        int c = Serial.read();
        if (c == '\r') continue;
        if (c != '\n') {
            if (c > 0 && count < sizeof(input) - 1) input[count++] = static_cast<char>(c);
            else dropped = true;
            continue;
        }
        input[count] = '\0';
        unsigned n = dropped ? 0 : check_frame(input);
        if (n) {
            showMessage(input + 5, count - 4, n);
            Serial.printf("OK %u\n", lines);
        } else {
            Serial.println("ERR invalid SHOW frame");
        }
        count = 0;
        dropped = false;
    }
    const uint32_t now = millis();
    animatePortrait(now);
    handleTouch(now);
}
