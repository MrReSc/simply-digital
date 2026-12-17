// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include <pebble.h>

#include <string.h>

#define OUTER_MARGIN 4
#define CONTENT_MARGIN 10
#define STATUS_HEIGHT 32
#define HEADER_SEPARATOR_Y (OUTER_MARGIN + STATUS_HEIGHT + 1)
#define INFO_HEIGHT STATUS_HEIGHT
#define CELL_GAP 12
#define ICON_SIZE 12
#define DATE_VALUE_X_OFFSET (ICON_SIZE + 5)
// Gothic 24 Bold digits occupy these rows below the text origin.
#define DATE_INK_TOP 10
#define DATE_INK_HEIGHT 14
#define DATE_SLASH_WIDTH 4
#define DATE_DASH_WIDTH 4
// A dot needs less room than the drawn separators, so each one widens its gap.
#define DATE_SEPARATOR_EXTRA 1
#define PIXEL_GLYPH_WIDTH 5
#define PIXEL_GLYPH_HEIGHT 7
#define PIXEL_GLYPH_PITCH 6
#define PIXEL_TEXT_WIDTH(n) ((n) * PIXEL_GLYPH_PITCH - 1)
#define INFO_VALUE_X_OFFSET (PIXEL_TEXT_WIDTH(4) + 2)
// The full date needs more width, so leave two clear rows below every label.
#define LABEL_Y 4
#define VALUE_Y 3
#define ICON_Y 16
#define FRAME_RADIUS 8
#define TIME_DIGIT_WIDTH 40
#define TIME_DIGIT_GAP 3
#define TIME_DIGIT_PITCH (TIME_DIGIT_WIDTH + TIME_DIGIT_GAP)
#define COLON_GAP 4
#define COLON_SIZE 6
#define COLON_DOT_OFFSET 20
#define TIME_INDICATOR_PADDING 2
#define TIME_INDICATOR_Y (HEADER_SEPARATOR_Y + 6)
#define TIME_INDICATOR_HEIGHT (PIXEL_GLYPH_HEIGHT + 2 * TIME_INDICATOR_PADDING)
#define BATTERY_BODY_WIDTH (PIXEL_TEXT_WIDTH(3) + 2 * TIME_INDICATOR_PADDING - BATTERY_TERMINAL_WIDTH)
#define BATTERY_TERMINAL_WIDTH 2
#define LOW_BATTERY_PERCENT 20
#define NOTIFICATION_COUNT_LIMIT 200
#define NOTIFICATION_COUNT_UNAVAILABLE (-1)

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

#define PERSIST_KEY_SUN_DATE 1
#define PERSIST_KEY_SUNRISE_MINUTES 2
#define PERSIST_KEY_SUNSET_MINUTES 3
#define PERSIST_KEY_SUN_FORECAST 5
#define PERSIST_KEY_DISPLAY 6
#define PERSIST_KEY_LEGACY_NOTIFICATION_CACHE 7
#define SUN_FIRST_RETRY_SECONDS (15 * 60)
#define SUN_LATER_RETRY_SECONDS (60 * 60)
#define SUN_RECONNECT_MIN_SECONDS (5 * 60)
#define SUN_FORECAST_DAYS 7
#define SUN_DAY_BYTES 8

typedef enum {
  InfoIconSteps,
  InfoIconHeart,
  InfoIconSunrise,
  InfoIconSunset,
  InfoIconNotification
} InfoIcon;

typedef struct {
  int32_t date;
  int16_t sunrise;
  int16_t sunset;
} SunDay;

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

typedef struct {
  uint32_t options;
  uint32_t custom_color;
} DisplaySettings;

static Window *s_main_window;
static Layer *s_canvas_layer;
static GFont s_time_font;
static GFont s_header_font;
static GFont s_info_font;
static GFont s_info_font_large;
static GColor s_foreground_color;
static GColor s_background_color;

static char s_time_buffer[5] = "0000";
static const char *s_weekday = "";
static char s_date_buffer[10] = "--.--.--";
static char s_ampm_buffer[8] = "";
static char s_steps_buffer[12] = "--";
static char s_heart_buffer[12] = "--";
static char s_sunrise_buffer[8] = "--:--";
static char s_sunset_buffer[8] = "--:--";

static SunDay s_sun_days[SUN_FORECAST_DAYS];
static int32_t s_current_date;
static int32_t s_last_sun_request_date;
static time_t s_last_sun_request_time;
static time_t s_sun_retry_delay;
static uint8_t s_battery_percent;
static int32_t s_notification_count = NOTIFICATION_COUNT_UNAVAILABLE;
static bool s_notification_setting_pending = true;
static bool s_health_subscribed;
static bool s_outbox_busy;
static DisplaySettings s_display_settings = {
  .options = BACKLIGHT_PRESET_SELECTED | BACKLIGHT_AMBER_PRESET,
  .custom_color = BACKLIGHT_DEFAULT_CUSTOM_COLOR,
};
static uint32_t s_backlight_reply_id;
static BacklightStatus s_backlight_reply_status;
static bool s_has_focus;
static bool s_area_obstructed;

static void prv_mark_dirty(void) {
  if (s_canvas_layer) {
    layer_mark_dirty(s_canvas_layer);
  }
}

static void prv_update_notification_count(int32_t count) {
  if (s_notification_count != count) {
    s_notification_count = count;
    if (!(s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS)) {
      prv_mark_dirty();
    }
  }
}

static int32_t prv_date_code(const struct tm *local_time) {
  return (local_time->tm_year + 1900) * 10000 +
      (local_time->tm_mon + 1) * 100 + local_time->tm_mday;
}

static void prv_format_sun_time(char *buffer, size_t size, int32_t minutes) {
  if (size < 6 || minutes < 0 || minutes >= 24 * 60) {
    snprintf(buffer, size, "--:--");
    return;
  }

  int hour = minutes / 60;
  if (!clock_is_24h_style()) {
    hour %= 12;
    if (hour == 0) {
      hour = 12;
    }
  }
  snprintf(buffer, size, "%02d:%02ld", hour, (long)(minutes % 60));
}

static const SunDay *prv_sun_day_for_date(int32_t date) {
  if (date > 0) {
    for (size_t i = 0; i < SUN_FORECAST_DAYS; ++i) {
      if (s_sun_days[i].date == date) {
        return &s_sun_days[i];
      }
    }
  }
  return NULL;
}

