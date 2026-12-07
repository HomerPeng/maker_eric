// SPDX-License-Identifier: MIT OR CC0-1.0
// Minimal driver for Topwin's TWE0368NW58-CNG-A0: 3.68" E Ink Spectra 6
// (black, white, yellow, red, blue, green), 528 x 792 pixels, UltraChip
// UC8279E controller, 24-pin FPC. Tested on an ESP32 DevKit through a
// DESPI-C02 adapter (RESE switch on 0.47).
//
// Based on Topwin's reference code (TWE0368NW58-CNG-UC8279E 参考代码), with
// what it takes to fill the whole panel (see the README):
//   - the resolution command 0x61 must be sent: 792 sources x 600 gate lines.
//     Without it only 528 of the 792 rows are drawn;
//   - the controller's memory has 600 gate lines in two banks of 300, so a
//     picture of 528 lines is followed by 72 padding lines (white). With a
//     gate resolution of 528 the second half lands 36 lines too far: a blank
//     strip in the middle and the rest shifted.
//
// The panel draws a picture in two passes; each pass gets the whole picture
// at 2 bits per pixel (its own colour map) and is shown with its own
// waveform, picked by the panel's temperature sensor.
//
// License: MIT OR CC0-1.0, your choice (see README.md).
#pragma once

#include <Arduino.h>

class EpdTwe0368 {
public:
    // The panel's scan order: 528 gate lines (the panel's columns, seen
    // upright with the FPC at the top) of 792 source pixels each.
    static const uint16_t LINE_PIXELS = 792;  // sources
    static const uint16_t LINES = 528;        // gate lines used by the panel
    static const uint16_t RAM_LINES = 600;    // gate lines in the controller's memory
    static const uint32_t IMAGE_BYTES = (uint32_t)LINE_PIXELS * LINES / 2;  // 4-bit codes: 209088

    EpdTwe0368(int sck, int mosi, int cs, int dc, int rst, int busy, uint32_t spiHz = 4000000);

    // Hardware reset, panel set-up, temperature read. False if the panel
    // doesn't respond (BUSY stays low: check wiring and power).
    bool begin();

    // The temperature the panel reported (degrees C); the waveform depends
    // on it.
    int temperature() const { return tempC_; }

    // Show a picture: IMAGE_BYTES bytes in the panel's scan order, Topwin's
    // 4-bit colour codes (black 0, white 1, yellow 2, red 3, blue 5, green 6),
    // two pixels per byte, first pixel in the high nibble. May point into
    // flash (a const array). Takes some 20-40 s. False on a time-out.
    bool show(const uint8_t* image);

    // Switch the panel's power off and put the controller in deep sleep
    // (about 1 uA). The picture stays. Only begin() wakes it again.
    void sleep();

private:
    void reset();
    void command(uint8_t cmd);
    void data(uint8_t value);
    void commandWith(uint8_t cmd, std::initializer_list<uint8_t> values);
    void sendBytes(const uint8_t* buf, size_t len);
    bool waitIdle(uint32_t timeoutMs);
    int readTemperature();
    bool pass(uint8_t which, const uint8_t* image);

    int sck_, mosi_, cs_, dc_, rst_, busy_;
    uint32_t hz_;
    int tempC_ = 20;
    uint8_t waveform_[2] = {22, 27};
};
