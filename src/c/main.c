// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include <pebble.h>

#include <ctype.h>
#include <locale.h>
#include <string.h>

#define OUTER_MARGIN 4
#define CONTENT_MARGIN 10
#define STATUS_HEIGHT 28
#define HEADER_SEPARATOR_Y (OUTER_MARGIN + STATUS_HEIGHT + 1)
#define FIRST_INFO_Y 166
#define SECOND_INFO_Y (FIRST_INFO_Y + STATUS_HEIGHT + 1)
#define INFO_HEIGHT STATUS_HEIGHT
#define CELL_GAP 10
#define ICON_SIZE 18
#define ICON_TEXT_GAP 3
#define TIME_DIGIT_PITCH 44
#define FRAME_RADIUS 8
#define COLON_SIZE 6

#define PERSIST_KEY_SUN_DATE 1
#define PERSIST_KEY_SUNRISE_MINUTES 2
#define PERSIST_KEY_SUNSET_MINUTES 3
#define PERSIST_KEY_LAST_SUN_REQUEST 4
#define SUN_RETRY_INTERVAL_SECONDS (6 * 60 * 60)

typedef enum {
  InfoIconSteps,
  InfoIconHeart,
  InfoIconSunrise,
  InfoIconSunset
} InfoIcon;

static Window *s_main_window;
static Layer *s_canvas_layer;
static GFont s_time_font;
static GFont s_header_font;
static GFont s_info_font;
static GFont s_weekday_font;
static GFont s_ampm_font;

static char s_time_buffer[5] = "0000";
static char s_weekday_buffer[12] = "";
static char s_date_buffer[10] = "--.--.--";
static char s_ampm_buffer[8] = "";
static char s_steps_buffer[12] = "--";
static char s_heart_buffer[12] = "--";
static char s_sunrise_buffer[8] = "--:--";
static char s_sunset_buffer[8] = "--:--";
static char s_battery_buffer[6] = "--%";

static int32_t s_sun_date;
static int32_t s_sunrise_minutes = -1;
static int32_t s_sunset_minutes = -1;
static int32_t s_current_date;
static time_t s_last_sun_request_time;
static uint8_t s_battery_percent;
static bool s_health_subscribed;
static bool s_outbox_busy;

static void prv_mark_dirty(void) {
  if (s_canvas_layer) {
    layer_mark_dirty(s_canvas_layer);
  }
}

static int32_t prv_date_code(const struct tm *local_time) {
  return (local_time->tm_year + 1900) * 10000 +
      (local_time->tm_mon + 1) * 100 + local_time->tm_mday;
}