static void prv_refresh_sun_buffers(void) {
  const SunDay *day = prv_sun_day_for_date(s_current_date);
  prv_format_sun_time(s_sunrise_buffer, sizeof(s_sunrise_buffer), day ? day->sunrise : -1);
  prv_format_sun_time(s_sunset_buffer, sizeof(s_sunset_buffer), day ? day->sunset : -1);
}

static bool prv_valid_sun_minutes(int32_t sunrise, int32_t sunset) {
  return (sunrise >= 0 && sunrise < 24 * 60 &&
          sunset >= 0 && sunset < 24 * 60) ||
      (sunrise == -1 && sunset == -1);
}

static void prv_update_clock_state(const struct tm *local_time) {
  int hour = local_time->tm_hour;
  if (!clock_is_24h_style()) {
    hour %= 12;
    if (hour == 0) {
      hour = 12;
    }
    snprintf(s_ampm_buffer, sizeof(s_ampm_buffer),
             local_time->tm_hour < 12 ? "AM" : "PM");
  } else {
    s_ampm_buffer[0] = '\0';
  }

  snprintf(s_time_buffer, sizeof(s_time_buffer), "%02d%02d", hour,
           local_time->tm_min);
  // The pixel font has no accented letters, so localized names would lose glyphs.
  static const char *const weekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  s_weekday = local_time->tm_wday >= 0 && local_time->tm_wday < (int)ARRAY_LENGTH(weekdays) ?
      weekdays[local_time->tm_wday] : "";
  static const char *const date_formats[DateFormatCount] = {"%d.%m.%y", "%m/%d/%y", "%y-%m-%d"};
  const uint32_t date_format = (s_display_settings.options & DISPLAY_DATE_FORMAT_MASK) >>
      DISPLAY_DATE_FORMAT_SHIFT;
  if (date_format >= DateFormatCount ||
      strftime(s_date_buffer, sizeof(s_date_buffer), date_formats[date_format], local_time) == 0) {
    snprintf(s_date_buffer, sizeof(s_date_buffer), "--.--.--");
  }
  s_current_date = prv_date_code(local_time);
  prv_refresh_sun_buffers();
}

static bool prv_update_battery_state(BatteryChargeState state) {
  const uint8_t percent = state.charge_percent > 100 ? 100 : state.charge_percent;
  const bool changed = s_battery_percent != percent;
  s_battery_percent = percent;
  return changed;
}

static bool prv_update_health_state(bool update_steps, bool update_heart) {
  char steps_text[sizeof(s_steps_buffer)] = "--";
  char heart_text[sizeof(s_heart_buffer)] = "--";
#ifdef PBL_HEALTH
  const time_t now = time(NULL);
  if (update_steps) {
    const HealthServiceAccessibilityMask steps_access =
        health_service_metric_accessible(HealthMetricStepCount, time_start_of_today(), now);
    if ((steps_access & HealthServiceAccessibilityMaskAvailable) != 0) {
      const int32_t steps = health_service_sum_today(HealthMetricStepCount);
      snprintf(steps_text, sizeof(steps_text), "%ld", (long)steps);
    }
  }

  if (update_heart) {
    // The SDK filters this metric to readings at most 15 minutes old. When the
    // sensor is off or the watch is not worn, the minute tick therefore falls
    // back to dashes without tracking sample age here.
    const HealthServiceAccessibilityMask heart_access =
        health_service_metric_accessible(HealthMetricHeartRateBPM, now, now);
    if ((heart_access & HealthServiceAccessibilityMaskAvailable) != 0) {
      const int32_t heart_rate = health_service_peek_current_value(HealthMetricHeartRateBPM);
      if (heart_rate > 0) {
        snprintf(heart_text, sizeof(heart_text), "%ld", (long)heart_rate);
      }
    }
  }
#endif
  const bool steps_changed = update_steps && strcmp(s_steps_buffer, steps_text) != 0;
  const bool heart_changed = update_heart && strcmp(s_heart_buffer, heart_text) != 0;
  if (steps_changed) {
    memcpy(s_steps_buffer, steps_text, sizeof(s_steps_buffer));
  }
  if (heart_changed) {
    memcpy(s_heart_buffer, heart_text, sizeof(s_heart_buffer));
  }
  return steps_changed || heart_changed;
}

typedef struct {
  char character;
  uint8_t rows[PIXEL_GLYPH_HEIGHT];
} PixelGlyph;

