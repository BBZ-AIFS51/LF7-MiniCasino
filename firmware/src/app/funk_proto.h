// Funk zwischen Kartenleser (zweiter ESP32-S3 mit PN532) und Casino: ESP-NOW, direkt von Chip zu Chip,
// ohne Router. Beide bleiben fest auf Kanal 6, demselben Kanal wie das WLAN des Web-Admins.
#pragma once
#include <stdint.h>

namespace funk {
constexpr uint8_t CHANNEL = 6;
constexpr uint32_t MAGIC = 0x464E434D;  // "MCNF"
constexpr uint8_t UID_MAX = 10;

enum Kind : uint8_t { KIND_CARD = 1, KIND_ACK = 2, KIND_HELLO = 3 };

struct __attribute__((packed)) Packet {
  uint32_t magic;
  uint8_t kind;
  uint8_t len;
  uint8_t uid[UID_MAX];
  uint32_t seq;  // je Karte eine neue Nummer; der Leser schickt jede Karte dreimal, das Casino zaehlt sie einmal
};
}  // namespace funk
