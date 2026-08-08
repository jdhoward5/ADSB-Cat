#include "cat_controller.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

constexpr uint8_t LED_PIN = D1;       // GPIO5
constexpr uint8_t LED_COUNT = 5;
constexpr uint8_t BUTTON_PIN = D3;    // GPIO0, active low
constexpr unsigned long SIGNAL_TIMEOUT_MS = 5000;
constexpr size_t COMMAND_BUFFER_SIZE = 32;

Adafruit_NeoPixel pixels(
    LED_COUNT,
    LED_PIN,
    NEO_GRB + NEO_KHZ800
);

enum class DisplayMode {
    Idle,
    Signal
};

struct CatState {
    DisplayMode mode;
    float rssi;
    unsigned long lastUpdate;
};

CatState catState{
    DisplayMode::Idle,
    -100.0f,
    0
};

bool displayDirty = true;

// Send one RGB color to every pixel in the lamp.
void showColor(uint8_t red, uint8_t green, uint8_t blue) {
    for (uint8_t index = 0; index < LED_COUNT; index++) {
        pixels.setPixelColor(index, pixels.Color(red, green, blue));
    }

    pixels.show();
}

// Update controller state from one complete, null-terminated command line.
void handleCommand(const char* command) {
    if (std::strcmp(command, "IDLE") == 0) {
        catState.mode = DisplayMode::Idle;
        catState.rssi = -100.0f;
        catState.lastUpdate = 0;
        displayDirty = true;

        Serial.println("OK IDLE");
        return;
    }

    if (std::strncmp(command, "RSSI,", 5) == 0) {
        const char* valueStart = command + 5;
        char* valueEnd = nullptr;
        float parsedRssi = std::strtof(valueStart, &valueEnd);

        bool invalidNumber =
            valueEnd == valueStart ||
            *valueEnd != '\0' ||
            !std::isfinite(parsedRssi);

        bool outsideRange =
            parsedRssi < -100.0f ||
            parsedRssi > 0.0f;

        if (invalidNumber || outsideRange) {
            Serial.println("ERR: invalid RSSI");
            return;
        }

        catState.mode = DisplayMode::Signal;
        catState.rssi = parsedRssi;
        catState.lastUpdate = millis();
        displayDirty = true;

        Serial.printf("OK RSSI %.1f\n", parsedRssi);
        return;
    }

    Serial.print("ERR: unknown command: ");
    Serial.println(command);
}

// Consume all currently available serial bytes without blocking for a full line.
void readSerialCommands() {
    static char buffer[COMMAND_BUFFER_SIZE];
    static size_t length = 0;
    static bool overflow = false;

    while (Serial.available() > 0) {
        char character = static_cast<char>(Serial.read());

        // Terminals commonly send CRLF; newline alone terminates a command.
        if (character == '\r') {
            continue;
        }

        if (character == '\n') {
            if (overflow) {
                Serial.println("ERR: command too long");
            } else if (length > 0) {
                buffer[length] = '\0';
                handleCommand(buffer);
            }

            length = 0;
            overflow = false;
            continue;
        }

        if (overflow) {
            continue;
        }

        if (length < COMMAND_BUFFER_SIZE - 1) {
            buffer[length] = character;
            length++;
        } else {
            overflow = true;
        }
    }
}

// Return to idle when the Pi stops supplying fresh signal information.
void updateState() {
    if (catState.mode != DisplayMode::Signal) {
        return;
    }

    unsigned long age = millis() - catState.lastUpdate;
    if (age >= SIGNAL_TIMEOUT_MS) {
        catState.mode = DisplayMode::Idle;
        catState.rssi = -100.0f;
        displayDirty = true;

        Serial.println("STATE IDLE timeout");
    }
}

// Translate the current state into a lamp color only when state has changed.
void renderDisplay() {
    if (!displayDirty) {
        return;
    }

    if (catState.mode == DisplayMode::Idle) {
        showColor(100, 0, 150);
    } else if (catState.rssi < -28.0f) {
        showColor(0, 0, 255);
    } else if (catState.rssi < -20.0f) {
        showColor(0, 180, 255);
    } else if (catState.rssi < -13.0f) {
        showColor(0, 255, 40);
    } else if (catState.rssi < -8.0f) {
        showColor(255, 100, 0);
    } else {
        showColor(255, 0, 0);
    }

    displayDirty = false;
}

} // namespace

void setupCat() {
    pinMode(BUTTON_PIN, INPUT_PULLUP);

    pixels.begin();
    pixels.setBrightness(32);
    pixels.clear();
    pixels.show();

    renderDisplay();
}

void updateCat() {
    readSerialCommands();
    updateState();
    renderDisplay();
}