static void prv_uppercase_ascii(char *text) {
  for (size_t i = 0; text[i] != '\0'; ++i) {
    const unsigned char value = (unsigned char)text[i];
    if (value < 128) {
      text[i] = (char)toupper(value);
    }
  }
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

static void prv_refresh_sun_buffers(void) {
  const bool current_and_valid = s_sun_date == s_current_date &&
      s_sunrise_minutes >= 0 && s_sunrise_minutes < 24 * 60 &&
      s_sunset_minutes >= 0 && s_sunset_minutes < 24 * 60;
  if (current_and_valid) {
    prv_format_sun_time(s_sunrise_buffer, sizeof(s_sunrise_buffer),
                        s_sunrise_minutes);
    prv_format_sun_time(s_sunset_buffer, sizeof(s_sunset_buffer),
                        s_sunset_minutes);
  } else {
    snprintf(s_sunrise_buffer, sizeof(s_sunrise_buffer), "--:--");
    snprintf(s_sunset_buffer, sizeof(s_sunset_buffer), "--:--");
  }
}

static bool prv_has_sun_result_for_current_date(void) {
  if (s_sun_date != s_current_date) {
    return false;
  }
  const bool has_times = s_sunrise_minutes >= 0 &&
      s_sunrise_minutes < 24 * 60 && s_sunset_minutes >= 0 &&
      s_sunset_minutes < 24 * 60;
  const bool has_no_events = s_sunrise_minutes == -1 &&
      s_sunset_minutes == -1;
  return has_times || has_no_events;
}

static void prv_update_clock_state(const struct tm *local_time) {
  int hour = local_time->tm_hour;
  if (!clock_is_24h_style()) {
    hour %= 12;
    if (hour == 0) {
      hour = 12;
    }
    strftime(s_ampm_buffer, sizeof(s_ampm_buffer), "%p", local_time);
    prv_uppercase_ascii(s_ampm_buffer);
  } else {
    s_ampm_buffer[0] = '\0';
  }

  snprintf(s_time_buffer, sizeof(s_time_buffer), "%02d%02d", hour,
           local_time->tm_min);
  if (strftime(s_weekday_buffer, sizeof(s_weekday_buffer), "%a", local_time) == 0) {
    s_weekday_buffer[0] = '\0';
  }
  prv_uppercase_ascii(s_weekday_buffer);
  if (strftime(s_date_buffer, sizeof(s_date_buffer), "%d.%m.%y", local_time) == 0) {
    snprintf(s_date_buffer, sizeof(s_date_buffer), "--.--.--");
  }
  s_current_date = prv_date_code(local_time);
  prv_refresh_sun_buffers();
}

static void prv_update_battery_state(BatteryChargeState state) {
  s_battery_percent = state.charge_percent > 100 ? 100 : state.charge_percent;
  snprintf(s_battery_buffer, sizeof(s_battery_buffer), "%u%%",
           (unsigned int)s_battery_percent);
}

static void prv_update_health_state(void) {
  snprintf(s_steps_buffer, sizeof(s_steps_buffer), "--");
  snprintf(s_heart_buffer, sizeof(s_heart_buffer), "--");
#ifdef PBL_HEALTH
  const time_t now = time(NULL);
  const time_t today = time_start_of_today();
  const HealthServiceAccessibilityMask steps_access =
      health_service_metric_accessible(HealthMetricStepCount, today, now);
  if ((steps_access & HealthServiceAccessibilityMaskAvailable) != 0) {
    const int32_t steps = health_service_sum_today(HealthMetricStepCount);
    snprintf(s_steps_buffer, sizeof(s_steps_buffer), "%ld", (long)steps);
  }

  const HealthServiceAccessibilityMask heart_access =
      health_service_metric_accessible(HealthMetricHeartRateBPM, now, now);
  const int32_t heart_rate =
      health_service_peek_current_value(HealthMetricHeartRateBPM);
  if ((heart_access & HealthServiceAccessibilityMaskAvailable) != 0 &&
      heart_rate > 0) {
    snprintf(s_heart_buffer, sizeof(s_heart_buffer), "%ld", (long)heart_rate);
  }
#endif
}

static int prv_text_y(GRect cell, GSize size, int optical_offset) {
  return cell.origin.y + (cell.size.h - size.h) / 2 + optical_offset;
}

static void prv_draw_battery_icon(GContext *ctx, GPoint origin) {
  const GRect body = GRect(origin.x, origin.y, 16, 10);
  const GRect interior = GRect(origin.x + 2, origin.y + 2, 12, 6);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_rect(ctx, body);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(origin.x + 16, origin.y + 3, 2, 4), 0,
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
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 7, 4, 6), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 5, origin.y + 9, 5, 4), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 9, origin.y + 10, 5, 3), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 13, origin.y + 9, 4, 4), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 13, 16, 3), 0,
                     GCornerNone);
}

static void prv_draw_heart_icon(GContext *ctx, GPoint origin) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(origin.x + 3, origin.y + 2, 4, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 11, origin.y + 2, 4, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 4, 16, 5), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 3, origin.y + 9, 12, 3), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 5, origin.y + 12, 8, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 7, origin.y + 14, 4, 2), 0,
                     GCornerNone);
}

static void prv_draw_sun_icon(GContext *ctx, GPoint origin, bool sunrise) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(origin.x + 9, origin.y + 8, 4, 2), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 7, origin.y + 10, 8, 4), 0,
                     GCornerNone);
  graphics_fill_rect(ctx, GRect(origin.x + 5, origin.y + 14, 12, 2), 0,
                     GCornerNone);
  if (sunrise) {
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y, 2, 2), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 2, 4, 2), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 4, 2, 7), 0,
                       GCornerNone);
  } else {
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y, 2, 7), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 1, origin.y + 7, 4, 2), 0,
                       GCornerNone);
    graphics_fill_rect(ctx, GRect(origin.x + 2, origin.y + 9, 2, 2), 0,
                       GCornerNone);
  }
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
  }
}

