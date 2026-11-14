# Setting it up

The firmware holds neither the network nor the keys of the services: the
clock keeps them in NVS, and they survive reflashing. They are set in two
ways, and neither needs a computer: the Wi-Fi network from a phone over BLE,
with an application of Espressif, and the rest on a page that the clock
serves itself.

## Three kinds of boot

A setup is a boot of its own. The clock that wants one writes the request
into NVS and restarts; the next boot takes the request, erases it and shows
the setup instead of the clock, and the boot after that is the clock again.
So a setup has the screen and the memory to itself: the web server and the
stack of BLE do not share the RAM with the screens and the tasks of the
clock.

| Boot | When | On the screen |
|---|---|---|
| The setup of Wi-Fi | The clock knows no network, or the page of settings could not get one | "Wi-Fi: ESP BLE Provisioning", a QR code, the name of the device |
| The page of settings | The BOOT button, or a swipe down from the top edge | "Settings", a QR code with the address of the page, the address and the signal |
| The clock | Any other | The time, the weather and the name of the place |

A setup screen is black on white: the text is written by the same pen as
everything on the clock, the QR code is drawn module by module.

## The network

A clock that knows no network shows a QR code. It is meant for the
application **ESP BLE Provisioning** by Espressif, in Google Play and in the
App Store: the application reads the code from the screen and sends the name
of the Wi-Fi network and its password to the clock over BLE. The phone stays
on its own network meanwhile; nothing is to be connected to by hand.

The code carries the name of the device, `CLOCK-` and the last three bytes of
its MAC address, the same ones the clock shows under the code, and a proof of
possession: the network can be given by the phone that has read the code from
the screen, not by anyone who hears the clock over BLE. The proof is the same
for every clock and no secret: it only pairs the phone with this device.

The clock tries the network it is given and tells the phone and the screen
what came of it:

| Under the code | What it means |
|---|---|
| connecting… | The name and the password have come; the clock tries them |
| no connection, try again | A wrong password, or no such network: the phone may give another one |
| connected | The network works; in 3 seconds the clock restarts with it |

A clock that knows no network waits for a phone as long as it takes. A clock
that has a network, and is here because the page of settings could not reach
it, waits 3 minutes, counted anew after every failed try; then it goes back
to its network and to work. The network it had is put aside in NVS before the
setup starts, since what the phone sends is written there at once, before it
is tried: a wrong password would leave the clock with no network at all. The
network put aside is the network again unless another one has been accepted,
even when the power goes in the middle of the setup: the next start takes it
back.

BLE is needed only for this boot. In every other the stack of BLE is not
started, and on the ESP32 the memory of its controller goes to the heap. Wi-Fi
then runs without the sleep of the radio: the clock is fed from the mains,
and a sleeping radio answered the page late.

Of several access points of one network the clock joins the strongest one it
hears on all the channels, not the first one. A connection to an access point
heard worse than −65 dBm is given up and made anew, twice; then any will do.
A lost connection is tried again in 2 seconds.

## The page of settings

The BOOT button restarts the clock into the page of settings. How long it is
held means nothing, and there is no long press: in a case the button may be a
touch button, and a hand that carries the clock holds it as it holds it. On a
board where the forecast is on, a swipe down from the top edge of the screen
does the same: the button of these boards hides behind the back cover.

The clock connects to the network and shows the address of the page as text
and as a QR code, and the signal of the access point beside it, in dBm: a page
that loads badly is explained by a weak signal.

![The settings screen: the address of the page as a QR code and as text](../../settings-screen.jpg "The settings screen: the address of the page as a QR code and as text")

The clock also answers as `<host name>.local` and tells the network by mDNS
that it has a web page, so a browser that looks for such pages finds it.

The page is closed, and the clock restarts to work, when

- the settings are saved, or left with "Cancel";
- the BOOT button is pressed again;
- a swipe goes up from the bottom edge of the screen, where the forecast is on;
- 5 minutes have passed.

When the network does not answer in a minute, the page cannot be reached, and
neither can its way to forget the network: the next boot is the setup of
Wi-Fi, for 3 minutes, and without a phone the clock goes back to work with the
network it has.

[![Video: entering the settings](../../video-settings.jpg)](https://youtu.be/48G7s-aJNIw)

## The fields

<img src="../../settings-page.png" alt="The settings page" width="320">

| Field | Meaning |
|-------|---------|
| Openweathermap.org API key | The key for the weather. It is free and is given out at [openweathermap.org](https://openweathermap.org/). Without it the clock shows the time alone |
| Guess location from IP Info | Find the place by the address in the Internet, through [ipinfo.io](https://ipinfo.io). Off until it is turned on: an error of tens of kilometres is usual for this way |
| IP Info API key | The key of ipinfo.io, needed for this way only |
| Manual location | The place: coordinates ("52.52,13.40"), a city with a country ("Berlin,DE") or a postal code with a country ("10115,DE") |
| Name on the screen | A name of your own for the place on the screen. Empty: the name the service has found, shown in the field in grey |
| Manual timezone | The time zone. "Find by the location": the clock finds it by the place |
| Host name | The name in the network, and `<name>.local`. Before the setup it is `weather-clock-` and the last three bytes of the MAC address, so two clocks in one house have two names |
| Clear WiFi data | Forget the Wi-Fi network: the next boot shows the QR code for the setup from a phone |
| Clear all settings | Forget everything: the network, the keys, the place and its name. For giving the clock to somebody else |

How the place, the time zone and the weather are found from these fields is
told in [The place, the time and the weather](place-time-weather.md).

What the page does with the form:

- nothing changed: nothing is written, the page says "Settings are not
  changed";
- another place: it is found anew, and so is its name; the time zone goes
  as well, found or chosen, unless another one is chosen in the same form:
  the new place may lie in another zone;
- a time zone the table of the clock has not is no time zone;
- the host name keeps letters, digits and hyphens; anything else in it
  becomes a hyphen, and an empty one is the default again;
- "Clear WiFi data" forgets the network after the page is closed, whether the
  settings have changed or not;
- "Clear all settings", asked once more by the page, forgets everything that
  is kept: the settings and the network. The other fields of the form are
  not looked at.

The settings saved take effect with the restart that closes the page. After
the browser has got its last answer the clock waits 1.5 seconds, so that the
answer reaches it, and restarts.

## What the clock finds out and keeps

Beside what is given on the page, the clock keeps what it has found out, so
as not to ask for it at every start:

- the coordinates of a place given by a name or a postal code, and the name
  the service gives it;
- the name of a place given by coordinates, which the answer about the
  weather tells;
- the time zone of the place, when none is chosen.

They are kept until the place on the page changes. "Clear all settings"
forgets them as well. It does not forget what the clock has measured on its
board, the numbers of the DSI bus (see
[How the code works](how-it-works.md#what-is-kept-in-nvs)): they describe the
board, not its owner.

## No password

The page has no password. It exists only after the button is pressed, only
in the local network, and for 5 minutes at most. It is styled with Bootstrap,
and the browser loads its CSS file from the Internet, from a CDN: the clock
does not hold it. Without the Internet on the phone the page works but looks
like bare HTML.