static const PixelGlyph PIXEL_GLYPHS[] = {
  {'0', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
  {'1', {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}},
  {'2', {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}},
  {'3', {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e}},
  {'4', {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}},
  {'5', {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e}},
  {'6', {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}},
  {'7', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
  {'8', {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}},
  {'9', {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}},
  {'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
  {'B', {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e}},
  {'C', {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e}},
  {'D', {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e}},
  {'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}},
  {'F', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10}},
  {'G', {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f}},
  {'H', {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
  {'I', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1f}},
  {'J', {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0c}},
  {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
  {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}},
  {'M', {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}},
  {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
  {'O', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
  {'P', {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10}},
  {'Q', {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d}},
  {'R', {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}},
  {'S', {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e}},
  {'T', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
  {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
  {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04}},
  {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a}},
  {'X', {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11}},
  {'Y', {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04}},
  {'Z', {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f}},
};

static const uint8_t *prv_pixel_glyph_rows(char character) {
  for (size_t i = 0; i < ARRAY_LENGTH(PIXEL_GLYPHS); ++i) {
    if (PIXEL_GLYPHS[i].character == character) {
      return PIXEL_GLYPHS[i].rows;
    }
  }
  return NULL;
}

static int prv_pixel_text_width(const char *text) {
  const size_t length = strlen(text);
  return length == 0 ? 0 : PIXEL_TEXT_WIDTH((int)length);
}

static void prv_draw_pixel_text(GContext *ctx, const char *text, GPoint origin,
                                GColor color) {
  graphics_context_set_fill_color(ctx, color);
  for (size_t index = 0; text[index] != '\0'; ++index) {
    const uint8_t *rows = prv_pixel_glyph_rows(text[index]);
    if (!rows) {
      continue;
    }
    for (int row = 0; row < PIXEL_GLYPH_HEIGHT; ++row) {
      for (int column = 0; column < PIXEL_GLYPH_WIDTH; ++column) {
        if ((rows[row] & (1 << (PIXEL_GLYPH_WIDTH - 1 - column))) != 0) {
          graphics_fill_rect(ctx,
              GRect(origin.x + (int)index * PIXEL_GLYPH_PITCH + column,
                    origin.y + row, 1, 1), 0, GCornerNone);
        }
      }
    }
  }
}

static void prv_draw_battery_icon(GContext *ctx, GRect body, GColor color) {
  const GPoint origin = body.origin;
  const GRect interior = GRect(origin.x + 2, origin.y + 2, body.size.w - 4,
                               body.size.h - 4);
  graphics_context_set_stroke_color(ctx, color);
  graphics_draw_rect(ctx, body);
  graphics_context_set_fill_color(ctx, color);
  graphics_fill_rect(ctx, GRect(origin.x + body.size.w, origin.y + 3,
                                BATTERY_TERMINAL_WIDTH, body.size.h - 6), 0,
                     GCornerNone);
  const int fill_width = (interior.size.w * s_battery_percent) / 100;
  if (fill_width > 0) {
    graphics_fill_rect(ctx,
                       GRect(interior.origin.x, interior.origin.y,
                             fill_width, interior.size.h),
                       0, GCornerNone);
  }
}

static void prv_draw_steps_icon(GContext *ctx, GPoint origin) {
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 3, 3, 5), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 3, origin.y + 5, 4, 3), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 6, origin.y + 6, 4, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 9, 10, 2), 0,
                     GCornerNone);
}

static void prv_draw_heart_icon(GContext *ctx, GPoint origin) {
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 1, 3, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 7, origin.y + 1, 3, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 3, 10, 3), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 6, 8, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 4, origin.y + 8, 4, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 5, origin.y + 10, 2, 1), 0,
                     GCornerNone);
}

static void prv_draw_sun_icon(GContext *ctx, GPoint origin, bool sunrise) {
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(origin.x + 7, origin.y + 5, 3, 1), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 6, origin.y + 6, 5, 3), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 5, origin.y + 10, 7, 1), 0,
                     GCornerNone);
  if (sunrise) {
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y, 1, 2), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 2, 3, 1), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 3, 1, 6), 0,
                       GCornerNone);
  } else {
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y, 1, 6), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 6, 3, 1), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 7, 1, 2), 0,
                       GCornerNone);
  }
}

static void prv_draw_notification_icon(GContext *ctx, GPoint origin) {
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(origin.x, origin.y + 2, ICON_SIZE, 9), 0,
                     GCornerNone);
  graphics_context_set_stroke_color(ctx, s_background_color);
  graphics_draw_line(ctx, GPoint(origin.x + 1, origin.y + 3),
                     GPoint(origin.x + 5, origin.y + 7));
  graphics_draw_line(ctx, GPoint(origin.x + ICON_SIZE - 2, origin.y + 3),
                     GPoint(origin.x + 6, origin.y + 7));
  graphics_context_set_stroke_color(ctx, s_foreground_color);
}

static void prv_draw_info_icon(GContext *ctx, InfoIcon icon, GPoint origin) {
  switch (icon) {
    case InfoIconSteps:
      prv_draw_steps_icon(ctx, origin);
      break;
    case InfoIconHeart:
      prv_draw_heart_icon(ctx, origin);
      break;
    case InfoIconSunrise:
      prv_draw_sun_icon(ctx, origin, true);
      break;
    case InfoIconSunset:
      prv_draw_sun_icon(ctx, origin, false);
      break;
    case InfoIconNotification:
      prv_draw_notification_icon(ctx, origin);
      break;
  }
}

