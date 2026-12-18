// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

#include "protocol.h"

// The layout is persisted as is, so field order and size must stay stable.
typedef struct {
  uint32_t options;
  uint32_t custom_color;
} DisplaySettings;

void settings_load(void);
DisplaySettings settings_get(void);
uint32_t settings_theme(void);
uint32_t settings_date_format(void);
bool settings_notifications_hidden(void);
bool settings_backlight_enabled(void);
uint32_t settings_backlight_color(void);
// Stores valid settings and reports the changed option bits. The caller applies
// their effects, because those reach into theme, backlight and phone state.
BacklightStatus settings_update(DisplaySettings settings, uint32_t *changes);
