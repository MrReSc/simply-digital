// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

// Wires the watch services to the modules and decides what follows from each
// event, so the modules themselves stay independent of each other.

#include <pebble.h>

#include "appearance.h"
#include "face_state.h"
#include "persist_keys.h"
#include "phone.h"
#include "protocol.h"
#include "render.h"
#include "settings.h"
#include "sun.h"
#include "time_util.h"

static Window *s_main_window;
static bool s_health_subscribed;

static void prv_update_notification_count(int32_t count) {
  if (face_state_set_notification_count(count) && !settings_notifications_hidden()) {
    render_mark_dirty();
  }
}

static void prv_apply_theme(void) {
  if (appearance_apply_theme()) {
    render_mark_dirty();
  }
}

static void prv_settings_changed(uint32_t changes) {
  if (changes & DISPLAY_THEME_MASK) {
    prv_apply_theme();
  }
  if (changes & DISPLAY_HIDE_NOTIFICATIONS) {
    face_state_set_notification_count(NOTIFICATION_COUNT_UNAVAILABLE);
    render_mark_dirty();
  }
  if (changes & (BACKLIGHT_ENABLED | BACKLIGHT_COLOR_MASK)) {
    appearance_apply_backlight();
  }
  if (changes & DISPLAY_DATE_FORMAT_MASK) {
    // A changed date format must show at once, not only after the next minute.
    const struct tm *local_time = local_now();
    if (local_time) {
      face_state_update_clock(local_time);
    }
    render_mark_dirty();
  }
}

static void prv_sun_updated(void) {
  face_state_refresh_sun();
  prv_apply_theme();
  render_mark_dirty();
}

static const PhoneHandlers s_phone_handlers = {
  .settings_changed = prv_settings_changed,
  .notification_count_received = prv_update_notification_count,
  .sun_updated = prv_sun_updated,
};

static void prv_connection_handler(bool connected) {
  phone_connection_changed(connected);
  if (!connected) {
    prv_update_notification_count(NOTIFICATION_COUNT_UNAVAILABLE);
  }
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  face_state_update_clock(tick_time);
  prv_apply_theme();
  face_state_update_health(true, true);
  render_mark_dirty();
  phone_tick();
}

static void prv_health_handler(HealthEventType event, void *context) {
  const bool all = event == HealthEventSignificantUpdate;
  const bool update_steps = all || event == HealthEventMovementUpdate;
  const bool update_heart = all || event == HealthEventHeartRateUpdate;
  if ((update_steps || update_heart) && face_state_update_health(update_steps, update_heart)) {
    render_mark_dirty();
  }
}

static void prv_battery_handler(BatteryChargeState state) {
  if (face_state_update_battery(state)) {
    render_mark_dirty();
  }
}

static void prv_window_load(Window *window) {
  render_load(window);
}

static void prv_window_unload(Window *window) {
  render_unload();
}

static void prv_will_focus_handler(bool in_focus) {
  if (!in_focus) {
    appearance_set_focus(false);
    appearance_apply_backlight();
  }
}

static void prv_did_focus_handler(bool in_focus) {
  appearance_set_focus(in_focus);
  if (in_focus) {
    prv_apply_theme();
  }
  appearance_apply_backlight();
}

static void prv_area_will_change(GRect final_area, void *context) {
  GRect bounds = layer_get_bounds(window_get_root_layer(s_main_window));
  if (!grect_equal(&final_area, &bounds)) {
    appearance_set_obstructed(true);
    appearance_apply_backlight();
  }
}

// Timeline Peek covers the lower rows on purpose. Moving them would break the
// fixed grid, so only the backlight tint yields to the system overlay.
static void prv_area_did_change(void *context) {
  Layer *root = window_get_root_layer(s_main_window);
  GRect bounds = layer_get_bounds(root);
  GRect area = layer_get_unobstructed_bounds(root);
  appearance_set_obstructed(!grect_equal(&bounds, &area));
  appearance_apply_backlight();
}

static void prv_init(void) {
  sun_load();
  settings_load();
  // Upgrades from the cached-count build can still have a saved notification count.
  if (persist_exists(PERSIST_KEY_LEGACY_NOTIFICATION_CACHE)) {
    persist_delete(PERSIST_KEY_LEGACY_NOTIFICATION_CACHE);
  }
  const struct tm *local_time = local_now();
  if (local_time) {
    face_state_update_clock(local_time);
  }
  face_state_update_health(true, true);
  face_state_update_battery(battery_state_service_peek());

  s_main_window = window_create();
  appearance_init(s_main_window);
  prv_apply_theme();
  window_set_window_handlers(s_main_window, (WindowHandlers) {
    .load = prv_window_load,
    .unload = prv_window_unload
  });
  app_focus_service_subscribe_handlers((AppFocusHandlers) {
    .will_focus = prv_will_focus_handler,
    .did_focus = prv_did_focus_handler
  });
  // The launcher starts the watchface before the opening animation finishes.
  // Set the tint now so the first frame can use it.
  appearance_set_focus(true);
  appearance_apply_backlight();
  window_stack_push(s_main_window, true);
  // Timeline Peek can cover the face without taking its app focus.
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers) {
    .will_change = prv_area_will_change,
    .did_change = prv_area_did_change
  }, NULL);
  prv_area_did_change(NULL);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick_handler);
  battery_state_service_subscribe(prv_battery_handler);
#ifdef PBL_HEALTH
  s_health_subscribed = health_service_events_subscribe(prv_health_handler, NULL);
#endif
  if (phone_init(s_phone_handlers)) {
    connection_service_subscribe((ConnectionHandlers) {
      .pebble_app_connection_handler = prv_connection_handler
    });
  }
}

static void prv_deinit(void) {
  unobstructed_area_service_unsubscribe();
  app_focus_service_unsubscribe();
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  connection_service_unsubscribe();
#ifdef PBL_HEALTH
  if (s_health_subscribed) {
    health_service_events_unsubscribe();
  }
#endif
  phone_deinit();
  window_destroy(s_main_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
  return 0;
}
