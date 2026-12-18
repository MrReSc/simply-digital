// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

#include "protocol.h"

// Persisted as an array, so field order and size must stay stable.
typedef struct {
  int32_t date;
  int16_t sunrise;
  int16_t sunset;
} SunDay;

void sun_load(void);
const SunDay *sun_day_for_date(int32_t date);
// The date of the first stored day, which is the day the phone last calculated.
int32_t sun_first_date(void);
bool sun_is_down(void);
bool sun_valid_minutes(int32_t sunrise, int32_t sunset);
// Fills days[1] onward from the phone's forecast bytes. days[0] must already
// hold today, because every following day has to be later than its predecessor.
bool sun_decode_forecast(const uint8_t *bytes, SunDay days[SUN_FORECAST_DAYS]);
void sun_store(const SunDay days[SUN_FORECAST_DAYS]);
