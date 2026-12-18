// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

// Reactions that reach beyond messaging. The watchface supplies them so this
// module does not depend on drawing, theme or backlight.
typedef struct {
  void (*settings_changed)(uint32_t changes);
  void (*notification_count_received)(int32_t count);
  void (*sun_updated)(void);
} PhoneHandlers;

// Returns false when AppMessage could not be opened.
bool phone_init(PhoneHandlers handlers);
void phone_deinit(void);
void phone_connection_changed(bool connected);
void phone_tick(void);
