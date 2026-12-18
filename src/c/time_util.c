// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "time_util.h"

int32_t date_code(const struct tm *local_time) {
  return (local_time->tm_year + 1900) * 10000 +
      (local_time->tm_mon + 1) * 100 + local_time->tm_mday;
}

int display_hour(int hour) {
  if (clock_is_24h_style()) {
    return hour;
  }
  hour %= 12;
  return hour == 0 ? 12 : hour;
}

struct tm *local_now(void) {
  const time_t now = time(NULL);
  return localtime(&now);
}

bool valid_day_minutes(int32_t minutes) {
  return minutes >= 0 && minutes < MINUTES_PER_DAY;
}
