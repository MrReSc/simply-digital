# Privacy

Last updated: 16 December 2026

Simply Digital does not use accounts, analytics, advertising, or a server
operated by the watchface developer.

## Data handled on the watch

The watchface reads the current battery level and, when the device supports
Pebble Health, daily step count and current heart rate. These values remain on
the watch and are not sent to the paired phone or any network service.

The watch persists sunrise and sunset times by date for up to seven calendar
days per refresh. No Health history or coordinates are stored on the watch.
Uninstalling the watchface removes its app-specific storage through
PebbleOS.

The watch also stores the chosen theme and custom backlight settings. These
settings are exchanged with the Pebble settings page over the paired phone
connection. The watchface reads Quiet Time on the watch when that theme is
selected.

## Location and local sun-time calculation

In Automatic mode, the companion JavaScript asks the paired phone for its
latitude and longitude when sun times need refreshing and uses them for the
calculation. If you choose Manual coordinates, the Pebble app stores the
latitude and longitude you enter in its local storage for Simply Digital.
Switching back to Automatic clears the manual coordinates from that setting.
Manual mode works without phone location access. The bundled SunCalc library
calculates sunrise and sunset locally with either source. Coordinates are not
sent to the watch, the developer, or an external web service.

The phone's operating-system location provider may use GPS, nearby Wi-Fi
networks, cellular services, or services operated by the platform vendor. Such
processing is controlled by the phone operating system and its location
settings, not by the watchface.

In Automatic mode the app asks the phone to accept a cached location up to six
hours old and requests a 15-second location timeout. Only calculated
times and their dates are sent to the watch. The companion logs delivery status
and error codes for debugging. It makes no HTTP requests.

The watchface refreshes the stored calculation once per calendar day. If
location or delivery fails, it retries after 15 minutes and then hourly while
connected. Reconnecting to the Pebble app or restarting PebbleKit JS can trigger
an earlier attempt. Saving a different location also triggers a refresh.

If location access is denied or unavailable, any previously calculated times
for the current date remain available. The watch displays dashes when it has no
sunrise and sunset times for that date.

## Android notification count

With your optional permission, Simply Digital counts the active notification
entries provided by the Pebble app on Android. Pebble excludes group summaries
and ongoing entries such as media playback controls. Only the count is sent to
the watch and held in memory while the watchface runs. Simply Digital does not
process notification contents, store them, or include them in logs.

## Contact

For privacy questions, contact the publisher through the repository issue
tracker or the contact method in the app-store listing.
