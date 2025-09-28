# Telegram Climate Monitor (ESP32-S3 + DHT11)

An ESP32-S3 DevKitC N16R8 firmware that reads temperature and humidity from a DHT11 sensor and exposes the data through a Telegram bot. The bot can answer on-demand commands, enforce an allow-list of chat IDs, and push automatic updates when the readings change or at a fixed cadence.

## Features

- Connects your ESP32-S3 DevKitC to Wi-Fi and Telegram.
- Polls a DHT11 sensor for temperature and humidity.
- `/status`, `/help`, `/ping`, and `/setinterval <minutes>` bot commands.
- Automatic push messages to a configured chat when the readings drift or on a schedule.
- Wi-Fi auto-reconnect and fault handling for flaky sensors.
- Telegram allow-list to ensure only approved chat IDs receive data or issue commands.

## Hardware

| ESP32-S3 DevKitC | DHT11 |
| ---------------- | ----- |
| 3V3              | VCC   |
| G                | GND   |
| GPIO10 (default) | DATA  |

> 💡 If your DHT11 breakout does not include a pull-up resistor on the DATA line, add a 10 kΩ resistor between VCC and DATA.

## Before you build

1. **Create your Telegram bot**
   - Chat with [@BotFather](https://t.me/BotFather) and follow the prompts to obtain a bot token.
   - Start a conversation (or add the bot to a group) and send a message so the bot can discover the chat.
   - You can find the numerical chat ID using tools like [@RawDataBot](https://t.me/RawDataBot) or any Telegram API explorer.

2. **Configure secrets**
   - Copy `include/secrets_template.h` to `include/secrets.h` (already created with placeholders).
   - Replace all placeholder values with your Wi-Fi SSID/password, bot token, and target chat ID.
   - Populate `TELEGRAM_ALLOWED_CHAT_IDS` with a comma-separated list of chat IDs that should be able to use the bot (leave blank to allow only `TELEGRAM_CHAT_ID`).
   - Optionally tweak `TELEGRAM_PUSH_INTERVAL_MINUTES` (default: 5 minutes).

3. **Install PlatformIO** if you have not already (`pip install platformio` or use the VS Code extension).

## Build and upload

```powershell
platformio run -e esp32s3_n16r8
platformio run -e esp32s3_n16r8 -t upload --upload-port COM20
platformio device monitor -e esp32s3_n16r8
```

The first command validates that the firmware compiles with your credentials in place. The second uploads it over USB, and the third opens the serial monitor at 115200 baud.

## Bot commands

- `/start` or `/help` – show available commands and current auto-push interval.
- `/status` – fetch an immediate sensor reading.
- `/setinterval <minutes>` – change the minimum delay between automatic push notifications (1–180 minutes).
- `/ping` – sanity check that the bot is alive.

Automatic pushes are sent to `TELEGRAM_CHAT_ID` when:

- The configured interval has elapsed, **or**
- Temperature changes by ≥ 0.7 °C, **or**
- Humidity changes by ≥ 3 % RH.

## Security note

For simplicity the firmware calls `WiFiClientSecure::setInsecure()` to talk to the Telegram HTTPS API without bundling a root certificate. For production deployments you should embed the current Telegram root CA and call `setTrustAnchors()` instead, so that TLS certificates are properly validated.

## Troubleshooting

- **Stuck on “Connecting to Wi-Fi”** – double-check `WIFI_SSID`/`WIFI_PASSWORD` in `secrets.h`.
- **Bot does not send proactive updates** – ensure `TELEGRAM_CHAT_ID` is the numeric ID of a chat where the bot is allowed to post messages and that it also appears in `TELEGRAM_ALLOWED_CHAT_IDS` (or leave that list empty to allow only the chat ID above).
- **DHT11 read failures** – verify wiring, power (3.3 V), and consider shortening the cable or slowing the sample interval.

Feel free to adjust pin assignments or thresholds directly in `src/main.cpp` if your hardware layout differs.