static void prv_draw_info_cell(GContext *ctx, GRect cell, InfoIcon icon,
                               const char *label, const char *value) {
  const int value_width = cell.size.w - INFO_VALUE_X_OFFSET;
  GFont font = s_info_font_large;
  const GSize large_text_size = graphics_text_layout_get_content_size(
      value, font, GRect(0, 0, 200, cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  if (large_text_size.w > value_width) {
    font = s_info_font;
  }
  prv_draw_pixel_text(ctx, label, GPoint(cell.origin.x, cell.origin.y + LABEL_Y),
                      s_foreground_color);
  // Every icon uses y+10 as its lowest ink row. Its bottom stays aligned with
  // the visible baseline of the adjacent status value.
  const GPoint icon_origin = GPoint(cell.origin.x, cell.origin.y + ICON_Y);
  prv_draw_info_icon(ctx, icon, icon_origin);
  graphics_context_set_text_color(ctx, s_foreground_color);
  graphics_draw_text(ctx, value, font,
                     GRect(cell.origin.x + INFO_VALUE_X_OFFSET,
                           cell.origin.y + VALUE_Y, value_width,
                           cell.size.h - VALUE_Y),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void prv_draw_header_notifications(GContext *ctx, GRect cell, int date_x) {
  char count[5] = "--";
  if (s_notification_count != NOTIFICATION_COUNT_UNAVAILABLE) {
    const uint8_t notification_count = (uint8_t)s_notification_count;
    snprintf(count, sizeof(count), "%u%s", (unsigned int)notification_count,
             notification_count == NOTIFICATION_COUNT_LIMIT ? "+" : "");
  }
  cell.size.w = date_x - cell.origin.x - CELL_GAP;
  prv_draw_info_cell(ctx, cell, InfoIconNotification, "MSG", count);
}

static void prv_draw_header_battery(GContext *ctx, GRect cell) {
  char percent[5];
  snprintf(percent, sizeof(percent), "%u%%", (unsigned int)s_battery_percent);
  const GSize text_size = graphics_text_layout_get_content_size(
      percent, s_header_font, GRect(0, 0, 70, cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  prv_draw_pixel_text(ctx, "BAT", GPoint(cell.origin.x, cell.origin.y + LABEL_Y),
                      s_foreground_color);
  prv_draw_battery_icon(ctx, GRect(cell.origin.x, cell.origin.y + ICON_Y + 1, 16, 10),
                       s_foreground_color);
  graphics_context_set_text_color(ctx, s_foreground_color);
  graphics_draw_text(ctx, percent, s_header_font,
                     GRect(cell.origin.x + INFO_VALUE_X_OFFSET, cell.origin.y + VALUE_Y,
                           text_size.w + 2, text_size.h + 2),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void prv_draw_calendar_icon(GContext *ctx, GPoint origin) {
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(origin.x, origin.y + 2, ICON_SIZE, 9), 0, GCornerNone);
  for (int x = 2; x <= 8; x += 6) {
    graphics_fill_rect(ctx, GRect(origin.x + x, origin.y, 2, 2), 0, GCornerNone);
  }
  // A single divider stays legible at the same size as the envelope.
  graphics_context_set_fill_color(ctx, s_background_color);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 4, ICON_SIZE - 2, 1),
                     0, GCornerNone);
}

// The origin is the first column after the preceding digit's ink.
static void prv_draw_date_separator(GContext *ctx, char separator, GPoint origin) {
  const int left = origin.x + 1;
  const int top = origin.y + DATE_INK_TOP;
  switch (separator) {
    case '/':
      // A two pixel stroke keeps the slash as heavy as the bold digits. Dividing
      // by the full height gives every step a similar number of rows, so no
      // single pixel sticks out at the top.
      for (int row = 0; row < DATE_INK_HEIGHT; ++row) {
        const int x = (DATE_INK_HEIGHT - 1 - row) * (DATE_SLASH_WIDTH - 1) / DATE_INK_HEIGHT;
        graphics_fill_rect(ctx, GRect(left + x, top + row, 2, 1), 0, GCornerNone);
      }
      break;
    case '-':
      graphics_fill_rect(ctx, GRect(left, top + DATE_INK_HEIGHT / 2 - 1, DATE_DASH_WIDTH, 2),
                         0, GCornerNone);
      break;
  }
}

static int prv_header_text_width(const char *text, size_t length) {
  char prefix[sizeof(s_date_buffer)];
  const size_t count = length < sizeof(prefix) - 1 ? length : sizeof(prefix) - 1;
  memcpy(prefix, text, count);
  prefix[count] = '\0';
  return graphics_text_layout_get_content_size(prefix, s_header_font,
                                               GRect(0, 0, 200, STATUS_HEIGHT),
                                               GTextOverflowModeFill, GTextAlignmentLeft).w;
}

// Gothic draws slashes and dashes much wider than dots. Every format therefore
// keeps the digit positions of the dotted date and only draws its own
// separator shape in the space a dot would take.
static void prv_draw_date(GContext *ctx, GRect box) {
  graphics_context_set_text_color(ctx, s_foreground_color);
  graphics_context_set_fill_color(ctx, s_foreground_color);
  const char separator = s_date_buffer[2];
  if (separator == '.' || strlen(s_date_buffer) != 8) {
    graphics_draw_text(ctx, s_date_buffer, s_header_font, box,
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    return;
  }
  char dotted[sizeof(s_date_buffer)];
  memcpy(dotted, s_date_buffer, sizeof(dotted));
  dotted[2] = '.';
  dotted[5] = '.';
  int previous_end = 0;
  for (size_t index = 0; index < 8; index += 3) {
    const char pair[] = {dotted[index], dotted[index + 1], '\0'};
    const int shift = (int)(index / 3) * DATE_SEPARATOR_EXTRA;
    const int end = prv_header_text_width(dotted, index + 2) + shift;
    const int start = end - prv_header_text_width(pair, 2);
    graphics_draw_text(ctx, pair, s_header_font,
                       GRect(box.origin.x + start, box.origin.y, box.size.w - start, box.size.h),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    if (index > 0) {
      prv_draw_date_separator(ctx, separator, GPoint(box.origin.x + previous_end, box.origin.y));
    }
    previous_end = end;
  }
}

static void prv_draw_header(GContext *ctx, int width) {
  const GRect header_cell = GRect(CONTENT_MARGIN, OUTER_MARGIN + 1,
                                  width - 2 * CONTENT_MARGIN, STATUS_HEIGHT);
  const int date_x = width / 2 + CELL_GAP / 2;
  if (s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS) {
    prv_draw_header_battery(ctx, header_cell);
  } else {
    prv_draw_header_notifications(ctx, header_cell, date_x);
  }
  prv_draw_pixel_text(ctx, s_weekday,
                      GPoint(date_x, header_cell.origin.y + LABEL_Y), s_foreground_color);
  prv_draw_calendar_icon(ctx, GPoint(date_x, header_cell.origin.y + ICON_Y));
  const int value_x = date_x + DATE_VALUE_X_OFFSET;
  prv_draw_date(ctx, GRect(value_x, header_cell.origin.y + VALUE_Y,
                           width - OUTER_MARGIN - 1 - value_x, STATUS_HEIGHT));
}

static void prv_draw_time(GContext *ctx, GRect area) {
  // Use the 80px raster bounds to centre the visible digits even when 1 leads.
  // The right and bottom edges are exclusive.
  static const struct {
    uint8_t width;
    uint8_t right;
    uint8_t top;
    uint8_t bottom;
  } ink[10] = {
    {40, 52, 16, 97}, {8, 52, 20, 93}, {40, 52, 16, 97},
    {38, 53, 16, 97}, {40, 52, 20, 93}, {40, 52, 16, 97},
    {40, 52, 16, 97}, {38, 53, 16, 93}, {40, 52, 16, 97},
    {40, 52, 16, 97},
  };

  const int pair_width = TIME_DIGIT_PITCH + TIME_DIGIT_WIDTH;
  const int colon_x = pair_width + COLON_GAP;
  const int minutes_x = colon_x + COLON_SIZE + COLON_GAP;
  const int digit_slots[] = {0, TIME_DIGIT_PITCH, minutes_x,
                             minutes_x + TIME_DIGIT_PITCH};
  const int first_digit = s_time_buffer[0] - '0';
  const int minute_tens = s_time_buffer[2] - '0';
  const int leading_space = TIME_DIGIT_WIDTH - ink[first_digit].width;
  const int visible_width = minutes_x + pair_width - leading_space;
  const int x = area.origin.x + (area.size.w - visible_width) / 2 - leading_space;
  // A narrow minute digit leaves more space before its ink within the slot.
  const int dot_x = x + colon_x + (TIME_DIGIT_WIDTH - ink[minute_tens].width) / 2;

  int top = ink[first_digit].top;
  int bottom = ink[first_digit].bottom;
  for (size_t i = 1; i < ARRAY_LENGTH(digit_slots); ++i) {
    const int digit = s_time_buffer[i] - '0';
    if (ink[digit].top < top) {
      top = ink[digit].top;
    }
    if (ink[digit].bottom > bottom) {
      bottom = ink[digit].bottom;
    }
  }
  const int visible_height = bottom - top;
  const int text_y = area.origin.y + (area.size.h - visible_height) / 2 - top;
  const int dot_y = text_y + top + (visible_height - COLON_SIZE) / 2;

  graphics_context_set_text_color(ctx, s_foreground_color);
  for (size_t i = 0; i < ARRAY_LENGTH(digit_slots); ++i) {
    const char glyph[] = {s_time_buffer[i], '\0'};
    const int digit = glyph[0] - '0';
    const int glyph_x = x + digit_slots[i] + TIME_DIGIT_WIDTH - ink[digit].right;
    graphics_draw_text(ctx, glyph, s_time_font,
                       GRect(glyph_x, text_y, 70, 110),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(dot_x, dot_y - COLON_DOT_OFFSET,
                                COLON_SIZE, COLON_SIZE), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(dot_x, dot_y + COLON_DOT_OFFSET,
                                COLON_SIZE, COLON_SIZE), 0, GCornerNone);
}

static void prv_draw_time_indicators(GContext *ctx, int width) {
  if (!(s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS)) {
    const bool low_battery = s_battery_percent < LOW_BATTERY_PERCENT;
    prv_draw_battery_icon(ctx, GRect(CONTENT_MARGIN, TIME_INDICATOR_Y,
                                    BATTERY_BODY_WIDTH, TIME_INDICATOR_HEIGHT),
                         low_battery ? GColorRed : s_foreground_color);
  }

  const char *indicator = s_ampm_buffer[0] == '\0' ? "24H" : s_ampm_buffer;
  const int indicator_width = prv_pixel_text_width(indicator) + 2 * TIME_INDICATOR_PADDING;
  const int indicator_x = width - CONTENT_MARGIN - indicator_width;
  graphics_context_set_fill_color(ctx, s_foreground_color);
  graphics_fill_rect(ctx, GRect(indicator_x, TIME_INDICATOR_Y, indicator_width,
                                TIME_INDICATOR_HEIGHT),
                     0, GCornerNone);
  prv_draw_pixel_text(ctx, indicator,
                      GPoint(indicator_x + TIME_INDICATOR_PADDING,
                             TIME_INDICATOR_Y + TIME_INDICATOR_PADDING), s_background_color);
}

static void prv_canvas_update_proc(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const int width = bounds.size.w;
  const int height = bounds.size.h;
  const int content_width = width - 2 * CONTENT_MARGIN;
  const int cell_width = (content_width - CELL_GAP) / 2;
  const int second_info_y = height - OUTER_MARGIN - 1 - STATUS_HEIGHT;
  const int first_info_y = second_info_y - 1 - STATUS_HEIGHT;
  const int time_top = TIME_INDICATOR_Y + TIME_INDICATOR_HEIGHT;
  const int time_bottom = first_info_y - 1;
  const GRect time_area = GRect(CONTENT_MARGIN, time_top, content_width,
                                time_bottom - time_top);

  graphics_context_set_fill_color(ctx, s_background_color);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_stroke_color(ctx, s_foreground_color);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_antialiased(ctx, false);
  graphics_draw_round_rect(ctx, GRect(OUTER_MARGIN, OUTER_MARGIN,
                                width - 2 * OUTER_MARGIN,
                                height - 2 * OUTER_MARGIN), FRAME_RADIUS);
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, HEADER_SEPARATOR_Y),
                     GPoint(width - OUTER_MARGIN - 1, HEADER_SEPARATOR_Y));
  graphics_draw_line(ctx, GPoint(width / 2, OUTER_MARGIN),
                     GPoint(width / 2, HEADER_SEPARATOR_Y));
  // Each shared boundary is drawn once, using the outer frame's coordinates.
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, first_info_y - 1),
                     GPoint(width - OUTER_MARGIN - 1, first_info_y - 1));
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, second_info_y - 1),
                     GPoint(width - OUTER_MARGIN - 1, second_info_y - 1));
  graphics_draw_line(ctx, GPoint(width / 2, first_info_y - 1),
                     GPoint(width / 2, height - OUTER_MARGIN - 1));

  prv_draw_header(ctx, width);
  prv_draw_time(ctx, time_area);
  prv_draw_time_indicators(ctx, width);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN, first_info_y,
                           cell_width, INFO_HEIGHT),
                     InfoIconSteps, "STEP", s_steps_buffer);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN + cell_width + CELL_GAP,
                           first_info_y, cell_width, INFO_HEIGHT),
                     InfoIconHeart, "BPM", s_heart_buffer);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN, second_info_y,
                           cell_width, INFO_HEIGHT),
                     InfoIconSunrise, "RISE", s_sunrise_buffer);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN + cell_width + CELL_GAP,
                           second_info_y, cell_width, INFO_HEIGHT),
                     InfoIconSunset, "SET", s_sunset_buffer);
}

