// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

// Keep private handlers private. The linker drops the unused watch UI and event loop.
// Every module is included here so the tests can reach its static state, so a
// new file in src/c needs a line in this list as well.
#define main watchface_main
#include "../src/c/appearance.c"
#include "../src/c/face_state.c"
#include "../src/c/icons.c"
#include "../src/c/main.c"
#include "../src/c/phone.c"
#include "../src/c/pixel_font.c"
#include "../src/c/render.c"
#include "../src/c/settings.c"
#include "../src/c/sun.c"
#include "../src/c/time_util.c"
#undef main

#define CHECK(condition) do { \
  if (!(condition)) { \
    puts(__func__); \
    puts("FAIL " #condition); \
    exit(1); \
  } \
} while (0)

static time_t now;
static struct tm today = {.tm_year = 130, .tm_mon = 4, .tm_mday = 21};
static bool quiet;
static bool connected;
static bool use_24h = true;
static GColor background;
static uint32_t backlight;

time_t time(time_t *out) { return now; }
time_t time_start_of_today(void) { return 0; }
struct tm *localtime(const time_t *instant) { return &today; }
bool clock_is_24h_style(void) { return use_24h; }
bool quiet_time_is_active(void) { return quiet; }
bool connection_service_peek_pebble_app_connection(void) { return connected; }
void window_set_background_color(Window *window, GColor color) { background = color; }
void light_set_color_rgb888(uint32_t rgb) { backlight = rgb; }
void light_set_system_color(void) { backlight = UINT32_MAX; }
void app_log(uint8_t level, const char *file, int line, const char *format, ...) {}

static unsigned redraws;
static HealthValue pulse;
static HealthValue steps;
static bool pulse_available;

void layer_mark_dirty(Layer *layer) { ++redraws; }
HealthValue health_service_sum_today(HealthMetric metric) {
  CHECK(metric == HealthMetricStepCount);
  return steps;
}

HealthServiceAccessibilityMask health_service_metric_accessible(HealthMetric metric,
                                                               time_t start, time_t end) {
  return metric == HealthMetricStepCount || pulse_available ? HealthServiceAccessibilityMaskAvailable : 0;
}

HealthValue health_service_peek_current_value(HealthMetric metric) {
  CHECK(pulse_available && metric == HealthMetricHeartRateBPM);
  return pulse;
}

static void test_heart_rate(void) {
  s_canvas_layer = (Layer *)&redraws;
  pulse = 72;
  steps = 1234;
  prv_health_handler(HealthEventSignificantUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "--") && !strcmp(s_face.steps, "1234"));

  pulse_available = true;
  steps = 5678;
  prv_health_handler(HealthEventHeartRateUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "72") && !strcmp(s_face.steps, "1234"));
  CHECK(redraws == 2);
  const unsigned before = redraws;
  prv_health_handler(HealthEventHeartRateUpdate, NULL);
  CHECK(redraws == before);

  pulse = 108;
  prv_health_handler(HealthEventMovementUpdate, NULL);
  CHECK(!strcmp(s_face.steps, "5678") && !strcmp(s_face.heart, "72"));
  prv_health_handler(HealthEventHeartRateUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "108"));
  pulse = 0;
  prv_health_handler(HealthEventHeartRateUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "--"));
  pulse = 85;
  prv_health_handler(HealthEventSignificantUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "85"));
  pulse_available = false;
  prv_health_handler(HealthEventHeartRateUpdate, NULL);
  CHECK(!strcmp(s_face.heart, "--"));
  s_canvas_layer = NULL;
  puts("PASS Heart rate changes, unavailable data and independent step updates");
}

static bool dark_at(int hour, int minute) {
  today.tm_hour = hour;
  today.tm_min = minute;
  prv_apply_theme();
  return background.argb == GColorBlack.argb;
}

