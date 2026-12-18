// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

// Values the watch exchanges with src/pkjs/index.js and config.html. Neither
// side can include this header, so tests/protocol_constants_test.js compares
// the three copies.

#define BACKLIGHT_COLOR_MASK 0xFFFFFFu
#define BACKLIGHT_ENABLED (1u << 24)
#define DISPLAY_DARK_THEME (1u << 25)
#define DISPLAY_QUIET_TIME_THEME (2u << 25)
#define DISPLAY_SUNSET_THEME (3u << 25)
#define DISPLAY_THEME_MASK (3u << 25)
#define DISPLAY_HIDE_NOTIFICATIONS (1u << 27)
#define BACKLIGHT_PRESET_SELECTED (1u << 28)
#define DISPLAY_DATE_FORMAT_SHIFT 29
#define DISPLAY_DATE_FORMAT_MASK (3u << DISPLAY_DATE_FORMAT_SHIFT)
#define BACKLIGHT_AMBER_PRESET 0xD33B08u
#define BACKLIGHT_DEFAULT_CUSTOM_COLOR 0xFFB000u
#define DISPLAY_SETTINGS_MASK (DISPLAY_DATE_FORMAT_MASK | BACKLIGHT_PRESET_SELECTED | \
                               DISPLAY_HIDE_NOTIFICATIONS | DISPLAY_THEME_MASK | \
                               BACKLIGHT_ENABLED | BACKLIGHT_COLOR_MASK)
#define DARK_DURING_QUIET_TIME (1u << 0)
#define DARK_WHILE_SUN_DOWN (1u << 1)

#define NOTIFICATION_COUNT_LIMIT 200
#define NOTIFICATION_COUNT_UNAVAILABLE (-1)

#define SUN_FORECAST_DAYS 7
#define SUN_DAY_BYTES 8
#define NO_SUN_EVENT (-1)

typedef enum {
  DateFormatDayMonthYear,
  DateFormatMonthDayYear,
  DateFormatYearMonthDay,
  DateFormatCount
} DateFormat;

typedef enum {
  BacklightStatusOk,
  BacklightStatusInvalid,
  BacklightStatusStorageError
} BacklightStatus;