static bool prv_is_sun_down(void) {
  const time_t now = time(NULL);
  const struct tm *local_time = localtime(&now);
  const SunDay *day = local_time ? prv_sun_day_for_date(prv_date_code(local_time)) : NULL;
  if (!day || day->sunrise < 0 || day->sunset < 0 || day->sunrise == day->sunset) {
    return false;
  }
  const int minutes = local_time->tm_hour * 60 + local_time->tm_min;
  if (day->sunrise < day->sunset) {
    return minutes >= day->sunset || minutes < day->sunrise;
  }
  // The selected time zone can put local daylight on both sides of midnight.
  return minutes >= day->sunset && minutes < day->sunrise;
}

static bool prv_is_dark_theme(void) {
  switch (s_display_settings.options & DISPLAY_THEME_MASK) {
    case DISPLAY_DARK_THEME:
      return true;
    case DISPLAY_QUIET_TIME_THEME:
      return quiet_time_is_active();
    case DISPLAY_SUNSET_THEME:
      return prv_is_sun_down();
    default:
      return false;
  }
}

static void prv_apply_theme(void) {
  const bool dark = prv_is_dark_theme();
  const GColor background = dark ? GColorBlack : GColorWhite;
  if (s_background_color.argb == background.argb) {
    return;
  }
  s_foreground_color = dark ? GColorWhite : GColorBlack;
  s_background_color = background;
  window_set_background_color(s_main_window, s_background_color);
  prv_mark_dirty();
}

