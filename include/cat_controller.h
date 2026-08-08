#pragma once

// Initialize the Pusheen lamp hardware and its initial display state.
void setupCat();

// Process pending commands, expire stale signals, and refresh the display.
void updateCat();
