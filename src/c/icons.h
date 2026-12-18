// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

#define ICON_SIZE 12
#define BATTERY_TERMINAL_WIDTH 2

typedef enum {
  InfoIconSteps,
  InfoIconHeart,
  InfoIconSunrise,
  InfoIconSunset,
  InfoIconNotification
} InfoIcon;

// Every info icon uses y+10 as its lowest ink row.
void icon_draw_info(GContext *ctx, InfoIcon icon, GPoint origin, GColor foreground,
                    GColor background);
void icon_draw_calendar(GContext *ctx, GPoint origin, GColor foreground, GColor background);
void icon_draw_battery(GContext *ctx, GRect body, uint8_t percent, GColor color);