static void prv_apply_backlight(void) {
  if (s_has_focus && !s_area_obstructed && (s_display_settings.options & BACKLIGHT_ENABLED)) {
    light_set_color_rgb888(s_display_settings.options & BACKLIGHT_COLOR_MASK);
  } else {
    light_set_system_color();
  }
}

static void prv_send_display_state(void) {
  if (s_outbox_busy || (s_backlight_reply_id == 0 && !s_notification_setting_pending)) {
    return;
  }
  DictionaryIterator *iterator;
  if (app_message_outbox_begin(&iterator) != APP_MSG_OK) {
    return;
  }
  if (s_backlight_reply_id != 0) {
    dict_write_uint32(iterator, MESSAGE_KEY_BACKLIGHT_REQUEST_ID, s_backlight_reply_id);
    dict_write_uint32(iterator, MESSAGE_KEY_BACKLIGHT_SETTING, s_display_settings.options);
    dict_write_uint32(iterator, MESSAGE_KEY_BACKLIGHT_CUSTOM_COLOR, s_display_settings.custom_color);
    dict_write_uint8(iterator, MESSAGE_KEY_BACKLIGHT_STATUS, s_backlight_reply_status);
    const uint8_t dark_modes = (quiet_time_is_active() ? DARK_DURING_QUIET_TIME : 0) |
        (prv_is_sun_down() ? DARK_WHILE_SUN_DOWN : 0);
    dict_write_uint8(iterator, MESSAGE_KEY_DISPLAY_DARK_MODES, dark_modes);
  }
  if (s_notification_setting_pending) {
    dict_write_uint8(iterator, MESSAGE_KEY_NOTIFICATION_ENABLED,
                     !(s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS));
  }
  if (app_message_outbox_send() == APP_MSG_OK) {
    s_outbox_busy = true;
    s_notification_setting_pending = false;
  }
  s_backlight_reply_id = 0;
}

static bool prv_is_32bit_integer_tuple(const Tuple *tuple) {
  return tuple && tuple->length == sizeof(uint32_t) &&
      (tuple->type == TUPLE_INT || tuple->type == TUPLE_UINT);
}

static bool prv_is_sun_value_tuple(const Tuple *tuple) {
  return prv_is_32bit_integer_tuple(tuple) &&
      (tuple->type == TUPLE_INT || tuple->value->uint32 <= INT32_MAX);
}

static bool prv_valid_display_settings(DisplaySettings settings) {
  return settings.options <= DISPLAY_SETTINGS_MASK &&
      (settings.options & DISPLAY_DATE_FORMAT_MASK) <
          ((uint32_t)DateFormatCount << DISPLAY_DATE_FORMAT_SHIFT) &&
      settings.custom_color <= BACKLIGHT_COLOR_MASK &&
      ((settings.options & BACKLIGHT_PRESET_SELECTED) ||
       (settings.options & BACKLIGHT_COLOR_MASK) == settings.custom_color);
}

static BacklightStatus prv_set_display_settings(const Tuple *options, const Tuple *custom_color) {
  if (!prv_is_32bit_integer_tuple(options) ||
      (custom_color && !prv_is_32bit_integer_tuple(custom_color))) {
    return BacklightStatusInvalid;
  }
  const DisplaySettings settings = {
    .options = options->value->uint32,
    .custom_color = custom_color ? custom_color->value->uint32 :
        options->value->uint32 & BACKLIGHT_COLOR_MASK,
  };
  if (!prv_valid_display_settings(settings)) {
    return BacklightStatusInvalid;
  }
  const uint32_t changes = s_display_settings.options ^ settings.options;
  if (!changes && s_display_settings.custom_color == settings.custom_color) {
    return BacklightStatusOk;
  }
  if (persist_write_data(PERSIST_KEY_DISPLAY, &settings, sizeof(settings)) != sizeof(settings)) {
    return BacklightStatusStorageError;
  }
  s_display_settings = settings;
  if (changes & DISPLAY_THEME_MASK) {
    prv_apply_theme();
  }
  if (changes & DISPLAY_HIDE_NOTIFICATIONS) {
    s_notification_count = NOTIFICATION_COUNT_UNAVAILABLE;
    s_notification_setting_pending = true;
    prv_mark_dirty();
  }
  if (changes & (BACKLIGHT_ENABLED | BACKLIGHT_COLOR_MASK)) {
    prv_apply_backlight();
  }
  if (changes & DISPLAY_DATE_FORMAT_MASK) {
    const time_t now = time(NULL);
    const struct tm *local_time = localtime(&now);
    if (local_time) {
      prv_update_clock_state(local_time);
    }
    prv_mark_dirty();
  }
  return BacklightStatusOk;
}

static void prv_handle_backlight_request(DictionaryIterator *iterator, const Tuple *request) {
  if (!prv_is_32bit_integer_tuple(request) || request->value->uint32 == 0) {
    return;
  }
  const Tuple *options = dict_find(iterator, MESSAGE_KEY_BACKLIGHT_SETTING);
  const Tuple *custom_color = dict_find(iterator, MESSAGE_KEY_BACKLIGHT_CUSTOM_COLOR);
  s_backlight_reply_status = options ? prv_set_display_settings(options, custom_color) : BacklightStatusOk;
  s_backlight_reply_id = request->value->uint32;
  prv_send_display_state();
}

typedef enum {
  SunRequestTick,
  SunRequestReconnect,
  SunRequestJsReady
} SunRequestReason;

