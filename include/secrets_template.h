#pragma once

// Copy this file to `include/secrets.h` and replace the placeholder values
// with your actual Wi-Fi credentials and Telegram configuration.

constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
constexpr char TELEGRAM_BOT_TOKEN[] = "123456789:ABCDEF-your-bot-token";
// Chat ID can be a user ID (for direct messages) or group/channel ID.
constexpr char TELEGRAM_CHAT_ID[] = "123456789";
// Comma-separated list of chat IDs allowed to interact with the bot.
// Leave empty to fallback to TELEGRAM_CHAT_ID only.
constexpr char TELEGRAM_ALLOWED_CHAT_IDS[] = "123456789";

// Optional: tweak the minimum minutes between automatic sensor push updates.
constexpr unsigned long TELEGRAM_PUSH_INTERVAL_MINUTES = 5;