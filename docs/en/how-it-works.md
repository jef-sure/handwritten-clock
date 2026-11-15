# How the code works

Everything noticeable on the screen is done by
[dgx](https://github.com/jef-sure/esp32-component-dgx): the handwritten
font, writing at the pace of a pen, morphing of the digits and of the dots,
virtual screens of 8 bits with a table of colors. The clock itself is some
4700 lines of C in `main/`: it lays out the screen, says what to draw when,
and talks to the network.

## The files

| File | What it does |
|---|---|
| `main.c` | The start: the three kinds of boot, the places on the screen, the button |
| `display.c` | The display of the board, and the task that alone draws on it |
| `clock_face.c` | The time: digits that flow, the small seconds, the color of the day and of the night |
| `weather_face.c` | The weather symbol of dots, the temperature, the forecast leafed through |
| `city_face.c` | The name of the place, written by a pen |
| `status_face.c` | The signs of the stages of the start |
| `setup_screen.c` | The screen of a setup: a title, a QR code, a line of state |
| `touch.c` | The gestures on the touch panel, with the forecast only |
| `net.c` | Wi-Fi, the setup of Wi-Fi over BLE, the time from NTP, the name in the network |
| `webserver.c` | The page of settings |
| `settings.c` | The settings in NVS, and the kind of the next boot |
| `location.c` | The place: coordinates, the geocoder, ipinfo.io |
| `weather.c` | The weather and the forecast from OpenWeatherMap, the table of conditions, the color of a temperature |
| `tzones.c` | The table of time zones and the search of a zone by a place |
| `http_get.c` | A GET over HTTPS into a buffer |
| `misc/index.html` | The page of settings as it is served |
| `misc/split_to_template.py` | Cuts the page into pieces during the build |
| `misc/generate_tzones.py` | Makes the table of time zones during the build |

## The start

`app_main` in `main.c`:

1. The display of the board, from jef-sure/boards, painted black.
2. NVS, the settings, and, on a display on MIPI-DSI, the numbers of the bus
   measured on this board.
3. The time zone kept, UTC without one, and the time the firmware was built.
4. Wi-Fi without a connection. On an ESP32-P4 the radio beside, the
   ESP32-C6, is waited for first, see
   [Boards](hardware.md#the-radio-beside-the-esp32-p4). A radio that does not
   answer is no reason to stop: the clock then goes from the time it has, with
   no setup and no weather.
5. The kind of this boot. The page of settings and the setup of Wi-Fi end
   with a restart, see [Setting it up](setup.md#three-kinds-of-boot); the
   clock goes on.
6. Wi-Fi connects. From here on the display has a task of its own, and
   nobody else sends anything to it.
7. The faces, each with its task: the name of the place, written at once
   with the name kept; the time; the signs of the start; the weather, and the
   task that asks for it; the touch panel, with the forecast.
8. The task of the button.

The faces know nothing of each other. `main.c` joins them by two callbacks:
the weather that has come goes to the weather face, its place name to the
name, its sunrise and sunset to the time; and the time tells the others how
much of the night it is.

## The tasks

| Task | Priority | Stack | What it does |
|---|---|---|---|
| display | idle + 3 | 4 KB | The only one that draws on the display |
| clock_face | idle + 2 | 4 KB | The time |
| weather_face | idle + 2 | 4 KB | The symbol and the temperature |
| city_face | idle + 2 | 4 KB | The name of the place |
| status_face | idle + 2 | 4 KB | The signs of the start; ends when the last one has gone |
| touch | idle + 2 | 4 KB | Reads the touch panel every 10 ms; with the forecast only |
| weather | idle + 1 | 8 KB | Asks for the place and the weather; TLS runs on its stack |
| button | idle + 1 | 2 KB | Looks at the button every 50 ms |

The display task stands above those who ask it, so what is asked for goes to
the display at once.

## The display

### One task owns it

Exactly one task works with the display, so neither a mutex nor a semaphore
stands at the bus. The others draw into virtual screens of their own and tell
it by a message what to show. Nothing is locked at a virtual screen either: it
has one owner at a time. The task that draws into it has it; a message to show
it hands it to the display task, and that one hands it back when the screen
is on the display. The sender goes on with whatever else it has to do and
waits only when it comes back to a screen that has not come back yet.

The word that a screen is back is a binary semaphore of FreeRTOS, one a
screen, called a "hold" in the code. It is used as a word, not as a lock:

- the task that draws takes it before drawing: the screen is with it;
- sending a message, it does not give it: the screen goes with the message;
- the display task never takes it and never waits for it: it gives it when
  the screen is on the display;
- `display_give()` is for the one who took the screen and has nothing to show.

A mutex stood here before. It was taken by both sides, and the display task
waited for it, but it guarded no data the two shared: it stood for the same
handing over, which is now what the code says.

### Bands of 8 bits

Every face draws into a virtual screen of 8 bits a pixel, a band, where a
byte is an amount of ink: 0 is the paper, 255 the full ink. The pen of dgx
has a soft edge, and a pixel on the edge of a line gets the share of the ink
the pen covers of it; the circles the clock draws without the pen, the dots
of the colon, the ring of "℃" and the dot of the sign of Wi-Fi, have the
same edge. The band goes to the display through a table of 256
colors, from the paper to the ink. So a change of color, the night coming or
another temperature, is another table, not another drawing.

| Call | What goes to the display |
|---|---|
| `display_show()` | The whole band: its table of colors has changed |
| `display_show_changed()` | Only the part of the band drawn into since it was shown last; nothing drawn, nothing asked |
| `display_show_glow()` | A frame of dots of the glow renderer of dgx, as far as `t` on its way |

A band knows where it has been drawn into: a batch of dgx is opened on it
once, after it is made, and never closed. A pen that writes a letter changes
a few pixels a frame, and only they go to the display.

### Batches and frames

The display task takes what waits in its queue as one batch: the time, the
weather and the name that came together are one picture. Behind SPI a batch
means nothing; a display on MIPI-DSI shows a batch whole, so nothing half
drawn is seen.

Behind SPI nobody draws faster than the display takes pictures: a band takes
its time to get there. A display on MIPI-DSI takes a picture at once and, of
what comes in the time of one of its frames, shows the last. There the one
who draws keeps the pace itself, as a player of a video does:
`display_pace()` sleeps until a frame of the display has passed since the
picture before was started. Behind SPI it returns at once.

At the first start on a display on MIPI-DSI, dgx measures the board: when a
piece of a picture goes by the hardware of the chip and when by the
processor, and how much room the bus leaves before the scan of the display.
That takes 0.07 s, in memory of its own, with nothing on the screen. The
numbers are kept in NVS, where any program of dgx on this board keeps them,
and the next start takes them from there. Numbers of another panel or another
color depth are not taken, and the board is measured anew. How the bus works
is told in
[A MIPI-DSI display in DGX](https://github.com/jef-sure/esp32-component-dgx/blob/main/docs/dsi-display-en.md).

## The faces

### The time

Hours and minutes are one band, the seconds another. A band is cut into
places, one for each digit. When a digit changes, its place gets a morph of
dgx from the old digit to the new one, made from the strokes of both paired
by the shortest way, and the task draws its frames for half a second. How
far a digit is on its way is read from the clock when the band is back with
the task: the wait for the band is no part of the way. A frame clears and
draws only the places of the digits that move; a digit on its way to another
never leaves its place, which was measured for all pairs of digits of the
font, in both sizes of the clock. The frames go by the monotonic timer of
the chip, not by the system clock, which the network may set at any moment.

The bands share one table of colors. It changes only when both bands are
back from the display task, and right after that both are shown whole: else
the digits that stand still would stay in the old colors.

`clock_face_config_t` has three ways for the seconds: none, small above the
minutes, or as large as hours and minutes after a colon of their own. The
clock uses the small ones.

### The weather

The temperature is a band, written and erased by the pen. The symbol is a
morph of dgx made of dots: each symbol is the bit matrix of its glyph in the
font of the icons, a dot a pixel. Every dot of the new symbol flies in from
the nearest free dot of the old one. A dot of the old one that found no pair
does not fade where it is: it flies into the nearest dot that stays, not
further than 8 dots, and goes out there, so a cloud that becomes smaller is
drawn in, not melted. The dots are drawn by the glow renderer of dgx as discs
with a glow around them, and every frame is blurred once on its way to the
screen, so the steps of the one-bit picture of the font are not seen.

The weather face has a queue of one, and a new weather overwrites the one
that waits: only the last one asked for matters. Taking it, the task:

1. shows what is written in the brightness of the hour, if that has changed;
2. lets the symbol flow into the next one for a second, and the color of the
   symbol and of the number go to the color of the new temperature with it;
3. takes away with the pen the symbols of the number that change, and writes
   the new ones.

With the forecast the frame of dots is the whole place of the symbol, and the
time of a moment, "HH:MM", stands in it at the left. Its digits are dots too,
as large as the dots of the symbol, but their morph is of another kind than
that of the symbol and than that of the digits of the clock. The digits are
taken from the dot font CasusDotView of dgx, and a dot of a digit looks for no
pair nearby: it flies by its number in the font, dot i of one digit to dot i
of the next. CasusDotView lists the dots of a digit along its strokes, so a
stroke flows into a stroke. The dots one digit has more than the other come
out of its last dot or go into it. The time flows into the next one together
with the symbol, in the same second.

The symbol and the time go to the screen as one picture. A frame of the glow
renderer has one byte a pixel, a brightness, and the color is taken from a
table of 256 colors. So the byte is cut in two: 0 to 127 is the time, from
black to the color of the clock, 128 to 255 the symbol, from black to the
color of the temperature. A frame is made so:

1. The time is drawn by a glow renderer of its own, as the same discs as the
   symbol. It sends nothing to the screen: it gives its finished frame to a
   filter function, `time_keep()`, and that one only copies it into memory.
2. The renderer of the symbol draws the symbol and gives its frame to a
   filter as well, `time_under_symbol()`. That one blurs the frame and leaves
   in every pixel one of the two: the symbol, if it is brighter there than the
   time, else the time. This frame goes to the screen.

The time is dimmed to 45 % of its brightness: it can be read, but the symbol
matters more.

### The name of the place

The task sleeps until it is told of another name or another hour. A name
asked for while another one is being written is written after it. The name
is first turned into letters of the font, then written by the pen into an
empty band, and the band goes to the display as the pen goes.

### The signs of the start

Each sign has its place in a band and its phase: the pen writes, the letter
stands, the pen takes it away, the place is empty, and again. The sign of
Wi-Fi is a dot and up to three arcs of dgx. When the last sign has gone, the
task waits until the display task has given the band back, frees it, and
ends: its stack and its band go back to the heap.

### The screen of a setup

A setup draws straight on the display: it is a boot of its own, and the
display task does not exist then. The lines of text are written by the soft
pen into a strip of 8 bits and copied to the display through a table from the
white of the paper to black; without the memory for a strip, by a hard pen
straight on the display. The QR code is made by qrcodegen, with the lowest
correction, version 10 at most, and has a quiet zone of two modules at every
side. The whole screen is one batch: the modules of a code are hundreds of
rectangles, and a batch of its own for each would take a frame each.

## The touch panel

The touch panel is started by jef-sure/boards from the data of the board, and
the gestures are counted by
[jef-sure/dgx-di](https://github.com/jef-sure/esp32-component-dgx-di), in
millimetres of the screen, by its size from the same data. The task `touch`
reads the panel every 10 ms and gives dgx-di the point of the first finger;
dgx-di tells a gesture once, when it has happened. A swipe from an edge is a
finger that went down no farther than 9 mm from the edge and went 15 mm away
from it; a plain swipe is 15 mm along one axis.

On the clock a swipe from the top edge comes before the other gestures: it
writes into NVS that the page of settings is asked for and restarts the
clock, as the BOOT button does. The other gestures count only when the finger
went down on the place of the weather symbol: a swipe to the left or to the
right is a step of the forecast, a double tap the weather of now at once.

On the page of settings the task is started once the address of the page is
on the screen, and looks only for a swipe from the bottom edge. It raises a
flag, and the loop of the page in `main.c`, which looks at the button every
50 ms as well, sees it and closes the page.

## The page of settings

The page is an ordinary HTML file, `misc/index.html`: it can be opened from
the disk and edited in any editor. The values in it are marked by places
such as `%HOST_NAME%` and `%TIMEZONE_OPTIONS%`.

During the build `misc/split_to_template.py` takes the comments and the
spaces between the tags away, and cuts the file at those places. The pieces
become a header, `webserver_template.h`, with an array of pairs: a piece of
HTML up to the next place, and the function that sends the value of that
place. The name of the function is made from the name of the place:
`%HOST_NAME%` is `http_data_host_name()`. The functions are in
`main/webserver.c`, and the compiler checks that they match: a place added to
the HTML without a function, or a function without a place, is an error of
the build, not an empty field that somebody notices half a year later. The
page has eight places and nine pieces, 4 KB of HTML.

A request of the page walks the array: a piece, a function, the next piece.
Everything goes in chunks straight from flash; the page is never put together
in memory. A function sends its value with `&`, `<`, `>` and the quotes as
entities, so that a key or a name with one of them does not break the page.
The only function with a buffer is the list of time zones, some 600 options:
they are gathered a kilobyte at a time and sent so, not one by one.

The form comes back as a POST of 2 KB at most and is read in place: `%XX` and
`+` are decoded where they stand. The fields go into the structure of the
settings, and the whole structure is compared with the one kept: when nothing
has changed, nothing is written. After that the browser is sent to a page of
the result, so reloading it does not send the form again.

### Adding a field

1. A field at the end of `settings_t` in `main/settings.h`, and the version
   of the record, `SETTINGS_SCHEMA_VERSION` in `main/settings.c`, one more.
   `settings_init()` gets a branch for the version before, which reads its
   record as the beginning of the new one: its size is `offsetof()` of the
   new field, as `SETTINGS_SIZE_4` is for version 4.
2. An input in `misc/index.html`, its value as `%NEW_FIELD%`.
3. `http_data_new_field()` in `main/webserver.c`, which sends the value, with
   `send_escaped_chunk()` for text.
4. Its name in `update_settings_from_form()`.

## What is kept in NVS

| Namespace | Key | What | Forgotten by |
|---|---|---|---|
| `appcfg` | `settings` | The settings and what is found out, one record with the version of its structure | "Clear all settings" |
| `appcfg` | `boot` | The kind of the next boot, when a setup is asked for | The next boot |
| `net` | `wifi_kept` | The network put aside during a setup of Wi-Fi | The end of the setup, or the next start |
| `dgx` | `dsi_tuning` | The numbers of the DSI bus measured on the board | `idf.py erase-flash` |

The Wi-Fi network itself is kept by the Wi-Fi of ESP-IDF, not by the clock;
"Clear WiFi data" and "Clear all settings" empty it.

The record of the settings is the structure and the number of its version, 5
now. Records of versions 3 and 4 are read as the beginning of it, and the
fields after them get their defaults, so a new firmware keeps the settings.
A record of an unknown version is not read at all: the clock starts clean.

## Memory

The memory of the ESP32 of the CYD, as measured in October 2026:

| What | How much |
|---|---|
| The band of hours and minutes | 32 KB |
| The band of the temperature | 16 KB |
| The band of the name | 15 KB |
| The bands of the seconds and of the signs of the start | under 2 KB |
| The glow of the weather symbol: two maps of a byte a pixel, 80x74 | 12 KB |
| The stacks of the tasks | 30 KB |
| A handshake of TLS, for a second every 5 minutes | 48–53 KB |

Wi-Fi and the system take the rest; some 70 KB are free before a request of
the weather. When the signs of the start have gone, they give back another
7.5 KB: their band, the stack of their task and what it used.

The same thrift is behind three decisions told on the other pages: the stack
of BLE lives only in the boot of the setup of Wi-Fi, the page of settings is
a boot of its own, and the weather and the forecast are never asked for at
the same time. Under ESP-IDF 5.5 the weather once stopped coming: the
handshake was a kilobyte short, the signs of the start added the day before had
taken it. dgx 0.4.9 made the glow two bytes a pixel instead of four and the
blur of one pass free of a copy of the frame; the memory free before a
request went from 52 KB to 71.

The ESP32-P4 of the Guition boards has 32 MB of PSRAM beside its RAM, and
memory is not a question there.
