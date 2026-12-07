#include <Arduino.h>

#include "RadioApp.h"

// En ESP-IDF 5.4, esp_brownout_init() activa LVL=7 antes de setup(), provocando
// reinicios en bucle en esta placa de expansión. Neutralizarlo en el enlace
// equivale al WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0) previo de IDF 4.4.
extern "C" void __wrap_esp_brownout_init(void) {}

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
