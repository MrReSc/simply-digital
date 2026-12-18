// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "settings.h"

#include "persist_keys.h"

static DisplaySettings s_display_settings = {
  .options = BACKLIGHT_PRESET_SELECTED | BACKLIGHT_AMBER_PRESET,
  .custom_color = BACKLIGHT_DEFAULT_CUSTOM_COLOR,
};

static bool prv_valid_display_settings(DisplaySettings settings) {
  return settings.options <= DISPLAY_SETTINGS_MASK &&
      (settings.options & DISPLAY_DATE_FORMAT_MASK) <
          ((uint32_t)DateFormatCount << DISPLAY_DATE_FORMAT_SHIFT) &&
      settings.custom_color <= BACKLIGHT_COLOR_MASK &&
      ((settings.options & BACKLIGHT_PRESET_SELECTED) ||
       (settings.options & BACKLIGHT_COLOR_MASK) == settings.custom_color);
}

void settings_load(void) {
  const int size = persist_get_size(PERSIST_KEY_DISPLAY);
  DisplaySettings settings;
  if (size == sizeof(uint32_t)) {
    // Older versions stored a single color, so use it as the initial custom color.
    settings.options = (uint32_t)persist_read_int(PERSIST_KEY_DISPLAY);
    settings.custom_color = settings.options & BACKLIGHT_COLOR_MASK;
  } else if (size != sizeof(settings) ||
             persist_read_data(PERSIST_KEY_DISPLAY, &settings, sizeof(settings)) != sizeof(settings)) {
    return;
  }
  if (prv_valid_display_settings(settings)) {
    s_display_settings = settings;
  }
}

DisplaySettings settings_get(void) {
  return s_display_settings;
}

uint32_t settings_theme(void) {
  return s_display_settings.options & DISPLAY_THEME_MASK;
}

uint32_t settings_date_format(void) {
  return (s_display_settings.options & DISPLAY_DATE_FORMAT_MASK) >> DISPLAY_DATE_FORMAT_SHIFT;
}

bool settings_notifications_hidden(void) {
  return (s_display_settings.options & DISPLAY_HIDE_NOTIFICATIONS) != 0;
}

bool settings_backlight_enabled(void) {
  return (s_display_settings.options & BACKLIGHT_ENABLED) != 0;
}

uint32_t settings_backlight_color(void) {
  return s_display_settings.options & BACKLIGHT_COLOR_MASK;
}

BacklightStatus settings_update(DisplaySettings settings, uint32_t *changes) {
  *changes = 0;
  if (!prv_valid_display_settings(settings)) {
    return BacklightStatusInvalid;
  }
  const uint32_t changed = s_display_settings.options ^ settings.options;
  if (!changed && s_display_settings.custom_color == settings.custom_color) {
    return BacklightStatusOk;
  }
  if (persist_write_data(PERSIST_KEY_DISPLAY, &settings, sizeof(settings)) != sizeof(settings)) {
    return BacklightStatusStorageError;
  }
  s_display_settings = settings;
  *changes = changed;
  return BacklightStatusOk;
}