static void test_themes(void) {
  s_display_settings.options = DISPLAY_QUIET_TIME_THEME;
  quiet = true;
  prv_did_focus_handler(true);
  CHECK(background.argb == GColorBlack.argb);
  quiet = false;
  prv_did_focus_handler(true);
  CHECK(background.argb == GColorWhite.argb);

  s_display_settings.options = DISPLAY_SUNSET_THEME;
  s_sun_days[0] = (SunDay){20300521, 390, 1230};
  CHECK(dark_at(6, 29) && !dark_at(6, 30));
  CHECK(!dark_at(20, 29) && dark_at(20, 30));

  // Daylight can span midnight when the manual location is in a different time zone.
  s_sun_days[0] = (SunDay){20300521, 1230, 390};
  CHECK(!dark_at(0, 0) && !dark_at(6, 29) && dark_at(6, 30));
  CHECK(dark_at(20, 29) && !dark_at(20, 30));
  s_sun_days[0] = (SunDay){20300521, -1, -1};
  CHECK(!dark_at(23, 0));
  s_sun_days[0] = (SunDay){20300520, 390, 1230};
  CHECK(!dark_at(23, 0));
  puts("PASS Quiet Time, sunrise and sunset boundaries, missing and stale forecasts");
}

static void test_clock(void) {
  s_sun_days[0] = (SunDay){20300521, 5, 725};
  use_24h = false;
  today.tm_hour = 0;
  today.tm_min = 5;
  face_state_update_clock(&today);
  CHECK(!strcmp(s_face.time, "1205") && !strcmp(s_face.ampm, "AM"));
  CHECK(!strcmp(s_face.sunrise, "12:05") && !strcmp(s_face.sunset, "12:05"));
  today.tm_hour = 12;
  face_state_update_clock(&today);
  CHECK(!strcmp(s_face.time, "1205") && !strcmp(s_face.ampm, "PM"));
  use_24h = true;
  today.tm_hour = 0;
  face_state_update_clock(&today);
  CHECK(!strcmp(s_face.time, "0005") && !s_face.ampm[0]);
  CHECK(!strcmp(s_face.sunrise, "00:05") && !strcmp(s_face.sunset, "12:05"));
  puts("PASS Midnight, noon and sun time formatting");

  static const char *const weekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  for (int day = 0; day < 7; ++day) {
    today.tm_wday = day;
    face_state_update_clock(&today);
    CHECK(!strcmp(s_face.weekday, weekdays[day]));
  }
  today.tm_wday = 7;
  face_state_update_clock(&today);
  CHECK(!strcmp(s_face.weekday, ""));
  today.tm_wday = 2;

  static const char *const dates[] = {"21.05.30", "05/21/30", "30-05-21"};
  for (uint32_t format = 0; format < ARRAY_LENGTH(dates); ++format) {
    s_display_settings.options = format << DISPLAY_DATE_FORMAT_SHIFT;
    face_state_update_clock(&today);
    CHECK(!strcmp(s_face.date, dates[format]));
  }
  s_display_settings.options = 0;
  face_state_update_clock(&today);
  puts("PASS English weekdays and date formats");
}

static int write_result;
static unsigned writes;
static DisplaySettings saved;

int persist_write_data(uint32_t key, const void *data, size_t size) {
  CHECK(key == PERSIST_KEY_DISPLAY && size == sizeof(saved));
  ++writes;
  if (write_result == (int)size) {
    memcpy(&saved, data, size);
  }
  return write_result;
}

