#include <Arduino.h>
#include <WiFi.h>
#include <WebSocketsClient.h>
#include "network_config.h"
#include <TFT_eSPI.h>
#include <cstdio>
#include "font.h"
#include "protocol.h"

static_assert(sizeof(GLYPHS) / sizeof(GLYPHS[0]) == 161, "Font and Unicode lookup must match");
TFT_eSPI tft;
char input[BUF_SIZE], displayed[BUF_SIZE];
size_t count = 0;
unsigned lines = 0, page = 0;
bool dropped = false;
uint32_t lastPage = 0;

void writeRow(const char*& p, int y) {
    for (int x = 12; *p && *p != '\x1e'; x += 8) {
        int index = glyph_index(utf8_glyph(p));
        if (index >= 0) tft.drawBitmap(x, y, GLYPHS[index], 8, 16, TFT_WHITE);
    }
    if (*p) ++p;
}

void drawPage() {
    tft.fillRect(0, 31, 320, 209, TFT_BLACK);
    const char* p = displayed;
    for (unsigned i = 0; *p && i < page * PAGE_ROWS; ++i) {
        while (*p && *p != '\x1e') ++p;
        if (*p) ++p;
    }
    for (unsigned i = 0; *p && i < PAGE_ROWS; ++i) writeRow(p, 37 + i * 16);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(12, 222);
    tft.printf("%u / %u", page + 1, (lines + PAGE_ROWS - 1) / PAGE_ROWS);
    lastPage = millis();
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
    memcpy(displayed, networkFrame + 5, length - 4);
    lines = n; page = 0; drawPage();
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
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, TFT_BACKLIGHT_ON);
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(0, 0, 320, 31, TFT_NAVY);
    tft.setTextColor(TFT_WHITE, TFT_NAVY);
    tft.setCursor(12, 8);
    tft.setTextSize(2);
    tft.print("ZHORIK / NET");
    tft.setTextSize(1);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setCursor(12, 48);
    tft.print("Ready. Send a message over USB.");
    tft.fillRect(12, 76, 18, 10, TFT_RED);
    tft.fillRect(33, 76, 18, 10, TFT_GREEN);
    tft.fillRect(54, 76, 18, 10, TFT_BLUE);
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
            std::memcpy(displayed, input + 5, count - 4); // includes NUL
            lines = n;
            page = 0;
            drawPage();
            Serial.printf("OK %u\n", lines);
        } else {
            Serial.println("ERR invalid SHOW frame");
        }
        count = 0;
        dropped = false;
    }
    const unsigned pages = (lines + PAGE_ROWS - 1) / PAGE_ROWS;
    if (pages > 1 && millis() - lastPage >= 10000) {
        page = (page + 1) % pages;
        drawPage();
    }
}
