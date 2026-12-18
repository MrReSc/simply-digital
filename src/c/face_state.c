// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "face_state.h"

#include <string.h>

#include "settings.h"
#include "sun.h"
#include "time_util.h"

static FaceState s_face = {
  .time = "0000",
  .weekday = "",
  .date = "--.--.--",
  .ampm = "",
  .steps = "--",
  .heart = "--",
  .sunrise = "--:--",
  .sunset = "--:--",
  .notification_count = NOTIFICATION_COUNT_UNAVAILABLE,
};

const FaceState *face_state(void) {
  return &s_face;
}

bool face_state_set_notification_count(int32_t count) {
  if (s_face.notification_count == count) {
    return false;
  }
  s_face.notification_count = count;
  return true;
}

static void prv_format_sun_time(char *buffer, size_t size, int32_t minutes) {
  if (size < 6 || !valid_day_minutes(minutes)) {
    snprintf(buffer, size, "--:--");
    return;
  }
  const int hour = display_hour(minutes / 60);
  snprintf(buffer, size, "%02d:%02ld", hour, (long)(minutes % 60));
}

void face_state_refresh_sun(void) {
  const SunDay *day = sun_day_for_date(s_face.current_date);
  prv_format_sun_time(s_face.sunrise, sizeof(s_face.sunrise),
                      day ? day->sunrise : NO_SUN_EVENT);
  prv_format_sun_time(s_face.sunset, sizeof(s_face.sunset),
                      day ? day->sunset : NO_SUN_EVENT);
}

void face_state_update_clock(const struct tm *local_time) {
  const int hour = display_hour(local_time->tm_hour);
  if (clock_is_24h_style()) {
    s_face.ampm[0] = '\0';
  } else {
    snprintf(s_face.ampm, sizeof(s_face.ampm),
             local_time->tm_hour < 12 ? "AM" : "PM");
  }

  snprintf(s_face.time, sizeof(s_face.time), "%02d%02d", hour,
           local_time->tm_min);
  // The pixel font has no accented letters, so localized names would lose glyphs.
  static const char *const weekdays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  s_face.weekday = local_time->tm_wday >= 0 && local_time->tm_wday < (int)ARRAY_LENGTH(weekdays) ?
      weekdays[local_time->tm_wday] : "";
  static const char *const date_formats[DateFormatCount] = {"%d.%m.%y", "%m/%d/%y", "%y-%m-%d"};
  const uint32_t date_format = settings_date_format();
  if (date_format >= DateFormatCount ||
      strftime(s_face.date, sizeof(s_face.date), date_formats[date_format], local_time) == 0) {
    snprintf(s_face.date, sizeof(s_face.date), "--.--.--");
  }
  s_face.current_date = date_code(local_time);
  face_state_refresh_sun();
}

bool face_state_update_battery(BatteryChargeState state) {
  const uint8_t percent = state.charge_percent > 100 ? 100 : state.charge_percent;
  const bool changed = s_face.battery_percent != percent;
  s_face.battery_percent = percent;
  return changed;
}

bool face_state_update_health(bool update_steps, bool update_heart) {
  char steps_text[sizeof(s_face.steps)] = "--";
  char heart_text[sizeof(s_face.heart)] = "--";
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
  const bool steps_changed = update_steps && strcmp(s_face.steps, steps_text) != 0;
  const bool heart_changed = update_heart && strcmp(s_face.heart, heart_text) != 0;
  if (steps_changed) {
    memcpy(s_face.steps, steps_text, sizeof(s_face.steps));
  }
  if (heart_changed) {
    memcpy(s_face.heart, heart_text, sizeof(s_face.heart));
  }
  return steps_changed || heart_changed;
}