static void test_storage(void) {
  static Tuple options = {.type = TUPLE_UINT, .length = 4,
                          .value = {{.uint32 = DISPLAY_DARK_THEME | DISPLAY_HIDE_NOTIFICATIONS |
                                              BACKLIGHT_ENABLED | 0x123456}}};
  static Tuple color = {.type = TUPLE_UINT, .length = 4, .value = {{.uint32 = 0x123456}}};
  s_display_settings = (DisplaySettings){0xABCDEF, 0xABCDEF};
  s_face.notification_count = 7;
  s_notification_setting_pending = false;
  prv_did_focus_handler(true);
  color.value->uint32 = 0xABCDEF;
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusInvalid);
  CHECK(writes == 0);
  color.value->uint32 = 0x123456;
  write_result = E_OUT_OF_STORAGE;
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusStorageError);
  write_result = sizeof(saved) - 1;
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusStorageError);
  CHECK(s_display_settings.options == 0xABCDEF && s_display_settings.custom_color == 0xABCDEF);
  CHECK(s_face.notification_count == 7 && !s_notification_setting_pending);
  CHECK(background.argb == GColorWhite.argb && backlight == UINT32_MAX);

  write_result = sizeof(saved);
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusOk);
  CHECK(saved.options == options.value->uint32 && saved.custom_color == 0x123456);
  CHECK(background.argb == GColorBlack.argb && backlight == 0x123456);
  CHECK(s_face.notification_count == NOTIFICATION_COUNT_UNAVAILABLE && s_notification_setting_pending);
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusOk);
  CHECK(writes == 3);

  // A changed date format must be visible at once, not only after the next minute.
  options.value->uint32 |= 3u << DISPLAY_DATE_FORMAT_SHIFT;
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusInvalid);
  options.value->uint32 &= ~DISPLAY_DATE_FORMAT_MASK;
  options.value->uint32 |= (uint32_t)DateFormatMonthDayYear << DISPLAY_DATE_FORMAT_SHIFT;
  CHECK(prv_set_display_settings(&options, &color) == BacklightStatusOk);
  CHECK(writes == 4 && saved.options == options.value->uint32);
  CHECK(!strcmp(s_face.date, "05/21/30"));
  puts("PASS Settings validation, storage failure, retry and duplicate writes");

  prv_will_focus_handler(false);
  CHECK(backlight == UINT32_MAX);
  prv_did_focus_handler(true);
  CHECK(backlight == 0x123456);
  puts("PASS System backlight outside the watchface and custom color on return");
}

// The two unsolicited messages each carry a single byte. Keep the last one for failure callbacks.
static Tuple outgoing = {.type = TUPLE_UINT, .length = 1, .value = {{.uint8 = 0}}};
static DictionaryIterator outbox;
static unsigned sends;

AppMessageResult app_message_outbox_begin(DictionaryIterator **iterator) {
  *iterator = &outbox;
  outbox.cursor = NULL;
  return APP_MSG_OK;
}

DictionaryResult dict_write_uint8(DictionaryIterator *iterator, uint32_t key, uint8_t value) {
  CHECK(!iterator->cursor);
  outgoing.key = key;
  outgoing.value->uint8 = value;
  iterator->cursor = &outgoing;
  return DICT_OK;
}

DictionaryResult dict_write_uint32(DictionaryIterator *iterator, uint32_t key, uint32_t value) {
  puts("FAIL Unexpected settings reply during phone synchronisation");
  exit(1);
}

Tuple *dict_find(const DictionaryIterator *iterator, uint32_t key) {
  return iterator->cursor && iterator->cursor->key == key ? iterator->cursor : NULL;
}

AppMessageResult app_message_outbox_send(void) {
  CHECK(outbox.cursor);
  ++sends;
  return APP_MSG_OK;
}

static void advance_minutes(int minutes) {
  now += minutes * 60;
  today.tm_hour += (today.tm_min + minutes) / 60;
  today.tm_min = (today.tm_min + minutes) % 60;
}