static void prv_draw_info_cell(GContext *ctx, GRect cell, InfoIcon icon,
                               const char *value, bool align_right) {
  GFont font = s_info_font;
  const GSize text_size = graphics_text_layout_get_content_size(
      value, font, GRect(0, 0, cell.size.w, cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  const int group_width = ICON_SIZE + ICON_TEXT_GAP + text_size.w;
  int group_x = align_right ? cell.origin.x + cell.size.w - group_width :
      cell.origin.x;
  if (group_x < cell.origin.x) {
    group_x = cell.origin.x;
  }
  const GPoint icon_origin = GPoint(group_x,
      cell.origin.y + (cell.size.h - ICON_SIZE) / 2);
  prv_draw_info_icon(ctx, icon, icon_origin);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, value, font,
                     GRect(group_x + ICON_SIZE + ICON_TEXT_GAP,
                           prv_text_y(cell, text_size, -2),
                           cell.size.w - ICON_SIZE - ICON_TEXT_GAP,
                           text_size.h + 2),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void prv_draw_header(GContext *ctx, int width) {
  const GRect header_cell = GRect(CONTENT_MARGIN, OUTER_MARGIN + 1,
                                  width - 2 * CONTENT_MARGIN, STATUS_HEIGHT);
  const GSize battery_size = graphics_text_layout_get_content_size(
      s_battery_buffer, s_header_font, GRect(0, 0, 70, header_cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  const int battery_y = header_cell.origin.y +
      (header_cell.size.h - 10) / 2;
  prv_draw_battery_icon(ctx, GPoint(header_cell.origin.x, battery_y));
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, s_battery_buffer, s_header_font,
                     GRect(header_cell.origin.x + 22,
                           prv_text_y(header_cell, battery_size, -2),
                           battery_size.w + 2, battery_size.h + 2),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);

  const GSize weekday_size = graphics_text_layout_get_content_size(
      s_weekday_buffer, s_weekday_font, GRect(0, 0, 50, header_cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  const GSize date_size = graphics_text_layout_get_content_size(
      s_date_buffer, s_header_font, GRect(0, 0, 90, header_cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  const int date_group_width = weekday_size.w + 4 + date_size.w;
  const int date_x = header_cell.origin.x + header_cell.size.w - date_group_width;
  graphics_draw_text(ctx, s_weekday_buffer, s_weekday_font,
                     GRect(date_x, prv_text_y(header_cell, weekday_size, -2),
                           weekday_size.w + 2, weekday_size.h + 2),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  graphics_draw_text(ctx, s_date_buffer, s_header_font,
                     GRect(date_x + weekday_size.w + 4,
                           prv_text_y(header_cell, date_size, -2),
                           date_size.w + 2, date_size.h + 2),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void prv_draw_time(GContext *ctx, int width) {
  // Pack the visible segments instead of using the font's wide 58px advance.
  // The largest four-digit combination occupies 181px including bold overdraw.
  const int digit_origins[4] = {0, TIME_DIGIT_PITCH, 98, 98 + TIME_DIGIT_PITCH};
  const int colon_origin = 96;
  char glyph[2] = {'\0', '\0'};

  // This font deliberately keeps every digit on the same advance width, but
  // the visible strokes of “1” occupy only its right edge. Center the ink,
  // rather than the invisible advance boxes, so every displayed time looks
  // balanced. Values are the unchanged font's monochrome 72px raster extents.
  static const uint8_t ink_left[10] = {10, 39, 11, 13, 10, 10, 10, 14, 10, 10};
  static const uint8_t ink_right[10] = {47, 47, 48, 47, 47, 47, 47, 48, 47, 47};
  const int first_digit = s_time_buffer[0] - '0';
  const int last_digit = s_time_buffer[3] - '0';
  const int visible_left = ink_left[first_digit];
  const int visible_right = digit_origins[3] + ink_right[last_digit];
  // A second pass one pixel to the right strengthens the existing segments.
  const int visible_width = visible_right - visible_left + 1;
  const int x = (width - visible_width) / 2 - visible_left;
  // The 72px raster occupies y+14 through y+86 for full-height digits.
  // y=49 therefore centers that visible 73px area at y=99, the exact center
  // of the time field between the header line (33) and info line (165).
  const int text_y = 49;
  graphics_context_set_text_color(ctx, GColorBlack);
  for (int i = 0; i < 4; ++i) {
    glyph[0] = s_time_buffer[i];
    graphics_draw_text(ctx, glyph, s_time_font,
                       GRect(x + digit_origins[i], text_y,
                             60, 96),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    graphics_draw_text(ctx, glyph, s_time_font,
                       GRect(x + digit_origins[i] + 1, text_y,
                             60, 96),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    if (i == 1) {
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, GRect(x + colon_origin, 79,
                                    COLON_SIZE, COLON_SIZE), 0,
                         GCornerNone);
      graphics_fill_rect(ctx, GRect(x + colon_origin, 113,
                                    COLON_SIZE, COLON_SIZE), 0,
                         GCornerNone);
    }
  }

  if (s_ampm_buffer[0] != '\0') {
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, s_ampm_buffer, s_ampm_font,
                       GRect(width - 37, HEADER_SEPARATOR_Y + 5, 28, 18),
                       GTextOverflowModeFill, GTextAlignmentRight, NULL);
  }
}

static void prv_canvas_update_proc(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const int width = bounds.size.w;
  const int height = bounds.size.h;
  const int content_width = width - 2 * CONTENT_MARGIN;
  const int cell_width = (content_width - CELL_GAP) / 2;

  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_antialiased(ctx, false);
  graphics_draw_round_rect(ctx, GRect(OUTER_MARGIN, OUTER_MARGIN,
                                width - 2 * OUTER_MARGIN,
                                height - 2 * OUTER_MARGIN), FRAME_RADIUS);
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, HEADER_SEPARATOR_Y),
                     GPoint(width - OUTER_MARGIN - 1, HEADER_SEPARATOR_Y));
  // Each shared boundary is drawn once, using the outer frame's coordinates.
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, FIRST_INFO_Y - 1),
                     GPoint(width - OUTER_MARGIN - 1, FIRST_INFO_Y - 1));
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, SECOND_INFO_Y - 1),
                     GPoint(width - OUTER_MARGIN - 1, SECOND_INFO_Y - 1));
  graphics_draw_line(ctx, GPoint(width / 2, FIRST_INFO_Y - 1),
                     GPoint(width / 2, height - OUTER_MARGIN - 1));

  prv_draw_header(ctx, width);
  prv_draw_time(ctx, width);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN, FIRST_INFO_Y,
                           cell_width, INFO_HEIGHT),
                     InfoIconSteps, s_steps_buffer, false);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN + cell_width + CELL_GAP,
                           FIRST_INFO_Y, cell_width, INFO_HEIGHT),
                     InfoIconHeart, s_heart_buffer, true);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN, SECOND_INFO_Y,
                           cell_width, INFO_HEIGHT),
                     InfoIconSunrise, s_sunrise_buffer, false);
  prv_draw_info_cell(ctx,
                     GRect(CONTENT_MARGIN + cell_width + CELL_GAP,
                           SECOND_INFO_Y, cell_width, INFO_HEIGHT),
                     InfoIconSunset, s_sunset_buffer, true);
}

