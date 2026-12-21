# Simply Digital

A retro-digital watchface for Pebble Time 2 (Emery, 200 × 228) with
a large seven-segment clock, compact status rows and a rounded LCD-style frame.

![Simply Digital banner showing the Light theme on Pebble Time 2](store-assets/emery_banner.png)

[Simply Digital on the Pebble Appstore](https://apps.repebble.com/20fb37887e0f4c429abf4fa0)

This watchface was developed with the assistance of coding AI.

- Automatic 12/24-hour time and English weekday.
- Light and dark themes, with automatic switching during Quiet Time or at sunrise and sunset.
- Optional custom RGB backlight color for Simply Digital.
- Date as DD.MM.YY, MM/DD/YY or YY-MM-DD and a graphical battery indicator.
- Optional Android notification count.
- Pebble Health steps and current heart rate when available.
- Sunrise and sunset calculated locally on the paired phone with SunCalc 1.9.0.
- Unavailable Health and sun time values appear as dashes.

The clock updates once per minute. Its 80 px Simply Digital Display digits
use compact spacing. The visible time is centred between
the frame edges and between the indicators and the divider below. Status values
use Pebble's Gothic 24 Bold system font. Long values use Gothic 18 Bold to fit.
The 5 × 7 pixel labels and weekday, together with the reversed
`24H`/`AM`/`PM` indicator, give the interface its 1980s instrument-LCD style.
The three 32 px status rows use a shared two-column grid. The weekday labels
the top-right date cell, with a calendar icon beside the numeric date. With
the notification count enabled, the battery icon sits opposite the time-format
indicator. Below 10% charge, a reversed `LOW` label appears beside it. The
weekday always uses English abbreviations, because the pixel font has no
accented letters. The date digits keep the same positions in every format, and
slashes and dashes are drawn as pixel shapes so that they fit the narrow cell.

Timeline Peek covers the lower status rows. This is intentional: the layout
keeps its fixed grid instead of shrinking, and only the custom backlight tint
gives way to the system color while the overlay is visible.

## Watchface previews

| Backlight | Light with notifications | Dark with battery percentage |
| --- | --- | --- |
| Off | ![Light theme with notification count and backlight off](store-assets/appstore-24h/emery_01_light_notifications.png) | ![Dark theme with battery percentage and backlight off](store-assets/appstore-24h/emery_02_dark_battery.png) |
| On | ![Light theme with notification count and Retro Blue backlight](store-assets/appstore-24h/emery_03_light_retro_blue_notifications.png) | ![Dark theme with battery percentage and Retro Amber backlight](store-assets/appstore-24h/emery_04_dark_retro_amber_battery.png) |

[View the animated overview](store-assets/appstore-24h/emery_00_overview.gif).

## Build and install

Requires the Pebble SDK and CLI. This release was built with SDK 4.44 and
tested with Pebble CLI 5.3.3. The project has no npm dependencies.

```sh
pebble build
pebble install --emulator emery
pebble install --phone <IP_ADDRESS>
```

Output: `build/simply-digital.pbw`. Other Pebble models are not supported.

## Tests

Run the phone tests with Node.js. Build the PBW before running the Python 3
tests so they use the current SDK configuration, message keys and resources.

```sh
node --test tests/*.js
pebble build
python3 tests/watchface_test.py
python3 tests/config_page_test.py
python3 tests/emery_test.py
```

The C tests compile the watchface logic with the SDK compiler and run it with
QEMU user mode (`qemu-arm` or `qemu-arm-static`). Simulated Pebble services
let the tests exercise clock and theme changes, heart rate readings, storage
errors, reconnects and Timeline Peek without waiting for real time to pass.

The watch, the phone script and the settings page each define the shared
message values themselves. `tests/protocol_constants_test.js` compares the
copies in `src/pkjs/index.js` and `config.html` with `src/c/protocol.h`.

The settings page test uses headless Firefox and a simulated Pebble connection.
The Emery integration test requires Pillow and saves screenshots and a command
log under `build/emery-test-*`.

To measure coverage of the phone code with Node.js 24, run the following
command. It excludes the bundled SunCalc library, the settings page and C code.

```sh
node --test --experimental-test-coverage --test-coverage-include='src/pkjs/*.js' tests/*.js
```

## Display settings

Open the Simply Digital settings gear in the Pebble app while the watch is
connected and showing Simply Digital. Under Theme, choose Light, Dark, Quiet
Time, or Sunset to sunrise. Light is the default. Quiet Time uses the dark
theme while Pebble Quiet Time is active. Sunset to sunrise uses the local sun
times and displays the light theme when those times are unavailable.

Under Date format, choose DD.MM.YY, MM/DD/YY or YY-MM-DD. DD.MM.YY is the
default.

Turn off Show notification count to display the battery icon and percentage
next to the date. This layout also works on iPhone.

Turn on custom backlight color to choose a Pebble preset, a retro color, or any
six-digit RGB value. The preview stays visible at the top as you scroll and
updates as you edit. The watch applies changes automatically. The bundled
settings page works without internet access.

Display settings are stored on the watch. Simply Digital applies its
backlight color before drawing the first frame when returning from the
launcher. System screens and notifications use your system backlight color.
Brightness, duration and activation follow your watch settings.

## Android notification count

With Pebble app 2.0.0 or later on Android, grant Simply Digital optional
notification access to see the number of active notifications. Pebble excludes
group summaries and ongoing entries such as media controls. An empty
notification list shows `0`. With the count enabled, the watch shows `MSG --`
while waiting for a count from the phone or when notification data is unavailable.
Only the count is sent to the watch. See [PRIVACY.md](PRIVACY.md).

## Sun times and privacy

The phone calculates sun times locally for today and the next six calendar
days. The watch stores those times and can display the entry for the current
date if a daily refresh fails or the phone is disconnected. While connected,
the watch retries a failed refresh after 15 minutes and then hourly. It also
tries when the Pebble app reconnects or PebbleKit JS restarts.

Simply Digital uses your phone's location by default. Turn on Manual location
below the backlight settings to enter and save a latitude and longitude in
decimal degrees. Turning the switch off immediately restores automatic
location. Manual coordinates are stored in the Pebble app on your phone and
need no location permission. Changing the location recalculates the forecast
without waiting for the next day. If delivery fails, the app tries again when
the watch reconnects.

Only the calculated times and dates go to the watch. The app makes no web
requests. In Automatic mode the phone's location provider may use GPS, Wi-Fi
or cellular services. Health data stays on the watch. See [PRIVACY.md](PRIVACY.md).

Sun times use the phone's local time zone, including daylight saving. Phone and
watch should use the same time zone. In Automatic mode, travel may not be
reflected until the next successful daily refresh. Terrain, observer height and
current weather are not modeled. If today's times are unavailable, both fields
show dashes.

## Publication

Use the PBW from `build/`, the 200 × 228 Emery gallery in
[`store-assets/appstore-24h/`](store-assets/appstore-24h/), and the text in
[STORE_LISTING.md](STORE_LISTING.md), including the public privacy and support
links. Manage the [Emery banner](store-assets/emery_banner.png) in the Pebble
Developer Dashboard. The PBW includes the complete licenses and notices and
embeds both layout previews for offline use.

See the [release guide](.agents/skills/pebble-release/references/release-process.md)
for the build, capture, tagging and Appstore verification workflow.

## License

Original work: Copyright 2026 MrReSc, [Apache-2.0](LICENSE). Simply Digital
Display (based on Digital Numbers): SIL Open Font License 1.1. SunCalc 1.9.0:
BSD-2-Clause, bundled unchanged. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
for attribution and licenses.

Independent watchface; not an official Casio, Pebble or Core Devices app.