static void test_reconnect(void) {
  s_display_settings.options = 0;
  s_face.notification_count = 17;
  s_notification_setting_pending = false;
  s_sun_days[0] = (SunDay){20300520, 360, 1200};
  s_sun_days[1] = (SunDay){20300521, 361, 1201};
  today.tm_hour = 8;
  today.tm_min = 0;
  now = 8 * 3600;
  connected = false;
  prv_connection_handler(false);
  CHECK(s_face.notification_count == NOTIFICATION_COUNT_UNAVAILABLE);
  prv_tick_handler(&today, MINUTE_UNIT);
  CHECK(sends == 0 && !strcmp(s_face.sunrise, "06:01"));

  connected = true;
  prv_connection_handler(true);
  CHECK(sends == 1 && outgoing.key == MESSAGE_KEY_REQUEST_SUN && outgoing.value->uint8 == 1);
  prv_outbox_sent(&outbox, NULL);
  CHECK(sends == 2 && outgoing.key == MESSAGE_KEY_NOTIFICATION_ENABLED && outgoing.value->uint8 == 1);
  prv_outbox_failed(&outbox, APP_MSG_SEND_TIMEOUT, NULL);
  CHECK(sends == 2);
  advance_minutes(1);
  prv_tick_handler(&today, MINUTE_UNIT);
  CHECK(sends == 3 && outgoing.key == MESSAGE_KEY_NOTIFICATION_ENABLED);
  prv_outbox_sent(&outbox, NULL);

  // A reconnect shortly after a request must not start another location lookup.
  advance_minutes(1);
  connected = false;
  prv_connection_handler(false);
  connected = true;
  prv_connection_handler(true);
  CHECK(sends == 4 && outgoing.key == MESSAGE_KEY_NOTIFICATION_ENABLED);
  prv_outbox_sent(&outbox, NULL);

  // An early reconnect must not turn the first 15 minute retry into an hourly retry.
  advance_minutes(3);
  connected = false;
  prv_connection_handler(false);
  connected = true;
  prv_connection_handler(true);
  CHECK(sends == 5 && outgoing.key == MESSAGE_KEY_REQUEST_SUN);
  prv_outbox_sent(&outbox, NULL);
  CHECK(sends == 6 && outgoing.key == MESSAGE_KEY_NOTIFICATION_ENABLED);
  prv_outbox_sent(&outbox, NULL);
  for (int minutes = 1; minutes <= 75; ++minutes) {
    advance_minutes(1);
    const unsigned before = sends;
    prv_tick_handler(&today, MINUTE_UNIT);
    if (minutes == 15 || minutes == 75) {
      CHECK(sends == before + 1 && outgoing.key == MESSAGE_KEY_REQUEST_SUN);
      prv_outbox_failed(&outbox, APP_MSG_SEND_TIMEOUT, NULL);
      CHECK(sends == before + 1);
    } else {
      CHECK(sends == before);
    }
  }

  s_sun_days[0] = s_sun_days[1];
  s_display_settings.options = DISPLAY_HIDE_NOTIFICATIONS;
  advance_minutes(60);
  prv_connection_handler(true);
  CHECK(sends == 9 && outgoing.key == MESSAGE_KEY_NOTIFICATION_ENABLED && outgoing.value->uint8 == 0);
  puts("PASS Offline forecast, resync, queued notification setting and sun retry intervals");
}

// Mirrors the phone's encoding: little endian date, then sunrise and sunset plus one.
static void put_forecast_day(uint8_t *bytes, uint32_t date, int sunrise, int sunset) {
  const uint32_t values[] = {date, (uint32_t)(sunrise + 1), (uint32_t)(sunset + 1)};
  for (int byte = 0; byte < 4; ++byte) {
    bytes[byte] = (values[0] >> (8 * byte)) & 255;
  }
  for (int value = 1; value < 3; ++value) {
    bytes[2 + 2 * value] = values[value] & 255;
    bytes[3 + 2 * value] = values[value] >> 8;
  }
}

