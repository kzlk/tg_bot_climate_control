#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <cmath>
#include <cstring>

#include "secrets.h"

namespace {
constexpr uint8_t DHT_PIN = 10; // GPIO10 (adjust as needed for ESP32-S3)
constexpr uint8_t DHT_TYPE = DHT11;

constexpr unsigned long BOT_POLL_INTERVAL_MS = 1000;
constexpr unsigned long SENSOR_SAMPLE_INTERVAL_MS = 60000;
constexpr unsigned long WIFI_RECONNECT_INTERVAL_MS = 10000;
constexpr unsigned long MIN_DHT_READ_INTERVAL_MS = 2000;

constexpr float TEMPERATURE_PUSH_THRESHOLD = 0.7f;
constexpr float HUMIDITY_PUSH_THRESHOLD = 3.0f;

DHT dht(DHT_PIN, DHT_TYPE);
WiFiClientSecure secureClient;
UniversalTelegramBot bot(TELEGRAM_BOT_TOKEN, secureClient);

unsigned long lastBotPollMillis = 0;
unsigned long lastSensorSampleMillis = 0;
unsigned long lastPushMillis = 0;
unsigned long lastWiFiRetryMillis = 0;
float cachedTemperature = NAN;
float cachedHumidity = NAN;
float lastPushTemperature = NAN;
float lastPushHumidity = NAN;
unsigned long pushIntervalMinutes = TELEGRAM_PUSH_INTERVAL_MINUTES;

}  // namespace

unsigned long clampIntervalMinutes(unsigned long minutes) {
  if (minutes < 1) {
    return 1;
  }
  if (minutes > 180) {
    return 180;
  }
  return minutes;
}

bool hasConfiguredChatId() {
  return TELEGRAM_CHAT_ID[0] != '\0' &&
         std::strcmp(TELEGRAM_CHAT_ID, "123456789") != 0;
}

bool isAuthorizedChat(const String& chatId) {
  if (chatId.length() == 0) {
    return false;
  }

  if (chatId == TELEGRAM_CHAT_ID && hasConfiguredChatId()) {
    return true;
  }

  String allowed = String(TELEGRAM_ALLOWED_CHAT_IDS);
  allowed.trim();

  if (allowed.length() == 0 || allowed.equalsIgnoreCase("none")) {
    return chatId == TELEGRAM_CHAT_ID && hasConfiguredChatId();
  }

  int start = 0;
  while (start < allowed.length()) {
    int delimiter = allowed.indexOf(',', start);
    if (delimiter < 0) {
      delimiter = allowed.length();
    }
    String token = allowed.substring(start, delimiter);
    token.trim();
    if (token.length() > 0 && chatId == token) {
      return true;
    }
    start = delimiter + 1;
  }

  return false;
}

void connectToWiFi() {
  if (WIFI_SSID[0] == '\0') {
    Serial.println(F("⚠️ Wi-Fi SSID is empty. Update secrets.h"));
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print(F("Connecting to Wi-Fi network: "));
  Serial.print(WIFI_SSID);

  unsigned long attemptStart = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');

  if (millis() - attemptStart > 20000) {
      Serial.println();
      Serial.println(F("Retrying Wi-Fi association..."));
      WiFi.disconnect();
      delay(500);
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      attemptStart = millis();
    }
  }

  Serial.println();
  Serial.print(F("Wi-Fi connected. IP: "));
  Serial.println(WiFi.localIP());
  lastWiFiRetryMillis = millis();
}

bool ensureWiFiConnected() {
  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }

  unsigned long now = millis();
  if (now - lastWiFiRetryMillis < WIFI_RECONNECT_INTERVAL_MS) {
    return false;
  }

  Serial.println(F("Wi-Fi link lost. Attempting reconnection..."));
  connectToWiFi();
  return WiFi.status() == WL_CONNECTED;
}

bool sampleSensor() {
  const unsigned long now = millis();
  if (now - lastSensorSampleMillis < MIN_DHT_READ_INTERVAL_MS) {
    return !isnan(cachedHumidity) && !isnan(cachedTemperature);
  }

  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();

  if (isnan(humidity) || isnan(temperature)) {
    Serial.println(F("⚠️ Failed to read from DHT11 sensor."));
    return false;
  }

  cachedHumidity = humidity;
  cachedTemperature = temperature;
  lastSensorSampleMillis = now;

  Serial.print(F("DHT11 -> Temperature: "));
  Serial.print(cachedTemperature, 1);
  Serial.print(F(" °C | Humidity: "));
  Serial.print(cachedHumidity, 1);
  Serial.println(F(" %"));

  return true;
}

bool shouldSendPush(float humidity, float temperature, unsigned long now) {
  if (!hasConfiguredChatId()) {
    return false;
  }

  if (isnan(humidity) || isnan(temperature)) {
    return false;
  }

  const unsigned long intervalMinutes = clampIntervalMinutes(pushIntervalMinutes);
  const unsigned long intervalMs = intervalMinutes * 60000UL;

  if (lastPushMillis == 0 || now - lastPushMillis >= intervalMs) {
    return true;
  }

  if (isnan(lastPushHumidity) || isnan(lastPushTemperature)) {
    return true;
  }

  if (fabs(temperature - lastPushTemperature) >= TEMPERATURE_PUSH_THRESHOLD) {
    return true;
  }

  if (fabs(humidity - lastPushHumidity) >= HUMIDITY_PUSH_THRESHOLD) {
    return true;
  }

  return false;
}

