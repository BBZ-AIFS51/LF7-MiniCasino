#include "sound.h"

#include <Arduino.h>
#include <Wire.h>

#include "Audio.h"

namespace {
Audio audio;
QueueHandle_t queue = nullptr;

void task(void*) {
  uint8_t fx;
  for (;;) {
    if (xQueueReceive(queue, &fx, portMAX_DELAY) != pdTRUE) continue;
    switch (fx) {
      case sound::Click: audio.tone(1900, 18, 0.22f); break;
      case sound::Tick: audio.tone(3200, 8, 0.18f); break;
      case sound::Whoosh: audio.sweep(500, 1400, 90, 0.18f); break;
      case sound::Start: {
        const float n[] = {392.0f, 523.25f, 659.25f, 783.99f, 1046.5f};
        for (int i = 0; i < 5; i++) audio.tone(n[i], i == 4 ? 300 : 80, 0.3f);
        break;
      }
      case sound::Win: {
        const float n[] = {523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f};
        for (int i = 0; i < 5; i++) audio.tone(n[i], i == 4 ? 380 : 70, 0.32f);
        break;
      }
      case sound::Lose: audio.sweep(420, 180, 380, 0.3f); break;
      case sound::Chip:
        audio.tone(2600, 12, 0.22f);
        audio.tone(3400, 18, 0.18f);
        break;
      case sound::Error:
        audio.tone(220, 70, 0.3f);
        audio.silence(40);
        audio.tone(220, 90, 0.3f);
        break;
      case sound::BigWin: {
        const float n[] = {523.25f, 659.25f, 783.99f, 1046.5f, 783.99f, 1046.5f, 1318.5f, 1568.0f};
        for (int i = 0; i < 8; i++) audio.tone(n[i], i == 7 ? 500 : 85, 0.34f);
        break;
      }
    }
    audio.silence(20);
  }
}
}  // namespace

namespace sound {

void begin() {
  audio.begin(Wire);
  queue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreatePinnedToCore(task, "sound", 4096, nullptr, 3, nullptr, 0);
}

void play(Fx fx) {
  if (!queue) return;
  uint8_t v = fx;
  xQueueSend(queue, &v, 0);
}

void setVolume(uint8_t percent) { audio.setVolume(percent); }

}  // namespace sound
