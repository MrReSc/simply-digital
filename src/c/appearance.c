// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "appearance.h"

#include "settings.h"
#include "sun.h"

static Window *s_window;
static GColor s_foreground_color;
static GColor s_background_color;
static bool s_has_focus;
static bool s_area_obstructed;

void appearance_init(Window *window) {
  s_window = window;
}

GColor appearance_foreground(void) {
  return s_foreground_color;
}

GColor appearance_background(void) {
  return s_background_color;
}

void appearance_set_focus(bool has_focus) {
  s_has_focus = has_focus;
}

void appearance_set_obstructed(bool obstructed) {
  s_area_obstructed = obstructed;
}

static bool prv_appearance_is_dark(void) {
  switch (settings_theme()) {
    case DISPLAY_DARK_THEME:
      return true;
    case DISPLAY_QUIET_TIME_THEME:
      return quiet_time_is_active();
    case DISPLAY_SUNSET_THEME:
      return sun_is_down();
    default:
      return false;
  }
}

bool appearance_apply_theme(void) {
  const bool dark = prv_appearance_is_dark();
  const GColor background = dark ? GColorBlack : GColorWhite;
  if (s_background_color.argb == background.argb) {
    return false;
  }
  s_foreground_color = dark ? GColorWhite : GColorBlack;
  s_background_color = background;
  window_set_background_color(s_window, s_background_color);
  return true;
}

void appearance_apply_backlight(void) {
  if (s_has_focus && !s_area_obstructed && settings_backlight_enabled()) {
    light_set_color_rgb888(settings_backlight_color());
  } else {
    light_set_system_color();
  }
}
