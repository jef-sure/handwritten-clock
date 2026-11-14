# The place, the time and the weather

What the clock asks of the Internet: where it is, what time it is there, and
what the weather is. All of it goes over HTTPS, one request at a time, with
the certificates of the bundle of ESP-IDF; a request waits 7 seconds for an
answer. The URLs carry the keys and are not written to the log.

## The place

The place is given in one field of the page, and the text is read in one of
three ways:

| Text | Read as | Asked from |
|---|---|---|
| `52.52,13.40` | coordinates, as they are | nobody |
| `Berlin,DE`, `Berlin` | a name, with a country or without | the geocoder of OpenWeatherMap, the first place it names |
| `10115,DE`, `10115 Berlin, DE` | a postal code and a country: the digits at the start and what follows the last comma | the geocoder, when the name is not found and the text starts with digits |

Coordinates are taken as they are. Anything else is looked up once, with the
key of the weather; the coordinates and the name that are found are kept with
the settings and are not looked up again until the text in the field changes.
Places of one name do exist: Germany has a Frankfurt on the Main and one on
the Oder, and given the name alone the service chooses one of them itself. A
postal code or coordinates are surer.

The other way is the place by the address in the Internet, through
[ipinfo.io](https://ipinfo.io), with a key of its own. It is left from the
clock of 2021, where it was the only way, and for me the place came out as the
next town more often than not: an error of tens of kilometres is usual for
it. That does not matter much for the weather and the time zone, but the
name on the screen is wrong. So it is off until it is turned on. When it is
on, the place is asked for again every 10 minutes, since a clock set up so
may be on its way; while ipinfo.io does not answer, the place found before
serves.

## The name on the screen

The service names a place in its own way: the full name of a city where the
short one would do, or the city where the people of a district call it by
the district. So the name on the screen can be given on the page. Which name
is written:

1. the name given on the page;
2. without it, the name found for the place: by the geocoder, or by ipinfo.io;
3. a place given by coordinates has no name until the answer about the
   weather names it; that name is kept as well.

## The time

The time comes from pool.ntp.org as soon as the clock has an address in the
network. Until then it goes from the time the firmware was built, and what
the screen shows is not true.

The time zone is either chosen on the page, from the table made during the
build, or found:

- with the place by the address in the Internet, ipinfo.io names the zone,
  `Europe/Berlin`, and the clock takes it every time it asks;
- otherwise the zone is found from the answer about the weather.

That answer has no name of a zone, only the country of the place and how far
it is now from UTC in seconds, 7200 for example. The shift alone is not
enough: it does not tell whether the clocks are put forward there in summer,
or when. So of the zones of that country that are now so far from UTC, the
one whose principal place is nearest to the place is taken, and of the zones
with the very same rules, the one that comes first in `zone.tab`, the main
zone of the country: `Europe/Berlin`, not `Europe/Busingen`, which is nearer
to half of Germany. The zone found is kept in the settings, and from then on
the clock lives by its rules, summer time included.

Which zones are so far from UTC depends on the day, so the zone is looked for
only after the network has given the time. Until the first weather the clock
shows UTC. When the weather comes before the time, or the table has no fitting
zone, the clock goes by the shift alone, without summer time, and looks for
the zone again with the next weather.

The nearest place is sometimes wrong where a zone without summer time is
near: El Paso gets the zone of Phoenix. Then the zone is to be chosen on the
page.

## The weather

The weather is asked from [OpenWeatherMap](https://openweathermap.org/), API
2.5, the weather of now by the coordinates of the place, every 5 minutes.
After a failure it is asked again in 30 seconds, then the pause doubles up to
the same 5 minutes: a wrong key stays wrong. While the settings have no key or
no place, nothing is asked. The key is free, and it is this request that is
free: the newer One Call API 3.0 of OpenWeatherMap needs a subscription of its
own with a card.

Besides the weather and the temperature, rounded to a degree, the answer
gives:

- when the sun rises and sets today, for the colors of the day and the night;
- whether it is day or night there now, for the symbol: a clear sky is a sun
  by day and a moon by night;
- the name of the place and the country, and the shift from UTC, for the
  time zone.

The condition of the weather is a number of OpenWeatherMap: 800 is a clear
sky, 500 light rain. The table of `main/weather.c` gives each of the 55
conditions a symbol of the Weather Icons font by day and one by night.

### The forecast

Where the forecast is on, the forecast for 24 hours in steps of 3 hours, 8
moments, is asked after the weather of now, every 30 minutes; the first
moment is within the next 3 hours. Each moment has its time, its temperature,
its condition and whether it falls on the day or the night. The forecast is
asked after the weather of now, never beside it: the clock does one handshake
of TLS at a time, for the memory.

## Memory

On the CYD the handshake of TLS is the hungriest thing the clock does, though
it lives for a second. OpenWeatherMap sends a chain of four certificates with
keys up to 4096 bits, and checking it, with the buffers of TLS, takes some
53 KB under ESP-IDF 5.5 and 48 KB under 6.0. That memory must be there every
5 minutes, or the weather does not come. Measured right after the start, in
October 2026:

| | ESP-IDF 5.5.4 | ESP-IDF 6.0.1 |
|---|---|---|
| Free before a request of the weather | 71 KB | 73 KB |
| Left at the worst moment of the handshake | 19 KB | 26 KB |

Where the rest of the memory goes is told in
[How the code works](how-it-works.md#memory). A request that fails writes
to the log how much of the heap is free and its largest piece: a handshake
short of memory fails in the middle of checking a certificate, and the heap
tells it apart from a bad network.
