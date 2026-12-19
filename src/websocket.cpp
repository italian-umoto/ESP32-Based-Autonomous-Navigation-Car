// websocket.cpp
// Wi-Fi and websocket link to the server

#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>

#include "bot_config.h"
#include "websocket.h"
#include "websocket_secrets.h"

static constexpr const char *SERVER_IP = "10.5.9.24";
static constexpr uint16_t SERVER_PORT = 80;
static constexpr const char *SERVER_PATH = "/ws";

static constexpr uint32_t WIFI_RETRY_MS = 500;
static constexpr uint32_t RECONNECT_MS = 5000;
static constexpr uint32_t HEARTBEAT_PING_MS = 15000;
static constexpr uint32_t HEARTBEAT_TIMEOUT_MS = 3000;
static constexpr uint8_t HEARTBEAT_MISSES = 2;
static constexpr uint32_t POLL_MS = 10;
static constexpr int SIGNAL_QUEUE_LENGTH = 8;
static constexpr uint32_t TASK_STACK_BYTES = 10000;
static constexpr int TASK_PRIORITY = 1;
static constexpr int TASK_CORE = 0;

#if BOT_ID == 1
const char *CLIENT_ID = "MAGICSMOKE67";
static const char *PARTNER_ID = "MSMOKETEST01";
#elif BOT_ID == 2
const char *CLIENT_ID = "MSMOKETEST01";
static const char *PARTNER_ID = "MAGICSMOKE67";
#else
#error "BOT_ID must be 1 or 2"
#endif

static WebSocketsClient webSocket;
static volatile bool authenticated = false;
static QueueHandle_t signalQueue;

static portMUX_TYPE commandMux = portMUX_INITIALIZER_UNLOCKED;
static Command latestCommand;
static bool commandPending = false;

static portMUX_TYPE telemetryMux = portMUX_INITIALIZER_UNLOCKED;
static char telemetryBuf[192];
static bool telemetryPending = false;

bool getCommand(Command &outCmd) {
    portENTER_CRITICAL(&commandMux);
    bool pending = commandPending;
    if (pending) {
        outCmd = latestCommand;
        commandPending = false;
    }
    portEXIT_CRITICAL(&commandMux);
    return pending;
}

void publishTelemetry(const char *msg) {
    portENTER_CRITICAL(&telemetryMux);
    strlcpy(telemetryBuf, msg, sizeof telemetryBuf);
    telemetryPending = true;
    portEXIT_CRITICAL(&telemetryMux);
}

void signal(int cmd) { xQueueSend(signalQueue, &cmd, 0); }

static bool parseInt32(const char *start, const char *end, int32_t &out) {
    char *stop;
    long value = strtol(start, &stop, 10);
    if (stop == start || stop != end)
        return false;
    out = static_cast<int32_t>(value);
    return true;
}

static bool parseStateCommand(const char *text, Command &out) {
    String prefix = String(CLIENT_ID) + " set: STATE=";
    if (strncmp(text, prefix.c_str(), prefix.length()) != 0)
        return false;

    const char *body = text + prefix.length();
    const char *comma = strchr(body, ',');
    int32_t value, altValue;
    if (!comma || !parseInt32(body, comma, value) ||
        !parseInt32(comma + 1, body + strlen(body), altValue))
        return false;

    out.value = value;
    out.altValue = altValue;
    return true;
}

static void storeCommand(const char *text) {
    Command cmd;
    if (!parseStateCommand(text, cmd))
        return;

    portENTER_CRITICAL(&commandMux);
    latestCommand = cmd;
    commandPending = true;
    portEXIT_CRITICAL(&commandMux);
}

static void updateAuthentication(const String &message) {
    if (message.indexOf("\"authenticated\"") >= 0 && message.indexOf("\"ok\"") >= 0) {
        authenticated = true;
        Serial.println("Authenticated");
    }
    if (message.indexOf("\"error\"") >= 0) {
        authenticated = false;
        Serial.println("Authentication failed");
    }
}

static void handleServerMessage(const uint8_t *payload, size_t length) {
    JsonDocument doc;
    if (!deserializeJson(doc, reinterpret_cast<const char *>(payload), length)) {
        const char *from = doc["from"];
        const char *echo = doc["echo"];
        // Echoed text can come from any client
        if (from && echo) {
            if (strcmp(from, "server") == 0)
                storeCommand(echo);
            return;
        }
    }

    String message;
    message.reserve(length);
    for (size_t i = 0; i < length; i++)
        message += static_cast<char>(payload[i]);
    updateAuthentication(message);
}

static void webSocketEvent(WStype_t type, uint8_t *payload, size_t length) {
    switch (type) {
    case WStype_CONNECTED:
        Serial.println("Websocket connected");
        webSocket.sendTXT(CLIENT_ID);
        break;
    case WStype_TEXT:
        handleServerMessage(payload, length);
        break;
    case WStype_DISCONNECTED:
        authenticated = false;
        Serial.println("Websocket disconnected");
        break;
    case WStype_ERROR:
        Serial.println("Websocket error");
        break;
    default:
        break;
    }
}

static void sendTelemetry() {
    char buf[sizeof telemetryBuf];
    bool have = false;

    portENTER_CRITICAL(&telemetryMux);
    if (telemetryPending) {
        memcpy(buf, telemetryBuf, sizeof buf);
        telemetryPending = false;
        have = true;
    }
    portEXIT_CRITICAL(&telemetryMux);

    if (have)
        webSocket.sendTXT(buf);
}

static void sendSignals() {
    int cmd;
    while (xQueueReceive(signalQueue, &cmd, 0) == pdTRUE) {
        char msg[64];
        snprintf(msg, sizeof msg, "%s set: STATE=%d,0", PARTNER_ID, cmd);
        webSocket.sendTXT(msg);
    }
}

static void websocketTask(void *) {
    for (;;) {
        webSocket.loop();
        if (authenticated) {
            sendSignals();
            sendTelemetry();
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

void websocketInit() {
    WiFi.begin(SECRET_SSID, SECRET_PASS);
    while (WiFi.status() != WL_CONNECTED) {
        delay(WIFI_RETRY_MS);
        Serial.print(".");
    }
    Serial.println("\nWi-Fi connected");

    signalQueue = xQueueCreate(SIGNAL_QUEUE_LENGTH, sizeof(int));

    webSocket.begin(SERVER_IP, SERVER_PORT, SERVER_PATH);
    webSocket.onEvent(webSocketEvent);
    webSocket.setReconnectInterval(RECONNECT_MS);
    webSocket.enableHeartbeat(HEARTBEAT_PING_MS, HEARTBEAT_TIMEOUT_MS, HEARTBEAT_MISSES);

    xTaskCreatePinnedToCore(websocketTask, "websocket", TASK_STACK_BYTES, nullptr, TASK_PRIORITY,
                            nullptr, TASK_CORE);
}
