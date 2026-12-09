// SPDX-License-Identifier: MIT OR CC0-1.0
#include "epd_twe0368nw58.h"

#include <SPI.h>

// ---- colour maps ------------------------------------------------------------
//
// Each pass sends every pixel as 2 bits, four pixels per byte, first pixel
// in the top two bits. Which 2-bit value a colour gets differs per pass
// (color_map and color_map1 in Topwin's reference code), indexed by the
// 4-bit colour code: black 0, white 1, yellow 2, red 3, blue 5, green 6.
static const uint8_t PASS_MAP[2][16] = {
    {1, 1, 2, 3, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {0, 1, 1, 3, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
};

EpdTwe0368::EpdTwe0368(int sck, int mosi, int cs, int dc, int rst, int busy, uint32_t spiHz)
    : sck_(sck), mosi_(mosi), cs_(cs), dc_(dc), rst_(rst), busy_(busy), hz_(spiHz) {}

// ---- low level --------------------------------------------------------------

// Reset timing as in Topwin's EPD_Reset().
void EpdTwe0368::reset() {
    digitalWrite(rst_, HIGH);
    delay(20);
    digitalWrite(rst_, LOW);
    delay(100);
    digitalWrite(rst_, HIGH);
    delay(100);
}

// 4-wire SPI (BS pin low): D/C low = command, high = data. Mode 0, MSB first.
void EpdTwe0368::command(uint8_t cmd) {
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(dc_, LOW);
    digitalWrite(cs_, LOW);
    SPI.transfer(cmd);
    digitalWrite(cs_, HIGH);
    digitalWrite(dc_, HIGH);
    SPI.endTransaction();
}

void EpdTwe0368::data(uint8_t value) {
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(dc_, HIGH);
    digitalWrite(cs_, LOW);
    SPI.transfer(value);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
}

void EpdTwe0368::commandWith(uint8_t cmd, std::initializer_list<uint8_t> values) {
    command(cmd);
    for (uint8_t v : values) data(v);
}

void EpdTwe0368::sendBytes(const uint8_t* buf, size_t len) {
    SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
    digitalWrite(dc_, HIGH);
    digitalWrite(cs_, LOW);
    SPI.writeBytes(buf, len);
    digitalWrite(cs_, HIGH);
    SPI.endTransaction();
}

// BUSY is LOW while the controller is busy (refreshing, reading the
// temperature sensor, ...): send nothing then (datasheet, note 5-3).
bool EpdTwe0368::waitIdle(uint32_t timeoutMs) {
    uint32_t start = millis();
    while (digitalRead(busy_) == LOW) {
        if (millis() - start > timeoutMs) return false;
        delay(10);
    }
    return true;
}

// The panel's internal temperature sensor. Command 0x40 measures; the
// controller then answers with one byte on the data line (SDA, our MOSI),
// which is read by clocking it in by hand, as Topwin's EPD_read() does
// (bit read while the clock is low, then a clock pulse). The datasheet says
// the serial interface is write-only, but this works on the TWE0368NW58
// (19-20 C read in a room at that temperature).
int EpdTwe0368::readTemperature() {
    command(0x40);
    if (!waitIdle(2000)) return -128;
    SPI.end();  // take the pins from the SPI peripheral
    pinMode(sck_, OUTPUT);
    pinMode(mosi_, INPUT_PULLUP);
    digitalWrite(sck_, LOW);
    digitalWrite(dc_, HIGH);
    digitalWrite(cs_, LOW);
    uint8_t value = 0;
    for (int i = 0; i < 8; i++) {
        delayMicroseconds(2);
        value = (value << 1) | (digitalRead(mosi_) ? 1 : 0);
        digitalWrite(sck_, HIGH);
        delayMicroseconds(2);
        digitalWrite(sck_, LOW);
    }
    digitalWrite(cs_, HIGH);
    pinMode(mosi_, OUTPUT);
    SPI.begin(sck_, -1, mosi_, cs_);
    if (value == 0xFF) return -128;  // nothing drove the line (pull-up)
    return (int8_t)value;
}

// ---- set-up -----------------------------------------------------------------

bool EpdTwe0368::begin() {
    pinMode(cs_, OUTPUT);
    pinMode(dc_, OUTPUT);
    pinMode(rst_, OUTPUT);
    pinMode(busy_, INPUT);
    digitalWrite(cs_, HIGH);
    digitalWrite(dc_, HIGH);
    SPI.begin(sck_, -1, mosi_, cs_);

    reset();
    if (!waitIdle(2000)) return false;

    // Panel setting. 0x2B = Topwin's "scan 3" (UD=1); 0x27, 0x2F and 0x23 are
    // their scans 1, 2 and 4, which mirror the picture top-bottom and/or
    // left-right (for scans 1 and 4 Topwin also moves the gate window to
    // 72..599).
    commandWith(0x00, {0x2B, 0x2A});

    // Resolution: 792 sources x 600 gate lines. Topwin's reference code
    // leaves this out; then only 528 of the 792 rows are refreshed (the
    // bottom two thirds, seen upright), whatever the window below says.
    // 600, not 528: the controller's memory has two banks of 300 gate lines;
    // with 528 it puts the second half of the picture 36 lines on (a blank
    // strip in the middle). The 72 unused lines are padded in pass().
    commandWith(0x61, {(uint8_t)(LINE_PIXELS >> 8), (uint8_t)(LINE_PIXELS & 0xFF),
                       (uint8_t)(RAM_LINES >> 8), (uint8_t)(RAM_LINES & 0xFF)});

    // Window: sources 0..791, gate lines 0..527 (the panel's lines), as in
    // Topwin's code.
    commandWith(0x83, {0x00, 0x00, 0x03, 0x17, 0x00, 0x00, 0x02, 0x0F, 0x01});

    // The rest of Topwin's EPD_init(), unchanged.
    commandWith(0x01, {0x07, 0x00});              // power setting
    commandWith(0x03, {0x10, 0x54, 0x44});        // power off sequence
    commandWith(0x06, {0x25, 0x25, 0x3C, 0x17});  // booster soft start
    commandWith(0x30, {0x08});                    // PLL
    commandWith(0x41, {0x00});                    // internal temperature sensor
    commandWith(0x50, {0x37});                    // VCOM and data interval
    commandWith(0x62, {0x02, 0x02});
    commandWith(0xE7, {0x1C});
    commandWith(0xE3, {0x22});                    // power saving
    commandWith(0xE9, {0x01});
    commandWith(0xE1, {0x02});

    // Waveform per pass by temperature, Topwin's table (theirs leaves
    // exactly 5 C out; here it goes with the coldest step).
    int t = readTemperature();
    tempC_ = t == -128 ? 20 : t;  // no answer: assume room temperature
    if (tempC_ <= 5) { waveform_[0] = 2; waveform_[1] = 7; }
    else if (tempC_ <= 10) { waveform_[0] = 12; waveform_[1] = 17; }
    else if (tempC_ <= 20) { waveform_[0] = 22; waveform_[1] = 27; }
    else if (tempC_ <= 30) { waveform_[0] = 32; waveform_[1] = 37; }
    else { waveform_[0] = 42; waveform_[1] = 47; }
    return true;
}

// ---- drawing ----------------------------------------------------------------

// One pass: choose its waveform, send the whole picture at 2 bits per pixel
// (with this pass's colour map), pad to 600 lines, refresh.
bool EpdTwe0368::pass(uint8_t which, const uint8_t* image) {
    commandWith(0xE0, {0x02});
    commandWith(0xE6, {waveform_[which]});
    waitIdle(2000);
    command(0x10);  // data start transmission

    // Two 4-bit codes (one input byte) -> two 2-bit values; two input bytes
    // make one output byte. Converted in pieces to keep RAM use small.
    const uint8_t* map = PASS_MAP[which];
    uint8_t out[256];
    for (uint32_t pos = 0; pos < IMAGE_BYTES;) {
        size_t n = 0;
        while (n < sizeof(out) && pos < IMAGE_BYTES) {
            uint8_t a = pgm_read_byte(image + pos), b = pgm_read_byte(image + pos + 1);
            out[n++] = (map[a >> 4] << 6) | (map[a & 0x0F] << 4) | (map[b >> 4] << 2) | map[b & 0x0F];
            pos += 2;
        }
        sendBytes(out, n);
    }

    // The 72 gate lines of the controller's memory the panel doesn't have:
    // white (01 in both passes, so 0x55 is four white pixels).
    uint8_t white[LINE_PIXELS / 4];
    memset(white, 0x55, sizeof(white));
    for (int i = 0; i < RAM_LINES - LINES; i++) sendBytes(white, sizeof(white));

    commandWith(0x17, {0xA5});  // refresh
    return waitIdle(60000);
}

bool EpdTwe0368::show(const uint8_t* image) {
    return pass(0, image) && pass(1, image);
}

void EpdTwe0368::sleep() {
    command(0x02);  // power off
    delay(100);
    waitIdle(5000);
    commandWith(0x07, {0xA5});  // deep sleep
    delay(100);
}
