// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

// Calendar day as YYYYMMDD, the same encoding the phone uses for sun data.
int32_t date_code(const struct tm *local_time);
// Hour as shown on the face, following the system 12h or 24h setting.
int display_hour(int hour);
// NULL when the system cannot convert the current time.
struct tm *local_now(void);
bool valid_day_minutes(int32_t minutes);
