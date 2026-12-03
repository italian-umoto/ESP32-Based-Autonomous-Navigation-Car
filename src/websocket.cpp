#include "websocket.h"
#include "bot_config.h"
#include "websocket_secrets.h"
#include <ArduinoJson.h>
#include <WiFi.h>

// SERVER CONSTANTS
const char *SERVER_IP = "10.5.9.24"; // Tufts WS IP
// const char* SERVER_IP = "10.0.0.95"; // AJ laptop IP
const uint16_t SERVER_PORT = 80;
const char *SERVER_PATH = "/ws";

// NETWORK CONTFIG
const char *WIFI_SSID = SECRET_SSID;
const char *WIFI_PASSWORD = SECRET_PASS;

TaskHandle_t WebTask;
WebSocketsClient webSocket;
bool authenticated = false;

// Watchdog: the server echoes every message (including our own telemetry,
// sent every ~100 ms) back to us, so silence means the link has stalled.
// The library's heartbeat only noticed after ~15-20 s; reconnect fast instead.
static constexpr uint32_t RX_SILENCE_MS = 1000;
static constexpr uint32_t RECONNECT_MS = 500;
static volatile uint32_t lastRxMs = 0;
static volatile uint32_t wsDrops = 0; // disconnects (any cause), for telemetry

static QueueHandle_t signalQueue;

// uh oh
static void sendTelemetry();
static void sendSignals();

// These 3 *need* to be volatile for atomic writes?
//
// the only way we don't run into concurrency issues
// with two cores running is because the pending_value
// write will happen atomically (i think)
volatile bool command_available = false;
volatile uint32_t pending_value = 0;
volatile uint32_t secondary_value = 0; // will be non-0 when in use for cmd

bool getCommand(Command &outCmd) {
  if (command_available) {
    outCmd.value = pending_value;
    outCmd.altValue = secondary_value;
    command_available = false;
    return true;
  }
  return false;
}

static bool parseInt32(const char *s, const char *end, int32_t *out) {
  char *stop;
  long v = strtol(s, &stop, 10);
  if (stop == s || stop != end)
    return false;
  *out = (int32_t)v;
  return true;
}

static bool parseCommand(const char *cmd, int32_t *x, int32_t *y) {
  const String prefix = String(CLIENT_ID) + " set: STATE=";
  if (strncmp(cmd, prefix.c_str(), prefix.length()) != 0)
    return false;

  const char *body = cmd + prefix.length();
  const char *comma = strchr(body, ',');
  if (!comma)
    return false;

  return parseInt32(body, comma, x) &&
         parseInt32(comma + 1, body + strlen(body), y);
}

static void parseAndStore(const String &message) {
  JsonDocument doc;
  if (deserializeJson(doc, message))
    return;

  // The check that from contains server is probably not necessary
  const char *from = doc["from"];
  const char *echo = doc["echo"];
  if (!from || !echo || strcmp(from, "server") != 0)
    return;

  int32_t x, y;
  if (!parseCommand(echo, &x, &y))
    return;

  pending_value = x;
  secondary_value = y;
  command_available = true;
}

// Extracted from starter code loop fn
// Is executed on separate core (core 0 - see websocket_init())
// I think webSocket.loop() handles the reconnect
static void websocketTask(void *pvParameters) {
  for (;;) {
    webSocket.loop();
    if (authenticated && millis() - lastRxMs > RX_SILENCE_MS) {
      Serial.println("WebSocket silent, reconnecting");
      authenticated = false;
      wsDrops++;
      webSocket.disconnect(); // loop() reconnects after RECONNECT_MS
    }
    sendSignals();
    sendTelemetry();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void webSocketEvent(WStype_t type, uint8_t *payload, size_t length) {
  switch (type) {
  case WStype_CONNECTED:
    Serial.println("Connected to WebSocket server");

    // First message must be an approved ID!
    webSocket.sendTXT(CLIENT_ID);
    break;

  case WStype_TEXT: {
    lastRxMs = millis();
    String message;

    for (size_t i = 0; i < length; i++) {
      message += (char)payload[i];
    }

    Serial.print("Received: ");
    Serial.println(message);

    if (message.indexOf("\"authenticated\"") >= 0 &&
        message.indexOf("\"ok\"") >= 0) {
      authenticated = true;
      lastRxMs = millis();
      Serial.println("Client authenticated");
    }

    if (message.indexOf("\"error\"") >= 0) {
      authenticated = false;
      Serial.println("Authentication failed");
    }

    parseAndStore(message);
    break;
  }

  case WStype_DISCONNECTED:
    if (authenticated)
      wsDrops++;
    authenticated = false;
    Serial.println("Disconnected");
    break;

  case WStype_ERROR:
    Serial.println("WebSocket error");
    break;

  default:
    break;
  }
}

void websocketInit() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("Wi-Fi connected");

  // Modem sleep (Arduino default) dozes the radio between AP beacons, which
  // stalls a steady 10 Hz stream for seconds at a time. Keep it awake.
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);

  webSocket.begin(SERVER_IP, SERVER_PORT, SERVER_PATH);

  webSocket.onEvent(webSocketEvent);
  webSocket.setReconnectInterval(RECONNECT_MS);
  // no library heartbeat: the RX_SILENCE_MS watchdog in websocketTask
  // replaces it (and the server doesn't reliably answer pings)

  signalQueue = xQueueCreate(8, sizeof(int));

  // Create an RTOS task to poll the websocket so we can FSM on other CPU
  // https://randomnerdtutorials.com/esp32-freertos-arduino-tasks
  xTaskCreatePinnedToCore(websocketTask, // Function
                          "WebTask",     // Name
                          10000,         // Stack size
                          NULL,          // Task input
                          1,             // Priority
                          &WebTask,
                          0 // Core #
  );
}

void websocketStats(uint32_t *drops, int *rssi) {
  *drops = wsDrops;
  *rssi = WiFi.RSSI(); // dBm; 0 when not connected
}

// --- Telemetry (FSM on core 1 -> websocket on core 0) ---
static portMUX_TYPE telemetryMux = portMUX_INITIALIZER_UNLOCKED;
static char telemetry_buf[384];
static bool telemetry_pending = false;

// Called from the FSM core. Only copies; never touches the socket.
void publishTelemetry(const char *msg) {
  portENTER_CRITICAL(&telemetryMux);
  strlcpy(telemetry_buf, msg, sizeof telemetry_buf);
  telemetry_pending = true;
  portEXIT_CRITICAL(&telemetryMux);
}

// Called from websocketTask on core 0, the only place we send.
static void sendTelemetry() {
  if (!authenticated)
    return;

  char buf[sizeof telemetry_buf];
  bool have = false;

  portENTER_CRITICAL(&telemetryMux);
  if (telemetry_pending) {
    memcpy(buf, telemetry_buf, sizeof buf);
    telemetry_pending = false;
    have = true;
  }
  portEXIT_CRITICAL(&telemetryMux);

  if (have)
    webSocket.sendTXT(buf); // send outside the critical section
}

// Im using Queue instead of mux for fun here, Jiacheng/Joon can fix it
// with their RTOS mastery

void signal(int signalCommand) { xQueueSend(signalQueue, &signalCommand, 0); }

static void sendSignals() {
  int c;
  while (xQueueReceive(signalQueue, &c, 0) == pdPASS) {
    char buf[64];
    snprintf(buf, sizeof buf, "%s set: STATE=%d,0", OTHER_CLIENT_ID, c);
    webSocket.sendTXT(buf);
  }
}
