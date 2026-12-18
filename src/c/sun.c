// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "sun.h"

#include <string.h>

#include "persist_keys.h"
#include "time_util.h"

static SunDay s_sun_days[SUN_FORECAST_DAYS];

bool sun_valid_minutes(int32_t sunrise, int32_t sunset) {
  return (valid_day_minutes(sunrise) && valid_day_minutes(sunset)) ||
      (sunrise == NO_SUN_EVENT && sunset == NO_SUN_EVENT);
}

void sun_load(void) {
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
    if (date > 0 && sun_valid_minutes(sunrise, sunset)) {
      s_sun_days[0] = (SunDay){date, sunrise, sunset};
    }
  }
}

const SunDay *sun_day_for_date(int32_t date) {
  if (date > 0) {
    for (size_t i = 0; i < SUN_FORECAST_DAYS; ++i) {
      if (s_sun_days[i].date == date) {
        return &s_sun_days[i];
      }
    }
  }
  return NULL;
}

int32_t sun_first_date(void) {
  return s_sun_days[0].date;
}

bool sun_is_down(void) {
  const struct tm *local_time = local_now();
  const SunDay *day = local_time ? sun_day_for_date(date_code(local_time)) : NULL;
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

bool sun_decode_forecast(const uint8_t *bytes, SunDay days[SUN_FORECAST_DAYS]) {
  for (size_t i = 1; i < SUN_FORECAST_DAYS; ++i, bytes += SUN_DAY_BYTES) {
    const uint32_t day = bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    // The phone adds one so that zero can encode a missing sun event.
    const int32_t rise = (bytes[4] | (bytes[5] << 8)) - 1;
    const int32_t set = (bytes[6] | (bytes[7] << 8)) - 1;
    if (day > INT32_MAX || day <= (uint32_t)days[i - 1].date ||
        !sun_valid_minutes(rise, set)) {
      return false;
    }
    days[i] = (SunDay){day, rise, set};
  }
  return true;
}

void sun_store(const SunDay days[SUN_FORECAST_DAYS]) {
  memcpy(s_sun_days, days, sizeof(s_sun_days));
  if (persist_write_data(PERSIST_KEY_SUN_FORECAST, days, sizeof(s_sun_days)) !=
      (int)sizeof(s_sun_days)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not store sun forecast");
  }
}
