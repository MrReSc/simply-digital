// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "phone.h"

#include "face_state.h"
#include "settings.h"
#include "sun.h"

#define SUN_FIRST_RETRY_SECONDS (15 * 60)
#define SUN_LATER_RETRY_SECONDS (60 * 60)
#define SUN_RECONNECT_MIN_SECONDS (5 * 60)
#define INBOX_SIZE 128
#define OUTBOX_SIZE 64

static PhoneHandlers s_handlers;
static int32_t s_last_sun_request_date;
static time_t s_last_sun_request_time;
static time_t s_sun_retry_delay;
static bool s_notification_setting_pending = true;
static bool s_outbox_busy;
static uint32_t s_backlight_reply_id;
static BacklightStatus s_backlight_reply_status;

// Only one message can be in flight. The sent and failed callbacks clear the flag.
static AppMessageResult prv_outbox_send(void) {
  const AppMessageResult result = app_message_outbox_send();
  if (result == APP_MSG_OK) {
    s_outbox_busy = true;
  }
  return result;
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
    const DisplaySettings settings = settings_get();
    dict_write_uint32(iterator, MESSAGE_KEY_BACKLIGHT_SETTING, settings.options);
    dict_write_uint32(iterator, MESSAGE_KEY_BACKLIGHT_CUSTOM_COLOR, settings.custom_color);
    dict_write_uint8(iterator, MESSAGE_KEY_BACKLIGHT_STATUS, s_backlight_reply_status);
    const uint8_t dark_modes = (quiet_time_is_active() ? DARK_DURING_QUIET_TIME : 0) |
        (sun_is_down() ? DARK_WHILE_SUN_DOWN : 0);
    dict_write_uint8(iterator, MESSAGE_KEY_DISPLAY_DARK_MODES, dark_modes);
  }
  if (s_notification_setting_pending) {
    dict_write_uint8(iterator, MESSAGE_KEY_NOTIFICATION_ENABLED,
                     !settings_notifications_hidden());
  }
  if (prv_outbox_send() == APP_MSG_OK) {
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
  uint32_t changes;
  const BacklightStatus status = settings_update(settings, &changes);
  if (changes & DISPLAY_HIDE_NOTIFICATIONS) {
    s_notification_setting_pending = true;
  }
  if (changes) {
    s_handlers.settings_changed(changes);
  }
  return status;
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
  if (s_outbox_busy || face_state()->current_date == 0 ||
      sun_first_date() == face_state()->current_date ||
      (reason == SunRequestTick && !connection_service_peek_pebble_app_connection())) {
    return;
  }
  const time_t now = time(NULL);
  const bool first_today = s_last_sun_request_date != face_state()->current_date;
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
  s_last_sun_request_date = face_state()->current_date;
  s_last_sun_request_time = now;

  DictionaryIterator *iterator;
  AppMessageResult result = app_message_outbox_begin(&iterator);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Sun request begin failed: %d", (int)result);
    return;
  }
  dict_write_uint8(iterator, MESSAGE_KEY_REQUEST_SUN, 1);
  result = prv_outbox_send();
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Sun request send failed: %d", (int)result);
  }
}

static void prv_sync_with_phone(SunRequestReason reason) {
  prv_request_sun_times(reason);
  s_notification_setting_pending = true;
  prv_send_display_state();
}

void phone_connection_changed(bool connected) {
  if (connected) {
    prv_sync_with_phone(SunRequestReconnect);
  } else {
    s_backlight_reply_id = 0;
  }
}

void phone_tick(void) {
  prv_request_sun_times(SunRequestTick);
  if (s_notification_setting_pending && connection_service_peek_pebble_app_connection()) {
    prv_send_display_state();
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
  if (!settings_notifications_hidden() &&
      prv_is_32bit_integer_tuple(count)) {
    const int32_t value = count->value->int32;
    if ((value >= 0 && value <= NOTIFICATION_COUNT_LIMIT) ||
        (count->type == TUPLE_INT && value == NOTIFICATION_COUNT_UNAVAILABLE)) {
      s_handlers.notification_count_received(value);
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
  if (!sun_valid_minutes(sunrise, sunset) || date <= 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun data");
    return;
  }
  if (date != face_state()->current_date) {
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
    if (!sun_decode_forecast(forecast->value->data, days)) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "Invalid sun forecast day");
      return;
    }
  }
  sun_store(days);
  s_handlers.sun_updated();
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

bool phone_init(PhoneHandlers handlers) {
  s_handlers = handlers;
  app_message_register_inbox_received(prv_inbox_received);
  app_message_register_inbox_dropped(prv_inbox_dropped);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_register_outbox_failed(prv_outbox_failed);
  const AppMessageResult result = app_message_open(INBOX_SIZE, OUTBOX_SIZE);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "AppMessage open failed: %d", (int)result);
    return false;
  }
  return true;
}

void phone_deinit(void) {
  app_message_deregister_callbacks();
}
