// Nur für Probefassungen (-D XHS60_TRIAL), wenn sich der Webserver oder der Weg für Updates ändert. Zwei Rückwege, die
// beide ohne den Webserver auskommen: Update über ArduinoOTA und nach Ablauf der Zeit oder nach drei Abstürzen
// automatisch zurück auf die Firmware im anderen Bereich.
#pragma once
#include <ArduinoOTA.h>

static const uint32_t TRIAL_MS = 15UL * 60 * 1000;
static RTC_NOINIT_ATTR uint32_t trialMagic, trialCrashes;

static void trialBack() {
  const esp_partition_t *p = esp_ota_get_next_update_partition(nullptr);
  if (p && esp_ota_set_boot_partition(p) == ESP_OK) esp_restart();  // prüft vorher, ob die Firmware dort vollständig ist
}

static void trialSetup() {
  if (trialMagic != 0x54524C31) trialCrashes = 0;
  trialMagic = 0x54524C31;
  switch (esp_reset_reason()) {
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: trialCrashes++; break;
    default: trialCrashes = 0;
  }
  if (trialCrashes >= 3) {
    trialCrashes = 0;
    trialBack();
  }
  // Eigene Task, damit der Rückweg auch bei hängender loop() funktioniert
  xTaskCreate([](void *) {
    while (millis() < TRIAL_MS || Update.isRunning()) vTaskDelay(pdMS_TO_TICKS(1000));
    trialBack();
    vTaskDelete(nullptr);
  }, "trial", 6144, nullptr, 2, nullptr);
}

static void trialTick() {
  static bool started = false;
  if (WiFi.status() != WL_CONNECTED) return;
  if (!started) {
    started = true;
    ArduinoOTA.setMdnsEnabled(false);
    ArduinoOTA.begin();
  }
  ArduinoOTA.handle();
}
