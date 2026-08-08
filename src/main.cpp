#include <Arduino.h>

#include "cat_controller.h"

void setup() {
    Serial.begin(115200);
    Serial.println();
    Serial.println("ADSB-Cat starting");

    setupCat();

    Serial.println("Ready for commands");
}

void loop() {
    updateCat();

    // Yield time to the ESP8266 runtime and watchdog.
    delay(1);
}
