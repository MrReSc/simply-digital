// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "icons.h"

// The icons are hand placed pixel rectangles, so offsets read like the drawing grid.
static void prv_icon_fill(GContext *ctx, GPoint origin, int x, int y, int w, int h) {
  graphics_fill_rect(ctx, GRect(origin.x + x, origin.y + y, w, h), 0, GCornerNone);
}

static void prv_draw_steps_icon(GContext *ctx, GPoint origin) {
  prv_icon_fill(ctx, origin, 1, 3, 3, 5);
  prv_icon_fill(ctx, origin, 3, 5, 4, 3);
  prv_icon_fill(ctx, origin, 6, 6, 4, 2);
  prv_icon_fill(ctx, origin, 1, 9, 10, 2);
}

static void prv_draw_heart_icon(GContext *ctx, GPoint origin) {
  prv_icon_fill(ctx, origin, 2, 1, 3, 2);
  prv_icon_fill(ctx, origin, 7, 1, 3, 2);
  prv_icon_fill(ctx, origin, 1, 3, 10, 3);
  prv_icon_fill(ctx, origin, 2, 6, 8, 2);
  prv_icon_fill(ctx, origin, 4, 8, 4, 2);
  prv_icon_fill(ctx, origin, 5, 10, 2, 1);
}

static void prv_draw_sun_icon(GContext *ctx, GPoint origin, bool sunrise) {
  prv_icon_fill(ctx, origin, 7, 5, 3, 1);
  prv_icon_fill(ctx, origin, 6, 6, 5, 3);
  prv_icon_fill(ctx, origin, 5, 10, 7, 1);
  if (sunrise) {
    prv_icon_fill(ctx, origin, 2, 0, 1, 2);
    prv_icon_fill(ctx, origin, 1, 2, 3, 1);
    prv_icon_fill(ctx, origin, 2, 3, 1, 6);
  } else {
    prv_icon_fill(ctx, origin, 2, 0, 1, 6);
    prv_icon_fill(ctx, origin, 1, 6, 3, 1);
    prv_icon_fill(ctx, origin, 2, 7, 1, 2);
  }
}

static void prv_draw_notification_icon(GContext *ctx, GPoint origin, GColor foreground,
                                       GColor background) {
  prv_icon_fill(ctx, origin, 0, 2, ICON_SIZE, 9);
  graphics_context_set_stroke_color(ctx, background);
  graphics_draw_line(ctx, GPoint(origin.x + 1, origin.y + 3),
                     GPoint(origin.x + 5, origin.y + 7));
  graphics_draw_line(ctx, GPoint(origin.x + ICON_SIZE - 2, origin.y + 3),
                     GPoint(origin.x + 6, origin.y + 7));
  graphics_context_set_stroke_color(ctx, foreground);
}

void icon_draw_info(GContext *ctx, InfoIcon icon, GPoint origin, GColor foreground,
                    GColor background) {
  graphics_context_set_fill_color(ctx, foreground);
  switch (icon) {
    case InfoIconSteps:
      prv_draw_steps_icon(ctx, origin);
      break;
    case InfoIconHeart:
      prv_draw_heart_icon(ctx, origin);
      break;
    case InfoIconSunrise:
      prv_draw_sun_icon(ctx, origin, true);
      break;
    case InfoIconSunset:
      prv_draw_sun_icon(ctx, origin, false);
      break;
    case InfoIconNotification:
      prv_draw_notification_icon(ctx, origin, foreground, background);
      break;
  }
}

void icon_draw_calendar(GContext *ctx, GPoint origin, GColor foreground, GColor background) {
  graphics_context_set_fill_color(ctx, foreground);
  prv_icon_fill(ctx, origin, 0, 2, ICON_SIZE, 9);
  for (int x = 2; x <= 8; x += 6) {
    prv_icon_fill(ctx, origin, x, 0, 2, 2);
  }
  // A single divider stays legible at the same size as the envelope.
  graphics_context_set_fill_color(ctx, background);
  prv_icon_fill(ctx, origin, 1, 4, ICON_SIZE - 2, 1);
}

void icon_draw_battery(GContext *ctx, GRect body, uint8_t percent, GColor color) {
  const GRect interior = GRect(body.origin.x + 2, body.origin.y + 2, body.size.w - 4,
                               body.size.h - 4);
  graphics_context_set_stroke_color(ctx, color);
  graphics_draw_rect(ctx, body);
  graphics_context_set_fill_color(ctx, color);
  prv_icon_fill(ctx, body.origin, body.size.w, 3, BATTERY_TERMINAL_WIDTH, body.size.h - 6);
  const int fill_width = (interior.size.w * percent) / 100;
  if (fill_width > 0) {
    graphics_fill_rect(ctx, GRect(interior.origin.x, interior.origin.y,
                                  fill_width, interior.size.h), 0, GCornerNone);
  }
}
