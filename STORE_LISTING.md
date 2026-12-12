# Store listing

Name: **Simply Digital**

Category: Daily

Platform: Pebble Time 2 (Emery)

## Short description

A seven-segment clock with Android notification count, Health and sun times.

## Description

Simply Digital combines a large retro seven-segment clock with a clean LCD
layout, crisp pixel function labels, a bold pixel weekday, a reversed time-format
indicator, and a rounded frame. The clock is centred in the space between the
indicators above it and the divider below. It follows the watch's 12/24-hour
setting and displays the localized weekday and date with year.

See battery charge, daily steps, current heart rate, sunrise and sunset at a
glance. The battery icon turns red below 20% charge. Large status values sit
beside their labels and icons. Long values automatically use a smaller font.
Unavailable Health and sun time values appear as dashes. The clock updates once
per minute. There are no settings, accounts, ads or analytics.

On Android, the optional notification count shows the number of active
notifications with Pebble app 2.0.0 or later. Pebble filters out group summaries
and ongoing entries such as media controls. An empty list shows `0`, and the
field is hidden when notification data is unavailable. Only the count is sent
to the watch.

Health data stays on the watch. Sun times are calculated locally with SunCalc
1.9.0, normally once per day, without web requests. Coordinates are not stored
by the app. The phone's location provider may use GPS, Wi-Fi or cellular
services. Daily refreshes use the paired phone and its location permission.
The watch keeps up to seven days of calculated times for use when a refresh
fails. The times are approximate and reflect the location from the last
successful refresh. The clock works without location access.

Independent watchface; not an official Casio, Pebble or Core Devices app.
Developed with the assistance of coding AI.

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
- `store-assets/emery_screenshot_24h.png`
- `store-assets/emery_screenshot_12h.png`

## Store URLs

- Source: `https://github.com/MrReSc/simply-digital`
- Privacy: `https://github.com/MrReSc/simply-digital/blob/main/PRIVACY.md`
- Support: `https://github.com/MrReSc/simply-digital/issues`
