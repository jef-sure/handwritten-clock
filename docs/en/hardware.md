# Boards

The clock is built for three boards. None of their pins is in its code: each
board is described once, as data, by
[jef-sure/boards](https://github.com/jef-sure/esp32-component-boards), and
the clock asks that component for a display, a touch panel and a button and
gets those of the board it is built for.

## The three boards

| | CYD | Guition 7" | Guition 10.1" |
|---|---|---|---|
| Name in the catalog | `cyd_s028r` | `jc1060p470c` | `jc8012p4a1c` |
| Board | ESP32-2432S028R | JC1060P470C | JC8012P4A1C |
| Chip | ESP32 | ESP32-P4, revision 1.3 | ESP32-P4, revision 3.2 |
| Display | 2.8", 320x240, ILI9341 on SPI | 7", 1024x600, JD9165 on MIPI-DSI | 10.1", 800x1280, JD9365 on MIPI-DSI, shown 1280x800 |
| Touch panel | XPT2046, resistive | GT911 | GSL3680, with a firmware the build brings |
| Memory | 4 MB flash, no PSRAM | 16 MB flash, 32 MB PSRAM | 16 MB flash, 32 MB PSRAM |
| Wi-Fi and BLE | in the chip | in an ESP32-C6 beside it, over SDIO | in an ESP32-C6 beside it, over SDIO |
| The button | BOOT, GPIO 0 | BOOT, GPIO 35 | BOOT, GPIO 35 |
| The forecast | no | yes | yes, with the firmware of the touch panel |

The **CYD**, the Cheap Yellow Display, is the board of the clock of 2021: an
ESP32 with a 2.8" screen already soldered on, cheap and everywhere. Its touch
panel is not used: the forecast needs PSRAM for the frames of the time behind
the weather symbol, and without the forecast the clock has nothing to touch.

The two **Guition** boards have an ESP32-P4, which has no radio: Wi-Fi and
BLE are in an ESP32-C6 on the same board, which the P4 talks to over SDIO with
esp_hosted. Their displays are on MIPI-DSI and read the picture from PSRAM by
themselves; the panel of the 10.1-inch board is portrait, and the clock lays
it down as the 7-inch one lies. The BOOT button of both hides behind the back
cover, so the page of settings is also opened by a swipe from the top edge of
the screen, see [Setting it up](setup.md#the-page-of-settings).

The clock on the 7-inch board, on video: <https://youtu.be/Et6vjfDB8yU>.

## The chip revision

An ESP32-P4 below revision 3 and one of revision 3 or later take different
builds: a build for one does not start on the other. The file of the 7-inch
board is for revision 1.3, the one of the 10.1-inch board for revision 3.2,
as the boards at hand have. A board with a chip of another revision is named
with `--revision` when its file is made, see
[Building](building.md#the-files-of-the-boards).

## The touch panel of the 10.1-inch board

The GSL3680 keeps no firmware of its own: the program writes it into the
panel at every start. The firmware is an array in the package of the board,
and the array carries no licence to give it away, so it is not in this
repository. The one who builds makes the file `main/jc8012p4a1c_touch.fw`
from the header `esp_lcd_touch_gsl3680.h` of the board's package
(`JC8012P4A1C_I_W_Y.zip`) by the tool of DGX-DI:

    python managed_components/jef-sure__dgx-di/tools/gsl_firmware.py esp_lcd_touch_gsl3680.h main/jc8012p4a1c_touch.fw --range 1664x896

`--range 1664x896` is the range of the coordinates the panel reports with this
firmware. The build embeds the file when it is there. Without it the clock
still builds and runs on this board, with the touch off: the forecast cannot
be leafed through, and the page of settings is opened by the button alone.
The file is in `.gitignore`.

## The radio beside the ESP32-P4

The clock talks to the ESP32-C6 through esp_hosted, and both sides must run
the same major version of it: with the factory firmware of the C6, esp_hosted
2.3.2, the setup of the network over BLE did not start until I updated the C6
to 3.0.9. The clock takes esp_hosted 3.0.10, the version the radio of these
boards runs.

The clock can update the C6 itself. The partition table of the ESP32-P4,
`partitions-esp32p4.csv`, has one more partition than that of the ESP32,
`slave_fw`, 2 MB at 0x400000, for a firmware of the C6. At every start the
clock looks there: when the partition holds an image of a firmware and the C6
runs another version of esp_hosted than the clock, the image is sent to the
C6 over the same SDIO, in pieces of 1400 bytes, and the C6 is told to boot it.
The clock waits 2 seconds, for the C6 to boot the new firmware and prove it,
and restarts. When the versions are the same, nothing is sent.

The build does not fill that partition: the firmware of esp_hosted for the
ESP32-C6, `network_adapter.bin`, built from the example `slave` of esp_hosted
for the target `esp32c6`, is written into it by hand, for example with
esptool:

    esptool --chip esp32p4 -p /dev/ttyACM0 write-flash 0x400000 network_adapter.bin

The option "Push the firmware of the radio beside even when it runs the same
esp_hosted" (`CONFIG_CLOCK_CP_OTA_FORCE`) sends it once even then, to put a
firmware of the same version back; a mark in NVS keeps it from being sent at
every start.

## Another board

Another board is one of the
[catalog](https://github.com/jef-sure/esp32-component-boards/blob/main/README.md#the-boards) of
jef-sure/boards, or a board of the program described the same way in
`components/local-boards/` beside the clock, see
[the docs of the component](https://github.com/jef-sure/esp32-component-boards/blob/main/docs/en/modules.md).
Its files are made by `board_select.py`, see
[Building](building.md#the-files-of-the-boards).

What the clock needs of a board:

- a graphic display of 16 bits a pixel, any size: everything on the screen
  is counted from its size;
- Wi-Fi and BLE, in the chip or beside it through esp_hosted;
- a button, for the page of settings; without one the page is opened by a
  swipe, or not at all;
- for the forecast, a touch panel and PSRAM.

On the CYD some 70 KB of the RAM are free before a request of the weather,
and the handshake of TLS of the request takes some 50 KB of them, see
[How the code works](how-it-works.md#memory): a chip with less RAM than the
ESP32 needs PSRAM.