static void prv_request_sun_times(void) {
  if (s_outbox_busy) {
    return;
  }
  s_last_sun_request_time = time(NULL);
  persist_write_int(PERSIST_KEY_LAST_SUN_REQUEST,
                    (int32_t)s_last_sun_request_time);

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

static bool prv_sun_retry_is_due(void) {
  if (prv_has_sun_result_for_current_date()) {
    return false;
  }
  const time_t now = time(NULL);
  return s_last_sun_request_time <= 0 || now < s_last_sun_request_time ||
      now - s_last_sun_request_time >= SUN_RETRY_INTERVAL_SECONDS;
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  const int32_t previous_date = s_current_date;
  prv_update_clock_state(tick_time);
  prv_update_health_state();
  prv_mark_dirty();
  const bool day_changed = previous_date != s_current_date;
  const bool retry_boundary = tick_time->tm_min == 0 &&
      tick_time->tm_hour % 6 == 0;
  if ((day_changed && !prv_has_sun_result_for_current_date()) ||
      (retry_boundary && prv_sun_retry_is_due())) {
    prv_request_sun_times();
  }
}

static void prv_health_handler(HealthEventType event, void *context) {
  if (event == HealthEventSignificantUpdate ||
      event == HealthEventMovementUpdate ||
      event == HealthEventHeartRateUpdate) {
    prv_update_health_state();
    prv_mark_dirty();
  }
}

static void prv_battery_handler(BatteryChargeState state) {
  prv_update_battery_state(state);
  prv_mark_dirty();
}

static void prv_inbox_received(DictionaryIterator *iterator, void *context) {
  Tuple *ready_tuple = dict_find(iterator, MESSAGE_KEY_JS_READY);
  if (ready_tuple && prv_sun_retry_is_due()) {
    prv_request_sun_times();
  }
  Tuple *sunrise_tuple = dict_find(iterator, MESSAGE_KEY_SUNRISE_MINUTES);
  Tuple *sunset_tuple = dict_find(iterator, MESSAGE_KEY_SUNSET_MINUTES);
  Tuple *date_tuple = dict_find(iterator, MESSAGE_KEY_SUN_DATE);
  if (!sunrise_tuple || !sunset_tuple || !date_tuple) {
    return;
  }

  const int32_t sunrise = sunrise_tuple->value->int32;
  const int32_t sunset = sunset_tuple->value->int32;
  const int32_t date = date_tuple->value->int32;
  const bool has_times = sunrise >= 0 && sunrise < 24 * 60 &&
      sunset >= 0 && sunset < 24 * 60;
  const bool has_no_events = sunrise == -1 && sunset == -1;
  if ((!has_times && !has_no_events) || date <= 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun data");
    return;
  }

  s_sunrise_minutes = sunrise;
  s_sunset_minutes = sunset;
  s_sun_date = date;
  persist_write_int(PERSIST_KEY_SUNRISE_MINUTES, sunrise);
  persist_write_int(PERSIST_KEY_SUNSET_MINUTES, sunset);
  persist_write_int(PERSIST_KEY_SUN_DATE, date);
  prv_refresh_sun_buffers();
  prv_mark_dirty();
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "Inbox dropped: %d", (int)reason);
}

