#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

// hardware configuration
constexpr uint8_t LED_PIN = D1; // GPIO5
constexpr uint8_t LED_COUNT = 5;
constexpr uint8_t BUTTON_PIN = D3; // GPIO0, active low

// Describe the connected LED strip
// NEO_GRB means each LED expects color bytes in green-red-blue order
// NEO_KHZ800 is the signaling speed used
Adafruit_NeoPixel pixels(
    LED_COUNT,
    LED_PIN,
    NEO_GRB + NEO_KHZ800
);

// Set every pixel to the same color
void showColor(uint8_t red, uint8_t green, uint8_t blue) {
    for (uint8_t i = 0; i < LED_COUNT; i++) {
        pixels.setPixelColor(i, pixels.Color(red, green, blue));
    }
    // Changes do not reach LED until show() is called
    pixels.show();
}

// Simple startup test
void runLedTest() {
    Serial.println("Testing individual pixels");

    for (uint8_t i = 0; i < LED_COUNT; i++) {
        pixels.clear();
        pixels.setPixelColor(i, pixels.Color(255, 255, 255));
        pixels.show();

        Serial.printf("Pixel %u\n", i);
        delay(500);
    }

    Serial.println("Testing red");
    showColor(255, 0, 0);
    delay(750);

    Serial.println("Testing green");
    showColor(0, 255, 0);
    delay(750);

    Serial.println("Testing blue");
    showColor(0, 0, 255);
    delay(750);
}

// Arduino calls setup() once after booting
void setup() {
    Serial.begin(115200);
    Serial.println();
    Serial.println("ADSB-Cat starting");

    // The button connects GPIO0 to ground when pressed
    pinMode(BUTTON_PIN, INPUT_PULLUP);

    pixels.begin();

    // Limit power during development
    pixels.setBrightness(32);

    pixels.clear();
    pixels.show();

    runLedTest();

    Serial.println("LED test complete");

    // Finish on dim purple
    showColor(100, 0, 150);
}

// Arduino calls loop() repeatedly after setup()
void loop() {
    // TODO: Add button handling and animations later
    delay(10);
}