# SpotPear ESP32-S3 1.54" MUMA

**Experimental.** The build `usp_mini_muma154` compiles. It has never run on
a real board, and there is no file to download. Do not install it before the
list at the end of this page is done.

## The device

| Part | Value |
| --- | --- |
| Chip | ESP32-S3R8, 16 MB flash, 8 MB external memory (PSRAM) |
| Screen | 1.54", 240 x 240 points, ST7789 over SPI |
| Touch and battery | optional, not used yet |
| Power | USB-C or the battery |

The pins are in `src/board_muma154.h`. They come from the
[maker's page](https://spotpear.com/wiki/ESP32-S3-AI-1.54-inch-LCD-Display-TouchScreen-N16R8-muma-DeepSeek.html)
and from the open firmware
[xiaozhi-esp32](https://github.com/78/xiaozhi-esp32), which agree.

The screens are the same as on the SmallTV Ultra. On the battery the board
stays on only while pin 3 is high: the firmware sets it at the start.

## Build and test

    pio run -e usp_mini_muma154
    python3 tests/test_board_profiles.py

The screens are checked by `tests/test_screens.py`, as for the Ultra.

## Open until a board is here

- A copy of the factory memory, taken over USB before the first Wi-Fi
  connection, and the way back to it.
- The first start, the partition table, the colours and the direction of the
  picture.
- That the board stays on when it runs on the battery.
- 24 hours of work without a restart, also through an alert.

Until then the web page of this build refuses every firmware file, and there
is no update list for it.
