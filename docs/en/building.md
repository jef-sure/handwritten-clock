# Building

## What is needed

- ESP-IDF 5.5 or newer, the version jef-sure/boards takes. I built under 6.1.
- A C compiler, `pkg-config` and the development files of FreeType
  (`libfreetype-dev` on Debian and Ubuntu): the weather icons are made from
  their font during the build by the `font2c` utility of dgx, which is built
  on the spot.
- For the 10.1-inch board, the firmware of its touch panel, see
  [Boards](hardware.md#the-touch-panel-of-the-101-inch-board).

The components are downloaded by the component manager:

| Component | Version | What for |
|---|---|---|
| [jef-sure/boards](https://github.com/jef-sure/esp32-component-boards) | 0.1.4 or newer within 0.1 | The display, the touch panel and the button of the board chosen, and the drivers they need |
| [jef-sure/dgx](https://github.com/jef-sure/esp32-component-dgx) | the latest that boards takes: 0.11 | Everything on the screen: the handwritten font, the pen, morphing, virtual screens |
| [jef-sure/dgx-di](https://github.com/jef-sure/esp32-component-dgx-di) | 0.1.6 or newer within 0.1 | The gestures on the touch panel |
| [jef-sure/mjson](https://components.espressif.com/components/jef-sure/mjson/) | 0.0.2 | JSON of the answers of the services |
| espressif/network_provisioning | 1.x | The setup of Wi-Fi over BLE |
| espressif/mdns | 1.4 or newer | The name `<host name>.local` |
| espressif/esp_wifi_remote, espressif/esp_hosted | the latest; 3.0.10 | Wi-Fi and BLE of the ESP32-C6 beside an ESP32-P4; only for the ESP32-P4 |

dgx is taken at its latest version that jef-sure/boards takes: the clock
follows it. The QR codes are
made by the [QR Code generator](https://github.com/nayuki/QR-Code-generator)
of Project Nayuki, whose two C files are in `components/qrcodegen` as they
are.

## A board, a preset

Each board is built by its preset of `CMakePresets.json`, in a directory of
its own, `build/<board>`, with its file of settings, `sdkconfig.defaults.<board>`:
no `set-target`, no `menuconfig`, and nothing rebuilds when you go from one
board to another. The names are those of the catalog of jef-sure/boards:
`cyd_s028r` for the CYD, `jc1060p470c` for the 7-inch, `jc8012p4a1c` for the
10.1-inch.

ESP-IDF 6 reads the presets: `idf.py build` builds the current board, the
10.1-inch, and `--preset` names another:

    idf.py build
    idf.py --preset cyd_s028r build
    idf.py --preset cyd_s028r -p /dev/ttyUSB0 flash monitor

ESP-IDF 5 does not read the presets; there the board is named on the command
line:

    idf.py -B build/cyd_s028r -D SDKCONFIG=sdkconfig.cyd_s028r -D BOARD=cyd_s028r build

The configuration of a board lies beside its defaults, `sdkconfig.<board>`,
and is made from them at its first build; `build/` holds only what a build
makes again. What the configuration editor of VS Code or menuconfig changes
there is for that board alone until its next configuration: then
jef-sure/boards puts it into `sdkconfig.defaults`, which every board reads,
and keeps a snapshot of the configuration in `.boards/`. An option of the
board itself is named and not kept. Neither `sdkconfig.<board>` nor `.boards/`
is tracked.

The versions of the components the build has chosen are kept per board, in
`dependencies.lock.<board>`, and are not tracked either, as `dependencies.lock`
is not.

## The files of the boards

`sdkconfig.defaults.<board>` and the presets are made by jef-sure/boards from
its data, and made again the same way after it is updated:

    python3 managed_components/jef-sure__boards/tools/board_select.py cyd_s028r jc1060p470c jc8012p4a1c .
    python3 managed_components/jef-sure__boards/tools/board_select.py --again .

`board_select.py --current <board> .` makes another board the current one, the
one `idf.py build` builds. The file of a board with an ESP32-P4 is made for the
revision of the chip the board was measured on: 1.3 for the 7-inch, 3.2 for
the 10.1-inch. A board with a chip of another revision is named with
`--revision`, for example

    python3 managed_components/jef-sure__boards/tools/board_select.py jc8012p4a1c --revision 1.3 .

The ways of the script are told in
[the docs of jef-sure/boards](https://github.com/jef-sure/esp32-component-boards/blob/main/docs/en/choosing-a-board.md).

## What settings are read

The settings of the configuration come from these files, each later one over
the earlier ones:

| File | What it holds |
|---|---|
| `sdkconfig.defaults.<board>` | The chip, the board, its flash and PSRAM; made by `board_select.py` |
| `sdkconfig.defaults` | What every board has: the partition table, the virtual screens and the morphing of dgx, BLE with NimBLE and security 1 of the setup |
| `sdkconfig.defaults.esp32p4` | Read by ESP-IDF for the ESP32-P4 by itself: the partition table with the firmware of the radio, BLE through esp_hosted |
| `sdkconfig.defaults.idf5` | Only under ESP-IDF 5: FreeRTOS and the ring buffer in flash, so that the code of Wi-Fi and BLE fits in the RAM of the ESP32 beside them |

A `-D SDKCONFIG_DEFAULTS=...` on the command line wins over all of them.

## The options of the clock

`idf.py menuconfig`, menu "Handwritten clock":

| Option | Default | What it does |
|---|---|---|
| `CONFIG_CLOCK_FORECAST` | on where it can be | The forecast for a day, leafed through by swipes on the weather symbol. Needs a touch panel and PSRAM: on the CYD it cannot be turned on. With it the touch panel also opens and closes the page of settings |
| `CONFIG_CLOCK_CP_OTA_FORCE` | off | Only for the ESP32-P4: send the firmware of the radio beside to it once even when it runs the same esp_hosted, see [Boards](hardware.md#the-radio-beside-the-esp32-p4) |

Two more are constants in the code:

- `WEATHER_DEMO` in `main/weather.c`: 1 asks nothing from the network and
  shows every condition of the table in turn, by day and by night, with a
  temperature from frost to heat and back, every 4 seconds. To see how a
  symbol becomes another, how the colors go and how the pen writes the
  numbers;
- `blur_passes` in `main/weather_face.c`: how many times a frame of the
  weather symbol is blurred, 1 by default; 0 leaves the steps of the dots of
  the font, more takes a copy of the frame in memory.

## What is made during the build

| What | From | By |
|---|---|---|
| The font of the weather icons, 24 pixels high | `misc/weathericons-regular-webfont.ttf` and the symbols of the table of `main/weather.c` | `font2c` of dgx, built on the spot |
| The digits and the colon of the time behind the weather symbol, with the forecast | the CasusDotView font of dgx | dgx |
| The table of time zones, `tzones_data.inc` | the tz database of the machine that builds | `misc/generate_tzones.py` |
| The page of settings cut into pieces, `webserver_template.h` | `misc/index.html` | `misc/split_to_template.py` |
| The firmware of the touch panel of the 10.1-inch board, embedded | `main/jc8012p4a1c_touch.fw`, when it is there | ESP-IDF |

The icons are made only for the symbols the table of conditions names:
`main/CMakeLists.txt` reads `main/weather.c`, takes every code point of the
font written there and gives the list to dgx. A symbol added to the table
is in the font at the next build, with nothing else to change.

The time zones come from `/usr/share/zoneinfo` or, when there is no such
directory, from the Python package `tzdata`. For every zone the script takes
its rule, as POSIX writes it, from the last line of the file of the zone:
`CET-1CEST,M3.5.0,M10.5.0/3` for Berlin. From `zone.tab` it takes the
country of the zone and the coordinates of its principal place, which the
clock needs to find a zone by a place. In October 2026 that was 598 zones. The
database itself is not on the microcontroller, only this table; the C library
counts summer time from the rule.

How the page is cut is told in
[How the code works](how-it-works.md#the-page-of-settings).

## Flashing

    idf.py --preset cyd_s028r -p /dev/ttyUSB0 flash monitor

Flashing does not touch NVS: the network and the settings stay. To start as
a new clock, either "Clear all settings" on the page, or `idf.py erase-flash`
before flashing, which also forgets what the clock has measured on its board.

The partition tables:

| Partition | ESP32 (`partitions.csv`) | ESP32-P4 (`partitions-esp32p4.csv`) |
|---|---|---|
| `nvs` | 24 KB | 24 KB |
| `phy_init` | 4 KB | 4 KB |
| `factory`, the clock | 4032 KB | 4032 KB |
| `slave_fw`, the firmware of the ESP32-C6 | | 2 MB at 0x400000 |

One application and no OTA: the clock is updated over the cable.

At the first start on a board with a MIPI-DSI display dgx measures the board,
in 0.07 s and with nothing on the screen, and the clock keeps the numbers in
NVS; see [How the code works](how-it-works.md#the-display).
