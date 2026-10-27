#include <Arduino.h>

#include "RadioApp.h"

RadioApp radioApp;

void setup() {
    Serial.begin(115200);
    Serial.println("\n--- BOOTING RADIO ESP32-S3 ---");
    Serial.printf("[boot] reset reason: %d\n", (int)esp_reset_reason());
    radioApp.setup();
}

void loop() {
    radioApp.loop();
}