static void prv_request_sun_times(SunRequestReason reason) {
  if (s_outbox_busy || s_current_date == 0 ||
      s_sun_days[0].date == s_current_date ||
      (reason == SunRequestTick && !connection_service_peek_pebble_app_connection())) {
    return;
  }
  const time_t now = time(NULL);
  const bool first_today = s_last_sun_request_date != s_current_date;
  const time_t elapsed = now - s_last_sun_request_time;
  // A freshly started phone script has missed any earlier request. Reconnects
  // still wait a little, because an unstable Bluetooth link would otherwise
  // start a location lookup on the phone after every reconnect.
  const time_t min_delay = reason == SunRequestJsReady ? 0 :
      reason == SunRequestReconnect ? SUN_RECONNECT_MIN_SECONDS : s_sun_retry_delay;
  if (!first_today && elapsed >= 0 && elapsed < min_delay) {
    return;
  }
  // Reconnects can trigger an early attempt without consuming the first retry.
  if (first_today) {
    s_sun_retry_delay = SUN_FIRST_RETRY_SECONDS;
  } else if (elapsed >= s_sun_retry_delay) {
    s_sun_retry_delay = SUN_LATER_RETRY_SECONDS;
  }
  s_last_sun_request_date = s_current_date;
  s_last_sun_request_time = now;

  DictionaryIterator *iterator;
  AppMessageResult result = app_message_outbox_begin(&iterator);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Sun request begin failed: %d", (int)result);
    return;
  }
  dict_write_uint8(iterator, MESSAGE_KEY_REQUEST_SUN, 1);
  result = app_message_outbox_send();
  if (result == APP_MSG_OK) {
    s_outbox_busy = true;
  } else {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Sun request send failed: %d", (int)result);
  }
}

static void prv_sync_with_phone(SunRequestReason reason) {
  prv_request_sun_times(reason);
  s_notification_setting_pending = true;
  prv_send_display_state();
}

static void prv_connection_handler(bool connected) {
  if (connected) {
    prv_sync_with_phone(SunRequestReconnect);
  } else {
    s_backlight_reply_id = 0;
    prv_update_notification_count(NOTIFICATION_COUNT_UNAVAILABLE);
  }
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  prv_update_clock_state(tick_time);
  prv_apply_theme();
  prv_update_health_state(true, true);
  prv_mark_dirty();
  prv_request_sun_times(SunRequestTick);
  if (s_notification_setting_pending && connection_service_peek_pebble_app_connection()) {
    prv_send_display_state();
  }
}

static void prv_health_handler(HealthEventType event, void *context) {
  const bool all = event == HealthEventSignificantUpdate;
  const bool update_steps = all || event == HealthEventMovementUpdate;
  const bool update_heart = all || event == HealthEventHeartRateUpdate;
  if ((update_steps || update_heart) && prv_update_health_state(update_steps, update_heart)) {
    prv_mark_dirty();
  }
}

static void prv_battery_handler(BatteryChargeState state) {
  if (prv_update_battery_state(state)) {
    prv_mark_dirty();
  }
}

static void prv_inbox_received(DictionaryIterator *iterator, void *context) {
  const Tuple *backlight_request = dict_find(iterator, MESSAGE_KEY_BACKLIGHT_REQUEST_ID);
  if (backlight_request) {
    prv_handle_backlight_request(iterator, backlight_request);
  }
  if (dict_find(iterator, MESSAGE_KEY_JS_READY)) {
    prv_sync_with_phone(SunRequestJsReady);
  }
  const Tuple *count = dict_find(iterator, MESSAGE_KEY_NOTIFICATION_COUNT);
  if (!(s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS) &&
      prv_is_32bit_integer_tuple(count)) {
    const int32_t value = count->value->int32;
    if ((value >= 0 && value <= NOTIFICATION_COUNT_LIMIT) ||
        (count->type == TUPLE_INT && value == NOTIFICATION_COUNT_UNAVAILABLE)) {
      prv_update_notification_count(value);
    }
  }
  const Tuple *sunrise_tuple = dict_find(iterator, MESSAGE_KEY_SUNRISE_MINUTES);
  const Tuple *sunset_tuple = dict_find(iterator, MESSAGE_KEY_SUNSET_MINUTES);
  const Tuple *date_tuple = dict_find(iterator, MESSAGE_KEY_SUN_DATE);
  if (!sunrise_tuple || !sunset_tuple || !date_tuple) {
    return;
  }
  if (!prv_is_sun_value_tuple(sunrise_tuple) ||
      !prv_is_sun_value_tuple(sunset_tuple) || !prv_is_sun_value_tuple(date_tuple)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun data type or size");
    return;
  }

  const int32_t sunrise = sunrise_tuple->value->int32;
  const int32_t sunset = sunset_tuple->value->int32;
  const int32_t date = date_tuple->value->int32;
  if (!prv_valid_sun_minutes(sunrise, sunset) || date <= 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun data");
    return;
  }
  if (date != s_current_date) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Sun data date differs from watch date");
    return;
  }

  SunDay days[SUN_FORECAST_DAYS] = {{date, sunrise, sunset}};
  const Tuple *forecast = dict_find(iterator, MESSAGE_KEY_SUN_FORECAST);
  if (forecast) {
    if (forecast->type != TUPLE_BYTE_ARRAY ||
        forecast->length != (SUN_FORECAST_DAYS - 1) * SUN_DAY_BYTES) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun forecast size");
      return;
    }
    for (size_t i = 1; i < SUN_FORECAST_DAYS; ++i) {
      const uint8_t *bytes = forecast->value->data + (i - 1) * SUN_DAY_BYTES;
      const uint32_t day = bytes[0] | ((uint32_t)bytes[1] << 8) |
          ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
      const int32_t rise = (bytes[4] | (bytes[5] << 8)) - 1;
      const int32_t set = (bytes[6] | (bytes[7] << 8)) - 1;
      if (day > INT32_MAX || day <= (uint32_t)days[i - 1].date ||
          !prv_valid_sun_minutes(rise, set)) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun forecast day");
        return;
      }
      days[i] = (SunDay){day, rise, set};
    }
  }
  memcpy(s_sun_days, days, sizeof(s_sun_days));
  if (persist_write_data(PERSIST_KEY_SUN_FORECAST, days, sizeof(days)) !=
      (int)sizeof(days)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not store sun forecast");
  }
  prv_refresh_sun_buffers();
  prv_apply_theme();
  prv_mark_dirty();
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "Inbox dropped: %d", (int)reason);
}

static void prv_outbox_sent(DictionaryIterator *iterator, void *context) {
  s_outbox_busy = false;
  prv_send_display_state();
}