String formatReading(float humidity, float temperature) {
  if (isnan(humidity) || isnan(temperature)) {
    return F("Sensor reading is unavailable right now.");
  }

  String message;
  message.reserve(120);
  message += F("🌡 Temperature: ");
  message += String(temperature, 1);
  message += F(" °C\n");
  message += F("💧 Humidity: ");
  message += String(humidity, 1);
  message += F(" %");
  return message;
}

void sendStatusMessage(const String& chatId, float humidity, float temperature) {
  String message = formatReading(humidity, temperature);
  message += F("\n\n📡 Wi-Fi RSSI: ");
  message += String(WiFi.RSSI());
  message += F(" dBm");
  bot.sendMessage(chatId, message, "Markdown");
}

String buildHelpMessage(const String& userName) {
  String message;
  message.reserve(240);

  if (userName.length() > 0) {
    message += F("Hello, ");
    message += userName;
    message += F("! 👋\n\n");
  }

  message += F("Available commands:\n");
  message += F("• /status – get the latest sensor reading\n");
  message += F("• /setinterval <minutes> – change automatic push cadence (1-180)\n");
  message += F("• /ping – check that the bot is responsive\n");
  message += F("• /help – show this list again\n\n");
  message += F("Current automatic push interval: ");
  message += String(clampIntervalMinutes(pushIntervalMinutes));
  message += F(" minute(s).");

  if (!hasConfiguredChatId()) {
    message += F("\n\n⚠️ Automatic push notifications are disabled. Set TELEGRAM_CHAT_ID in secrets.h to enable them.");
  }

  return message;
}

bool isDigits(const String& value) {
  if (value.length() == 0) {
    return false;
  }
  for (uint32_t i = 0; i < value.length(); ++i) {
    if (!isDigit(value[i])) {
      return false;
    }
  }
  return true;
}

void handleSetIntervalCommand(const String& chatId, const String& text) {
  const int separator = text.indexOf(' ');
  if (separator < 0) {
    bot.sendMessage(chatId,
                    F("Usage: /setinterval <minutes> (choose a value between 1 and 180)."));
    return;
  }

  String value = text.substring(separator + 1);
  value.trim();

  if (!isDigits(value)) {
    bot.sendMessage(chatId, F("Please provide the interval as a number of minutes."));
    return;
  }

  long requestedMinutes = value.toInt();
  if (requestedMinutes <= 0) {
    bot.sendMessage(chatId, F("Interval must be at least 1 minute."));
    return;
  }

  const unsigned long clamped = clampIntervalMinutes(static_cast<unsigned long>(requestedMinutes));
  pushIntervalMinutes = clamped;
  lastPushMillis = 0;  // allow an immediate push with the new interval

  String confirmation = F("✅ Automatic push interval set to ");
  confirmation += String(clamped);
  confirmation += (clamped == 1) ? F(" minute.") : F(" minutes.");
  bot.sendMessage(chatId, confirmation, "Markdown");
}

void handleNewMessages(int numNewMessages) {
  for (int i = 0; i < numNewMessages; ++i) {
    const String& chatId = bot.messages[i].chat_id;
    String text = bot.messages[i].text;
    text.trim();
    const String& fromName = bot.messages[i].from_name;

    if (!isAuthorizedChat(chatId)) {
      bot.sendMessage(chatId, F("❌ You're not authorized to use this bot."));
      continue;
    }

    if (text.equalsIgnoreCase("/start") || text.equalsIgnoreCase("/help")) {
      bot.sendMessage(chatId, buildHelpMessage(fromName), "Markdown");
    } else if (text.equalsIgnoreCase("/status")) {
  if (sampleSensor()) {
        sendStatusMessage(chatId, cachedHumidity, cachedTemperature);
      } else {
        bot.sendMessage(chatId,
                        F("⚠️ Unable to read from the DHT11 sensor right now. Please try again in a moment."));
      }
    } else if (text.startsWith("/setinterval")) {
      handleSetIntervalCommand(chatId, text);
    } else if (text.equalsIgnoreCase("/ping")) {
      bot.sendMessage(chatId, F("🏓 Pong!"));
    } else {
      bot.sendMessage(chatId, F("I didn't recognize that command. Type /help to see what's available."),
                      "Markdown");
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println(F("Booting climate monitor..."));

  dht.begin();
  delay(2000);  // Allow sensor to stabilize

  connectToWiFi();

  secureClient.setInsecure();  // ⚠️ Consider loading the Telegram root certificate for production use.
  secureClient.setTimeout(15000);

  if (ensureWiFiConnected() && sampleSensor() && hasConfiguredChatId() &&
      isAuthorizedChat(String(TELEGRAM_CHAT_ID))) {
    sendStatusMessage(String(TELEGRAM_CHAT_ID), cachedHumidity, cachedTemperature);
    lastPushMillis = millis();
    lastPushHumidity = cachedHumidity;
    lastPushTemperature = cachedTemperature;
  }

  Serial.println(F("Setup complete."));
}

void loop() {
  const unsigned long now = millis();

  ensureWiFiConnected();

  if (now - lastSensorSampleMillis >= SENSOR_SAMPLE_INTERVAL_MS) {
    if (sampleSensor()) {
      if (shouldSendPush(cachedHumidity, cachedTemperature, now) &&
          isAuthorizedChat(String(TELEGRAM_CHAT_ID))) {
        sendStatusMessage(String(TELEGRAM_CHAT_ID), cachedHumidity, cachedTemperature);
        lastPushMillis = now;
        lastPushHumidity = cachedHumidity;
        lastPushTemperature = cachedTemperature;
      }
    }
  }

  if (now - lastBotPollMillis >= BOT_POLL_INTERVAL_MS && ensureWiFiConnected()) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    while (numNewMessages) {
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    lastBotPollMillis = now;
  }
}