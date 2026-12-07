// SPDX-License-Identifier: MIT OR CC0-1.0
// Example: show a six-colour picture on Topwin's TWE0368NW58-CNG-A0
// (3.68", 528 x 792, E Ink Spectra 6, UC8279E) with an ESP32 and a
// DESPI-C02 adapter. See README.md for the wiring, the settings and how to
// show your own picture (tools/convert_image.py).
//
// What it does: wake the panel, read its temperature, draw the picture in
// image_data.h (some 20-40 s, the panel flashes a few times; that is
// normal), switch the panel off. The picture stays without power. Then the
// ESP32 sleeps too; press its reset button (EN) to draw again.
//
// License: MIT OR CC0-1.0, your choice (see README.md).

#include <esp_sleep.h>

#include "epd_twe0368nw58.h"
#include "image_data.h"

// Wiring: ESP32 DevKit (VSPI) -> DESPI-C02. Change to suit your board.
static const int PIN_SCK = 18;   // DESPI-C02 SCK
static const int PIN_MOSI = 23;  // DESPI-C02 SDI (also read back for the temperature)
static const int PIN_CS = 5;     // DESPI-C02 CS
static const int PIN_DC = 17;    // DESPI-C02 D/C
static const int PIN_RST = 16;   // DESPI-C02 RES
static const int PIN_BUSY = 4;   // DESPI-C02 BUSY (low = busy)

static EpdTwe0368 epd(PIN_SCK, PIN_MOSI, PIN_CS, PIN_DC, PIN_RST, PIN_BUSY);

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("\nTWE0368NW58 example");

    if (!epd.begin()) {
        Serial.println("The panel does not respond (BUSY stays low): check the wiring, "
                       "3.3 V power and the FPC (contacts facing the right way).");
        return;
    }
    Serial.printf("Panel temperature: %d C\n", epd.temperature());

    uint32_t started = millis();
    Serial.println("Drawing (two passes)...");
    bool ok = epd.show(IMAGE_DATA);
    epd.sleep();
    Serial.printf("%s after %lu s\n", ok ? "Done" : "Time-out while refreshing",
                  (unsigned long)((millis() - started) / 1000));

    // The datasheet suggests updating the panel at least once a day. This
    // example draws once; a real frame would wake up (e.g. deep sleep with a
    // timer) and redraw at least daily.
    Serial.flush();
    esp_deep_sleep_start();
}

void loop() {}