static void test_forecast_decoding(void) {
  uint8_t bytes[(SUN_FORECAST_DAYS - 1) * SUN_DAY_BYTES];
  for (int day = 1; day < SUN_FORECAST_DAYS; ++day) {
    put_forecast_day(bytes + (day - 1) * SUN_DAY_BYTES, 20301230 + day, 400 + day, 1000 + day);
  }
  // Polar night has no sun events at all.
  put_forecast_day(bytes + 2 * SUN_DAY_BYTES, 20301233, NO_SUN_EVENT, NO_SUN_EVENT);
  SunDay days[SUN_FORECAST_DAYS] = {{20301230, 400, 1000}};
  CHECK(sun_decode_forecast(bytes, days));
  CHECK(days[1].date == 20301231 && days[1].sunrise == 401 && days[1].sunset == 1001);
  CHECK(days[3].date == 20301233 && days[3].sunrise == NO_SUN_EVENT && days[3].sunset == NO_SUN_EVENT);
  CHECK(days[6].date == 20301236 && days[6].sunrise == 406 && days[6].sunset == 1006);

  // Each day has to follow its predecessor.
  put_forecast_day(bytes + 4 * SUN_DAY_BYTES, 20301234, 405, 1005);
  CHECK(!sun_decode_forecast(bytes, days));
  put_forecast_day(bytes + 4 * SUN_DAY_BYTES, 20301235, MINUTES_PER_DAY, 1005);
  CHECK(!sun_decode_forecast(bytes, days));
  put_forecast_day(bytes + 4 * SUN_DAY_BYTES, 20301235, NO_SUN_EVENT, 1005);
  CHECK(!sun_decode_forecast(bytes, days));
  puts("PASS Forecast bytes, polar days, day order and minute range");
}

static const GRect screen = {{0, 0}, {200, 228}};
static GRect unobstructed = {{0, 0}, {200, 228}};

struct Layer *window_get_root_layer(const Window *window) { return (struct Layer *)&screen; }
GRect layer_get_bounds(const Layer *layer) { return screen; }
GRect layer_get_unobstructed_bounds(const Layer *layer) { return unobstructed; }
bool grect_equal(const GRect *const a, const GRect *const b) {
  return a->origin.x == b->origin.x && a->origin.y == b->origin.y &&
      a->size.w == b->size.w && a->size.h == b->size.h;
}

static void test_timeline_peek(void) {
  const GRect peek = {{0, 0}, {200, 177}};
  s_display_settings = (DisplaySettings){BACKLIGHT_ENABLED | 0x123456, 0x123456};
  prv_did_focus_handler(true);
  prv_area_did_change(NULL);
  CHECK(backlight == 0x123456);

  // The tint yields as soon as the peek starts to slide in, not only once it is shown.
  prv_area_will_change(peek, NULL);
  CHECK(backlight == UINT32_MAX);
  unobstructed = peek;
  prv_area_did_change(NULL);
  CHECK(backlight == UINT32_MAX);

  // Regaining focus while the peek stays visible must not restore the tint.
  prv_will_focus_handler(false);
  prv_did_focus_handler(true);
  CHECK(backlight == UINT32_MAX);

  // Leaving the full area keeps the system color until the peek has gone.
  prv_area_will_change(screen, NULL);
  CHECK(backlight == UINT32_MAX);
  unobstructed = screen;
  prv_area_did_change(NULL);
  CHECK(backlight == 0x123456);

  // Without a custom backlight the peek changes nothing.
  s_display_settings = (DisplaySettings){0x123456, 0x123456};
  prv_area_will_change(peek, NULL);
  CHECK(backlight == UINT32_MAX);
  prv_area_did_change(NULL);
  CHECK(backlight == UINT32_MAX);
  puts("PASS Timeline Peek returns the backlight to the system color and restores the tint after it");
}

int main(void) {
  // The tests skip prv_init, which would otherwise hand these to the phone module.
  s_handlers = s_phone_handlers;
  test_heart_rate();
  test_themes();
  test_clock();
  test_storage();
  test_reconnect();
  test_forecast_decoding();
  test_timeline_peek();
  return 0;
}