static void prv_outbox_sent(DictionaryIterator *iterator, void *context) {
  s_outbox_busy = false;
}

static void prv_outbox_failed(DictionaryIterator *iterator, AppMessageResult reason,
                              void *context) {
  s_outbox_busy = false;
  APP_LOG(APP_LOG_LEVEL_WARNING, "Outbox failed: %d", (int)reason);
}

static void prv_load_persisted_sun(void) {
  if (persist_exists(PERSIST_KEY_SUN_DATE) &&
      persist_exists(PERSIST_KEY_SUNRISE_MINUTES) &&
      persist_exists(PERSIST_KEY_SUNSET_MINUTES)) {
    s_sun_date = persist_read_int(PERSIST_KEY_SUN_DATE);
    s_sunrise_minutes = persist_read_int(PERSIST_KEY_SUNRISE_MINUTES);
    s_sunset_minutes = persist_read_int(PERSIST_KEY_SUNSET_MINUTES);
  }
  if (persist_exists(PERSIST_KEY_LAST_SUN_REQUEST)) {
    s_last_sun_request_time =
        (time_t)persist_read_int(PERSIST_KEY_LAST_SUN_REQUEST);
  }
}

static void prv_window_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(window_layer);
  s_time_font = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_FONT_DIGITAL_72));
  s_header_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_info_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_weekday_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_ampm_font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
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
  s_header_font = NULL;
}

static void prv_init(void) {
  setlocale(LC_ALL, "");
  prv_load_persisted_sun();
  time_t now = time(NULL);
  struct tm *local_time = localtime(&now);
  if (local_time) {
    prv_update_clock_state(local_time);
  }
  prv_update_health_state();
  prv_update_battery_state(battery_state_service_peek());

  s_main_window = window_create();
  window_set_background_color(s_main_window, GColorWhite);
  window_set_window_handlers(s_main_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload
  });
  window_stack_push(s_main_window, true);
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
  }
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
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
