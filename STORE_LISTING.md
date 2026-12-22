# Store listing

Name: **Simply Digital**

Category: Daily

Platform: Pebble Time 2 (Emery)

## Short description

Retro digital clock with automatic themes and custom RGB backlighting.

## Description

Retro seven-segment watchface for Pebble Time 2. Choose a light or dark theme,
switch automatically with Quiet Time or sun times, and set a custom backlight
color in the Pebble app. Shows battery, steps, heart rate, sunrise, sunset and
an optional Android notification count.

## Release notes for 1.6.3

Widens the gaps between the clock digits so that numbers such as 18 no
longer run together. The sunrise, sunset and step icons use heavier strokes.
The settings page uses fewer text sizes and shows the updated watchface.

## Release notes for 1.6.2

Shows a LOW label beside the battery icon below 10% charge when the
notification count is enabled. The battery icon no longer turns red.

## Release notes for 1.6.1

Restructures the watchface code into smaller modules for easier maintenance.
No visible changes.

## Release notes for 1.6.0

Choose the date format in the settings: DD.MM.YY, MM/DD/YY or YY-MM-DD. The
settings preview shows the selected format. The weekday is always shown as an
English abbreviation. A reconnect requests new sun times at most every five
minutes.

## Release notes for 1.5.0

Set a manual location for sunrise and sunset without granting location access.
Coordinates stay on your phone. Switch back to automatic location at any time.
Sun times update when you change location. Failed transfers retry when the
watch reconnects.

## Release notes for 1.4.3

Refreshes the settings page with Pebble-inspired light and dark styling and
clearer help text. Groups the backlight controls, defaults to Amber for new
settings, and lets you scroll over the RGB sliders without moving them.

## Release notes for 1.4.2

Reduces background work when updating steps, heart rate and Android
notifications. Notification updates pause while the count is hidden and
retry more reliably after a connection interruption.

## Release notes for 1.4.1

Adds a bottom segment to the digit 9 in the clock display.

## Release notes for 1.4.0

Aligns the date and status fields in a consistent two-column layout and adds a
calendar icon. The notification field shows dashes while waiting for the phone.
The custom backlight color applies as soon as the watchface opens from the
launcher. The settings previews and Store gallery show the updated layout.

## Release notes for 1.3.0

Turn off the notification count to show the battery icon and percentage next
to the date. The settings preview stays visible while you scroll and uses
softer backlight colors. Your custom color is saved separately from presets.
The watchface skips unnecessary redraws.

## Release notes for 1.2.0

Adds light and dark themes, with automatic switching during Quiet Time or from
sunset to sunrise. The Pebble app settings include a live preview and a custom
RGB backlight color for Simply Digital.

## Release notes for 1.1.2

Refines the spacing between the clock digits, the colon and the frame. Removes
the numeric battery readout and turns the battery icon red below 20% charge.

## Release notes for 1.1.1

Refreshes the preview images to show the Android notification count and the
revised clock layout.

## Release notes for 1.1.0

Adds an optional Android notification count. The battery icon and percentage
move into the clock area, and the larger time digits are centred with wider
spacing.

## Release notes for 1.0.1

Improves sunrise and sunset reliability. Simply Digital keeps seven days of
calculated times for offline use, retries failed refreshes, and requests an
update when the phone reconnects.

## Release notes — 1.0.0

Initial Pebble Time 2 release with a large seven-segment clock, crisp pixel
labels, bold status values, battery level, date, Health data, locally calculated
sun times and a monochrome rounded LCD layout.

## Upload assets

- `build/simply-digital.pbw`
- [24-hour Emery gallery](store-assets/appstore-24h/) in filename order, starting with the overview GIF
- [Emery banner](store-assets/emery_banner.png) for the Developer Dashboard

## Store URLs

- Source: `https://github.com/MrReSc/simply-digital`
- Privacy: `https://github.com/MrReSc/simply-digital/blob/main/PRIVACY.md`
- Support: `https://github.com/MrReSc/simply-digital/issues`
