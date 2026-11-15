# What is on the screen

The screen has three rows: the time at the top, the weather under it, the name
of the place at the bottom. The row above the time, beside the seconds, holds
the signs of the stages of the start after it is turned on. Everything
on it is written by a pen, flows from one shape into another or both: nothing
is switched from one picture to the next.

[![Video: the clock starts](../../video-start.jpg)](https://youtu.be/5kWO57Guf_s)

## The places

The places are those of the clock of 2021 on its screen of 320x240: the time
120 pixels high, the row of the weather 74, the name the 46 that are left. The
row of the weather has the symbol at the left, from x 20 and 80 pixels wide,
and the temperature at the right edge. Another screen has the same shares of
its size: on the 7-inch board, 1024x600, the time is 300 pixels high, on the
10.1-inch one, 1280x800, 400. With the forecast (see [below](#the-forecast))
the place of the symbol starts at the left edge and is 110/320 of the width:
the time the weather is for stands there beside the symbol.

![The clock on the 7-inch board: the time, the weather with its time at the left of the symbol, the name of the place](../../clock-7inch.jpg "The clock on the 7-inch board")

The sizes of the digits and of the letters, and the thickness of the pen, are
computed from the place at the start; nothing on the screen has a size in
pixels written in the code.

## The time

Hours and minutes fill their row: it is cut into places, one for each digit,
and a narrow one for the colon. The widest digit of the font has to fit its
place across and the tallest one the row down, so a digit has two scales, one
across and one down: the proportions of the font are not kept. Only the
control points of the curves are stretched; the pen stays round, so a
stretched digit has its upright and its level strokes of one thickness. The
pen is 9 cells of the font thick, times the mean of the two scales: on the
CYD 6 pixels. A digit stands in the middle of its place, so the time does not
move along the row when a one comes after a zero.

An hour before ten has no digit in front of it: 9:41, and 0:05 after
midnight, not 00:05.

The seconds are small, a sixth of the size, in a row of their own above the
right end of the minutes: they are there for one who looks for them, while
large digits that change every second would draw the eye all the time.

At the start the time is written by a pen, digit after digit, in about a
second. From then on a digit is never written again: it **flows** into the
next one. A digit of hours and minutes goes to the next one in half a second,
a digit of the seconds in 0.3 s; the way starts so much before the second and
ends with it, so the new digit is complete when its second comes. When the
network sets the clock, the change is shown at once, with a way as long as
any other; the small seconds do not hurry after it and wait for their next
second. How a pen writes at its own pace, and how the strokes of one digit
are paired with the strokes of another, is told in
[Handwritten text in DGX](https://github.com/jef-sure/esp32-component-dgx/blob/main/docs/handwriting-en.md).

## The weather

The symbol of the weather is made of dots. The symbols are those of the
[Weather Icons](https://github.com/erikflowers/weather-icons) font by Erik
Flowers, 24 pixels high, and every pixel of a symbol is a dot: as large as
the place lets, with a soft glow around it. When the weather changes, the
dots of one symbol **flow** into the other in a second. A dot the new symbol
has no use for does not fade where it is: it flies into the nearest dot that
stays, not further than 8 dots, and goes out there. A cloud that becomes
smaller is thus drawn in, not melted. How dots are paired and fly is told in
[Morphing dotted structures](https://github.com/jef-sure/esp32-component-dgx/blob/main/docs/morphing-en.md).

[![Video: weather symbols made of dots flow one into another](../../video-dots.jpg)](https://youtu.be/bh8ax5zkCpk)

The temperature is written in the same handwritten digits as the time, with
one scale for both axes. It changes seldom, so it does not flow: the pen
first takes away the symbols that change, along the same way it wrote them
and twice as fast, then writes the new ones. Every symbol of the number has
a place of its own that it never leaves: the units, the tens, the minus. The
minus is the minus sign of the font, as high as the middle of a digit, not
its hyphen, which stands too low in front of digits. "℃" is not in the font:
it is put together as one symbol as large as a digit, a small ring in its
upper left corner and a narrow "C" of the font lower and to the right.

The color of the symbol and of the number is the color of the temperature:
23 °C is taken as the comfortable level, below it the color goes to blue,
above it to red. Then the color is made as bright as any other: the
strongest of its three parts is always 224 of 255, so a blue number in frost
is as easy to read as a red one in heat. When another temperature comes, the
symbol and the number go from the old color to the new one in the same
second in which the symbol flows into the next one.

Without a key of OpenWeatherMap, or without a place, no weather comes, and
the row stays empty: the clock shows the time alone.

## The name of the place

The name is written by a pen, letter after letter, joined up, as a hand
writes it. It is as large as its row lets. A name too long for the width is
not made smaller but narrower: the letters keep their height and are
squeezed across, with a thinner pen. A short name is not stretched to the
width.

The font has the Latin letters, the German "ä", "ö", "ü", "ß" and the
Russian alphabet. A letter of another language with a mark over it or
through it is written as the letter without the mark: "Kraków" as "Krakow",
"Łódź" as "Lodz"; "æ", "œ" and "þ" as two letters each. The table of
`main/city_face.c` covers U+00C0 to U+017F, Latin-1 Supplement and Latin
Extended-A. A letter that is neither in the font nor in the table is left
out: a name in CJK characters or in Arabic script is written in part or not
at all.

The name is the one given on the page of settings; without it, the name the
service has found for the place. The name kept from the last time is written
at once at the start, before the network says anything.

## The signs of the start

After it is turned on, the clock goes through three stages of the start: it
connects to the network, gets the time from it and the first weather. While a
stage is not passed, its sign stands in the row above the time, each sign in a
place of its own:

- the sign of Wi-Fi, a dot with arcs over it, coming arc after arc, while
  the network is being connected;
- "Z" while the time is asked from the network;
- "W" while the weather is.

The time and the weather are asked for when the network is there; until then
their signs are not shown. The pen writes the letter, it stands a moment, the
pen takes it away and writes it again. A sign goes away when its stage is
passed, and when all of them have gone the row is empty: everything works as
it is meant to. Without a key of the weather or a place the weather is not
asked for, and "W" is not shown. The signs do not come back until the next
start: a network lost later is not shown.

## Day and night

The time is silver by day, to be brighter, and copper by night, so as not to
glare in the evening light. The change starts half an hour before sunrise or
sunset and ends half an hour after it; when the sun rises and sets the clock
learns from the answer about the weather, and until then the time has its
color of the day.

What else is on the screen goes into the night with the time. The name of the
place is light blue by day and copper by night, the signs of the start are of
the color of the time. The weather keeps its color, which tells the
temperature: by night it becomes less bright, down to 60 % of the day, all
three parts of the color by one share, so the hue stays. The brightness of
the backlight does not change.

## The forecast

On a board with a touch panel and PSRAM, the two Guition boards, the weather
of now can be leafed through to the forecast of the next 24 hours, in steps
of 3 hours. The touch panel of the 10.1-inch board works only with its
firmware, which the one who builds makes, see [Boards](hardware.md#the-touch-panel-of-the-101-inch-board).

| On the screen | What it does |
|---|---|
| A swipe to the left on the weather symbol | The next moment of the forecast |
| A swipe to the right on it | The moment before; the weather of now is the first |
| A double tap on it | The weather of now, at once |
| A minute without a touch | The weather of now comes back by itself |

A moment shows its symbol and its temperature as the weather of now does, and
they flow into one another the same way. The time the moment is for, "HH:MM",
stands at the left of the symbol; the weather of now has there the time
OpenWeatherMap made it for, a few minutes ago as a rule. The time is in dots
as large as the dots of the symbol, from the CasusDotView font of dgx, in the
color of the clock and dim: it can be read, but the symbol matters more. Its dots fly from one time to
the next with the dots of the symbol. A moment that has already gone is
passed over. While the forecast is leafed through, a weather of now that
comes meanwhile waits until it is back.

The CYD has a touch panel but no PSRAM, where the frames of the time behind
the symbol are kept: it shows the weather of now alone, the symbol from x 20,
as the clock of 2021 did. See [Building](building.md#the-options-of-the-clock)
for the option.

## Touching the screen

Where the forecast is on, the touch panel does two things more:

| Gesture | Where | What it does |
|---|---|---|
| A swipe down from the top edge | the clock | Restarts into the page of settings, as the BOOT button does |
| A swipe up from the bottom edge | the page of settings | Closes the page, as a second press of the button does |

The BOOT button of these boards hides behind the back cover. See
[Setting it up](setup.md#the-page-of-settings).

A swipe from an edge starts no farther than 9 mm from the edge of the screen
and goes 15 mm away from it. A swipe on the weather symbol is 15 mm as well,
and starts on the symbol. A double tap is two taps shorter than 0.3 s, the
second let go no later than 0.4 s after the first. The distances are counted
in millimetres of the screen, not in pixels, so a gesture is as long on the
7-inch board as on the 10.1-inch one. The page of settings listens to the
touch panel only once its address is on the screen: while the clock connects
to the network, a swipe does nothing.