static void prv_outbox_failed(DictionaryIterator *iterator, AppMessageResult reason,
                              void *context) {
  s_outbox_busy = false;
  APP_LOG(APP_LOG_LEVEL_WARNING, "Outbox failed: %d", (int)reason);
  const bool settings_waiting = s_backlight_reply_id != 0 || s_notification_setting_pending;
  if (iterator && dict_find(iterator, MESSAGE_KEY_NOTIFICATION_ENABLED)) {
    s_notification_setting_pending = true;
  }
  // The minute tick retries a failed setting without a continuous send loop.
  if (settings_waiting) {
    prv_send_display_state();
  }
}

static void prv_load_persisted_sun(void) {
  if (persist_read_data(PERSIST_KEY_SUN_FORECAST, s_sun_days,
                        sizeof(s_sun_days)) == (int)sizeof(s_sun_days)) {
    return;
  }
  memset(s_sun_days, 0, sizeof(s_sun_days));
  // Keep the saved times available on the day the watchface is upgraded.
  if (persist_exists(PERSIST_KEY_SUN_DATE) &&
      persist_exists(PERSIST_KEY_SUNRISE_MINUTES) &&
      persist_exists(PERSIST_KEY_SUNSET_MINUTES)) {
    const int32_t date = persist_read_int(PERSIST_KEY_SUN_DATE);
    const int32_t sunrise = persist_read_int(PERSIST_KEY_SUNRISE_MINUTES);
    const int32_t sunset = persist_read_int(PERSIST_KEY_SUNSET_MINUTES);
    if (date > 0 && prv_valid_sun_minutes(sunrise, sunset)) {
      s_sun_days[0] = (SunDay){date, sunrise, sunset};
    }
  }
}

static void prv_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(window_layer);
  s_time_font = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_FONT_DIGITAL_80));
  s_header_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_info_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_info_font_large = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_canvas_layer = layer_create(bounds);
  if (s_canvas_layer) {
    layer_set_update_proc(s_canvas_layer, prv_canvas_update_proc);
    layer_add_child(window_layer, s_canvas_layer);
  }
}

static void prv_window_unload(Window *window) {
  if (s_canvas_layer) {
    layer_destroy(s_canvas_layer);
    s_canvas_layer = NULL;
  }
  if (s_time_font) {
    fonts_unload_custom_font(s_time_font);
    s_time_font = NULL;
  }
  s_info_font = NULL;
  s_info_font_large = NULL;
  s_header_font = NULL;
}

static void prv_will_focus_handler(bool in_focus) {
  if (!in_focus) {
    s_has_focus = false;
    prv_apply_backlight();
  }
}

static void prv_did_focus_handler(bool in_focus) {
  s_has_focus = in_focus;
  if (in_focus) {
    prv_apply_theme();
  }
  prv_apply_backlight();
}

static void prv_area_will_change(GRect final_area, void *context) {
  GRect bounds = layer_get_bounds(window_get_root_layer(s_main_window));
  if (!grect_equal(&final_area, &bounds)) {
    s_area_obstructed = true;
    prv_apply_backlight();
  }
}

// Timeline Peek covers the lower rows on purpose. Moving them would break the
// fixed grid, so only the backlight tint yields to the system overlay.
static void prv_area_did_change(void *context) {
  Layer *root = window_get_root_layer(s_main_window);
  GRect bounds = layer_get_bounds(root);
  GRect area = layer_get_unobstructed_bounds(root);
  s_area_obstructed = !grect_equal(&bounds, &area);
  prv_apply_backlight();
}

static void prv_load_display_settings(void) {
  const int size = persist_get_size(PERSIST_KEY_DISPLAY);
  DisplaySettings settings;
  if (size == sizeof(uint32_t)) {
    // Older versions stored a single color, so use it as the initial custom color.
    settings.options = (uint32_t)persist_read_int(PERSIST_KEY_DISPLAY);
    settings.custom_color = settings.options & BACKLIGHT_COLOR_MASK;
  } else if (size != sizeof(settings) ||
             persist_read_data(PERSIST_KEY_DISPLAY, &settings, sizeof(settings)) != sizeof(settings)) {
    return;
  }
  if (prv_valid_display_settings(settings)) {
    s_display_settings = settings;
  }
}

static void prv_init(void) {
  prv_load_persisted_sun();
  prv_load_display_settings();
  // Upgrades from the cached-count build can still have a saved notification count.
  if (persist_exists(PERSIST_KEY_LEGACY_NOTIFICATION_CACHE)) {
    persist_delete(PERSIST_KEY_LEGACY_NOTIFICATION_CACHE);
  }
  time_t now = time(NULL);
  struct tm *local_time = localtime(&now);
  if (local_time) {
    prv_update_clock_state(local_time);
  }
  prv_update_health_state(true, true);
  prv_update_battery_state(battery_state_service_peek());

  s_main_window = window_create();
  prv_apply_theme();
  window_set_window_handlers(s_main_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload
  });
  app_focus_service_subscribe_handlers((AppFocusHandlers) {
    .will_focus = prv_will_focus_handler,
    .did_focus = prv_did_focus_handler
  });
  // The launcher starts the watchface before the opening animation finishes.
  // Set the tint now so the first frame can use it.
  s_has_focus = true;
  prv_apply_backlight();
  window_stack_push(s_main_window, true);
  // Timeline Peek can cover the face without taking its app focus.
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers) {
    .will_change = prv_area_will_change,
    .did_change = prv_area_did_change
  }, NULL);
  prv_area_did_change(NULL);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  battery_state_service_subscribe(prv_battery_handler);
#ifdef PBL_HEALTH
  s_health_subscribed = health_service_events_subscribe(prv_health_handler, NULL);
#endif
  app_message_register_inbox_received(prv_inbox_received);
  app_message_register_inbox_dropped(prv_inbox_dropped);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_register_outbox_failed(prv_outbox_failed);
  const AppMessageResult result = app_message_open(128, 64);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "AppMessage open failed: %d", (int)result);
  } else {
    connection_service_subscribe((ConnectionHandlers) {
      .pebble_app_connection_handler = prv_connection_handler
    });
  }
}

static void prv_deinit(void) {
  unobstructed_area_service_unsubscribe();
  app_focus_service_unsubscribe();
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  connection_service_unsubscribe();
#ifdef PBL_HEALTH
  if (s_health_subscribed) {
    health_service_events_unsubscribe();
  }
#endif
  app_message_deregister_callbacks();
  window_destroy(s_main_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
  return 0;
}
