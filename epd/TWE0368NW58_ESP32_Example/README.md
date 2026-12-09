# TWE0368NW58 example: a six-colour picture with an ESP32

A complete, tested example for Topwin's **TWE0368NW58-CNG-A0** (3.68",
528 × 792 pixels, E Ink Spectra 6: black, white, yellow, red, blue, green,
UltraChip **UC8279E** controller; also sold as TWE0368NW34-CNG-A0), driven
by an **ESP32** through a **DESPI-C02** adapter. It shows the picture below
and then switches the panel off. The picture stays without power.

<img src="preview.png" width="264" alt="The picture as the panel shows it">

It is based on Topwin's reference code (`TWE0368NW58-CNG-UC8279E 参考代码`)
plus two settings that code leaves out, without which only part of the panel
is drawn (see [What the reference code needs](#what-the-reference-code-needs)).

[中文说明在下面](#中文说明)

## Hardware

- TWE0368NW58-CNG-A0 panel (24-pin FPC)
- DESPI-C02 adapter board (24-pin FPC connector, booster circuit)
- ESP32 board, e.g. ESP32 DevKit (any ESP32 with 4 MB flash will do)
- 8 jumper wires

### Wiring

| DESPI-C02 | ESP32 DevKit | Notes |
|-----------|--------------|-------|
| 3.3V      | 3V3          | 2.8–3.6 V (datasheet) |
| GND       | GND          | |
| SDI       | GPIO 23      | SPI MOSI (VSPI); also read back for the temperature |
| SCK       | GPIO 18      | SPI clock (VSPI) |
| CS        | GPIO 5       | chip select |
| D/C       | GPIO 17      | low = command, high = data |
| RES       | GPIO 16      | reset, active low |
| BUSY      | GPIO 4       | **low** while the controller is busy |

Other pins work too: change them at the top of the `.ino`.

### Settings on the adapter

- **RESE switch: 0.47.** The panel's booster senses its current through the
  RESE resistor; Topwin's reference circuit uses 1.1 Ω. Of the DESPI-C02's
  two choices (0.47 Ω and 2.2 Ω), 0.47 lets the booster reach its voltages;
  with 2.2 colours can come out faint or the refresh can fail.
- **BS low** (4-wire SPI, the usual setting of the DESPI-C02).
- **FPC:** contacts facing the connector's contacts, fully inserted, latch
  closed. Don't plug or unplug it while the panel is powered (datasheet).

## Building

Arduino IDE (or arduino-cli) with the ESP32 core (Espressif, version 2 or 3):

1. Open `TWE0368NW58_ESP32_Example.ino` (this folder is the sketch folder).
2. Board: *ESP32 Dev Module* (or your board), default partition scheme.
3. Upload, and open the serial monitor at 115200 baud.

You should see:

```
TWE0368NW58 example
Panel temperature: 19 C
Drawing (two passes)...
Done after ... s
```

While drawing, the panel flashes a few times (two passes); that is normal
for colour e-paper. Press the ESP32's reset (EN) button to draw again.

PlatformIO works too: put the `.ino` (renamed to `main.cpp`, with
`#include <Arduino.h>` at the top) and the other files in `src/`.

## Showing your own picture

```
pip install pillow
python3 tools/convert_image.py my_photo.jpg
```

This writes `image_data.h` (and `preview.png`, the picture as the panel
will show it) into the sketch folder; upload again. The script:

- scales and crops to 528 × 792 (`--fit` keeps the whole picture with white
  borders instead; `--landscape` makes a 792 × 528 picture for a panel
  mounted on its side);
- stretches the contrast a little (`--no-enhance` switches that off): e-ink
  is darker and less saturated than a screen, and dark photos especially
  look much better with it;
- dithers (Floyd–Steinberg) to the panel's **real** six colours, measured
  from a photo of the panel (see below), not to pure RGB red/green/blue;
- writes the result in the panel's scan order and Topwin's colour codes.

### Picture format

`image_data.h` uses the same format as `DTM1` in Topwin's reference code:

- 209,088 bytes; 4 bits per pixel, two pixels per byte, first pixel in the
  high nibble;
- colour codes: black **0**, white **1**, yellow **2**, red **3**,
  blue **5**, green **6**;
- **scan order:** 528 lines of 792 pixels. Seen upright (portrait, FPC tail
  at the top), the panel's lines are its **columns**: line 0 is the
  right-hand column, and the 792 pixels of a line run from top to bottom.
  So a portrait picture is stored turned 90° anticlockwise, which is what
  the script does.

## How the panel is driven

All in `epd_twe0368nw58.cpp`, commented step by step:

1. **Reset** (RST high 20 ms, low 100 ms, high 100 ms) and wait for BUSY to
   go high.
2. **Set-up:** Topwin's `EPD_init()` ("scan 3") plus the resolution
   (0x61, see below).
3. **Temperature:** command 0x40 makes the panel measure; it answers with
   one byte (°C) on the data line, which is clocked in by hand. The
   datasheet says the serial interface is write-only, but this works on
   this panel. The temperature picks the waveform for each pass
   (0xE6: 2/7 up to 5 °C, 12/17 up to 10 °C, 22/27 up to 20 °C, 32/37 up to
   30 °C, 42/47 above). If nothing answers, 20 °C is assumed.
4. **Two passes.** Each pass sends the whole picture again at **2 bits per
   pixel** with its own colour map, then refreshes (0x17 0xA5, BUSY low
   for 10–20 s):

   | colour | code | pass 1 | pass 2 |
   |--------|------|--------|--------|
   | black  | 0 | 01 | 00 |
   | white  | 1 | 01 | 01 |
   | yellow | 2 | 10 | 01 |
   | red    | 3 | 11 | 11 |
   | blue   | 5 | 01 | 10 |
   | green  | 6 | 00 | 01 |

   Four pixels per byte, first pixel in the top two bits; each pass is
   104,544 bytes of picture plus 72 × 198 bytes of padding (below).
5. **Off:** power off (0x02), then deep sleep (0x07 0xA5, about 1 µA). The
   picture stays. Only a hardware reset wakes the controller again.

## What the reference code needs

Topwin's reference code, run unchanged on this panel, refreshes only part
of it. Two additions make it draw the whole panel:

1. **Send the resolution (0x61).** Without it only 528 of the 792 rows
   are refreshed (the bottom two thirds, seen upright); the top third keeps
   its old picture, whatever the window (0x83) says.
2. **Gate resolution 600, with 72 padding lines.** The controller's memory
   has 600 gate lines in two banks of 300. With a resolution of 528 lines
   it stores the second half of the picture from line 300 on: a blank strip
   of 36 lines in the middle, and the rest of the picture 36 lines off. With
   600 lines, and each pass padded after the picture with 72 lines of white
   (0x55 bytes), every line lands where it belongs:

   ```c
   EPD_W21_WriteCMD(0x61);   // resolution: 792 sources x 600 gate lines
   EPD_W21_WriteDATA(0x03);  // 792 = 0x0318
   EPD_W21_WriteDATA(0x18);
   EPD_W21_WriteDATA(0x02);  // 600 = 0x0258
   EPD_W21_WriteDATA(0x58);
   // window 0x83 unchanged: 00 00 03 17 00 00 02 0F 01
   // after the picture data of each pass: 72 x 198 bytes of 0x55, then 0x17 0xA5
   ```

Everything else (init values, colour maps, temperature table, the two
passes) is Topwin's, unchanged. Tested with scan 3 (`0x00: 0x2B 0x2A`);
Topwin's scans 1, 2 and 4 (0x27, 0x2F, 0x23) mirror the picture, and for
scans 1 and 4 their code uses the gate window 72..599, so the padding would
then go *before* the picture.

## The six colours

Measured from a daylight photo of this panel showing the six colours,
white-balanced on the panel's own white and scaled so that white shows as
a light grey (232), the way the eye takes it for paper:

| colour | sRGB      | datasheet limits (CIE L\*a\*b\*) |
|--------|-----------|----------------------------------|
| black  | `#312a46` | L\* ≤ 16 |
| white  | `#e8e8e8` | L\* ≥ 62 |
| yellow | `#ffec41` | L\* ≥ 56, b\* ≥ 55 |
| red    | `#c32420` | L\* ≥ 22, a\* ≥ 34 |
| blue   | `#145bc4` | L\* ≥ 22, b\* ≤ −29 |
| green  | `#486d59` | L\* ≥ 30, a\* ≤ −15 |

A phone camera adds some saturation, so these are good, not
colorimeter-exact; they are what `tools/convert_image.py` dithers to.

## Good to know (datasheet)

- **Update at least once a day** ("Suggest updated once a day") for the
  pixels' long-term quality: a frame showing the same picture should redraw
  it daily.
- **Indoors:** 0–50 °C, at most 2000 lux, no direct sunlight.
- **Don't send anything while BUSY is low** (refresh, temperature).
- A full refresh takes some 20–40 s (two passes) and up to ~200 mA peak;
  in deep sleep the panel draws about 1 µA.

## Files

| file | what |
|------|------|
| `TWE0368NW58_ESP32_Example.ino` | the sketch: wake, draw, sleep |
| `epd_twe0368nw58.h/.cpp` | the panel driver, commented |
| `image_data.h` | the picture (generated) |
| `preview.png` | the picture as the panel shows it |
| `tools/convert_image.py` | your own picture → `image_data.h` |

Tested on a TWE0368NW58-CNG-A0 with an ESP32 DevKit and a DESPI-C02
(RESE 0.47), panel temperature 19–20 °C. Photo and testing: Rik Snel.

---

## 中文说明

本示例用 **ESP32** 通过 **DESPI-C02** 转接板驱动 **TWE0368NW58-CNG-A0**
（3.68 寸，528 × 792，六色 E Ink Spectra 6，UC8279E），显示上面的图片后关闭屏幕电源，
断电后图片保持。已在实物上测试通过。

**接线：** 见上面的表格（SDI→GPIO23，SCK→GPIO18，CS→GPIO5，D/C→GPIO17，
RES→GPIO16，BUSY→GPIO4，BUSY 低电平表示忙）。DESPI-C02 的 **RESE 开关拨到 0.47**，
BS 为低（4 线 SPI）。

**编译：** Arduino IDE + ESP32 核心，打开 `.ino`，开发板选 *ESP32 Dev Module*，上传，
串口 115200。刷新时屏幕会闪几次（两次刷新），约 20–40 秒，属正常现象。

**显示自己的图片：** `python3 tools/convert_image.py 图片.jpg`，生成 `image_data.h`
（格式与参考代码中的 DTM1 相同：4 位色码，黑 0、白 1、黄 2、红 3、蓝 5、绿 6，
每字节两个像素，按屏幕扫描顺序 528 行 × 792 像素），按屏幕实测颜色做误差扩散抖动。

**与参考代码的区别（重要）：** 参考代码原样运行时只刷新 792 行中的 528 行。需要：

1. 发送分辨率命令 **0x61：03 18 02 58**（792 源 × 600 栅）；
2. 控制器 RAM 为 600 行（两段，每段 300 行），所以每次传输 528 行图像数据之后，
   **再补 72 行白色数据**（72 × 198 字节 0x55），然后再执行 0x17 0xA5 刷新。

0x83 窗口及其他初始化参数、两次刷新的颜色映射、温度表均与参考代码相同（scan 3）。
另外：虽然规格书写串行模式只允许写操作，但参考代码中的温度读取（EPD_read）
在这款屏上可以正常工作（室温读数 19–20°C）。

## License

**Do whatever you like with it.** Everything in this folder (code, picture,
documentation) is dual-licensed: use it under **either** licence, your choice
(SPDX: `MIT OR CC0-1.0`).

- **CC0 1.0**: dedicated to the public domain as far as the law allows; no
  conditions at all, no credit needed.
  <https://creativecommons.org/publicdomain/zero/1.0/legalcode>
- **MIT**, for those who prefer a classic software licence:

  > Copyright (c) 2026 Rik Snel
  >
  > Permission is hereby granted, free of charge, to any person obtaining a copy
  > of this software and associated documentation files (the "Software"), to deal
  > in the Software without restriction, including without limitation the rights
  > to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  > copies of the Software, and to permit persons to whom the Software is
  > furnished to do so, subject to the following conditions:
  >
  > The above copyright notice and this permission notice shall be included in all
  > copies or substantial portions of the Software.
  >
  > THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  > IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  > FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  > AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  > LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  > OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  > SOFTWARE.

The init values and colour maps come from Topwin's reference code for this
panel.

授权：随便用。本目录内容（代码、图片、文档）可任选 **CC0 1.0**（放弃所有权利，无需署名）
或 **MIT** 许可证使用。
