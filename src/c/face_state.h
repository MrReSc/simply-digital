// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

// Everything the face shows, prepared as text when its source changes so a
// redraw only has to paint.
typedef struct {
  char time[5];
  const char *weekday;
  char date[10];
  char ampm[8];
  char steps[12];
  char heart[12];
  char sunrise[8];
  char sunset[8];
  uint8_t battery_percent;
  int32_t notification_count;
  int32_t current_date;
} FaceState;

const FaceState *face_state(void);
void face_state_update_clock(const struct tm *local_time);
void face_state_refresh_sun(void);
// The update functions return true when the face needs a redraw.
bool face_state_update_battery(BatteryChargeState state);
bool face_state_update_health(bool update_steps, bool update_heart);
bool face_state_set_notification_count(int32_t count);
