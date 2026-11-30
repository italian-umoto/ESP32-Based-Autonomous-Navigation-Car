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

#if BOT_ID == 1
const char *CLIENT_ID = "MAGICSMOKE67";
#elif BOT_ID == 2
const char *CLIENT_ID = "MSMOKETEST01";
#endif

// NETWORK CONTFIG
const char *WIFI_SSID = SECRET_SSID;
const char *WIFI_PASSWORD = SECRET_PASS;

TaskHandle_t WebTask;
WebSocketsClient webSocket;
bool authenticated = false;
unsigned long lastSendTime = 0;

// uh oh
static void runScript();
static void sendTelemetry();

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
    runScript();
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
    String message;

    for (size_t i = 0; i < length; i++) {
      message += (char)payload[i];
    }

    Serial.print("Received: ");
    Serial.println(message);

    if (message.indexOf("\"authenticated\"") >= 0 &&
        message.indexOf("\"ok\"") >= 0) {
      authenticated = true;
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

  webSocket.begin(SERVER_IP, SERVER_PORT, SERVER_PATH);

  webSocket.onEvent(webSocketEvent);
  webSocket.setReconnectInterval(5000);
  webSocket.enableHeartbeat(15000, 3000, 2);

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

/* Tentative sending code
 * You can fill SCRIPT with whatever commands you want
 * in the form STATE, ARG, DELAY
 * where delay is time in ms until next send
 *
 * Setting script_enabled = true enables the script at compile time
 */
struct ScriptStep {
  int32_t state;
  int32_t arg;
  uint32_t hold_ms;
};

static const ScriptStep SCRIPT[] = {
    {1, 300, 2000}, {4, 200, 3000}, {1, 300, 2000},
    {3, 200, 3000}, {0, 0, 10000},
};
static constexpr size_t SCRIPT_LEN = sizeof(SCRIPT) / sizeof(SCRIPT[0]);

static bool script_enabled = false;
static size_t script_idx = 0;
static unsigned long next_send_at = 0;

static void runScript() {
  if (!script_enabled || !authenticated)
    return;
  if ((long)(millis() - next_send_at) < 0)
    return;

  const ScriptStep &s = SCRIPT[script_idx];
  char buf[64];
  snprintf(buf, sizeof buf, "%s set: STATE=%ld,%ld", CLIENT_ID, (long)s.state,
           (long)s.arg);
  webSocket.sendTXT(buf);
  Serial.printf("Sent: %s\n", buf);

  next_send_at = millis() + s.hold_ms;
  script_idx = (script_idx + 1) % SCRIPT_LEN;
}

// --- Telemetry (FSM on core 1 -> websocket on core 0) ---
static portMUX_TYPE telemetryMux = portMUX_INITIALIZER_UNLOCKED;
static char telemetry_buf[192];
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

void signal(int signalCommand) {
  char buf[64];
  snprintf(buf, sizeof buf, "%s set: STATE=%ld,0", CLIENT_ID,
           (long)signalCommand);
  webSocket.sendTXT(buf);
}
