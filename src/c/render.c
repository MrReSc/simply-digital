// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#include "render.h"

#include <string.h>

#include "appearance.h"
#include "face_state.h"
#include "icons.h"
#include "layout.h"
#include "pixel_font.h"
#include "settings.h"

static Layer *s_canvas_layer;
static GFont s_time_font;
// Header values, the date and status values share Gothic 24 Bold.
static GFont s_value_font;
static GFont s_compact_value_font;

void render_mark_dirty(void) {
  if (s_canvas_layer) {
    layer_mark_dirty(s_canvas_layer);
  }
}

static void prv_draw_cell_label(GContext *ctx, GRect cell, const char *label) {
  pixel_text_draw(ctx, label, GPoint(cell.origin.x, cell.origin.y + LABEL_Y),
                  appearance_foreground());
}

static void prv_draw_cell_value(GContext *ctx, GRect cell, const char *value) {
  const int value_width = cell.size.w - INFO_VALUE_X_OFFSET;
  GFont font = s_value_font;
  const GSize large_text_size = graphics_text_layout_get_content_size(
      value, font, GRect(0, 0, 200, cell.size.h),
      GTextOverflowModeFill, GTextAlignmentLeft);
  if (large_text_size.w > value_width) {
    font = s_compact_value_font;
  }
  graphics_context_set_text_color(ctx, appearance_foreground());
  graphics_draw_text(ctx, value, font,
                     GRect(cell.origin.x + INFO_VALUE_X_OFFSET,
                           cell.origin.y + VALUE_Y, value_width,
                           cell.size.h - VALUE_Y),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
}

static void prv_draw_info_cell(GContext *ctx, GRect cell, InfoIcon icon,
                               const char *label, const char *value) {
  prv_draw_cell_label(ctx, cell, label);
  // The icon bottom stays aligned with the visible baseline of the value.
  icon_draw_info(ctx, icon, GPoint(cell.origin.x, cell.origin.y + ICON_Y),
                 appearance_foreground(), appearance_background());
  prv_draw_cell_value(ctx, cell, value);
}

static void prv_draw_header_notifications(GContext *ctx, GRect cell, int date_x) {
  const int32_t notifications = face_state()->notification_count;
  char count[5] = "--";
  if (notifications != NOTIFICATION_COUNT_UNAVAILABLE) {
    const uint8_t notification_count = (uint8_t)notifications;
    snprintf(count, sizeof(count), "%u%s", (unsigned int)notification_count,
             notification_count == NOTIFICATION_COUNT_LIMIT ? "+" : "");
  }
  cell.size.w = date_x - cell.origin.x - CELL_GAP;
  prv_draw_info_cell(ctx, cell, InfoIconNotification, "MSG", count);
}

static void prv_draw_header_battery(GContext *ctx, GRect cell) {
  const uint8_t battery_percent = face_state()->battery_percent;
  char percent[5];
  snprintf(percent, sizeof(percent), "%u%%", (unsigned int)battery_percent);
  prv_draw_cell_label(ctx, cell, "BAT");
  icon_draw_battery(ctx, GRect(cell.origin.x, cell.origin.y + ICON_Y + 1, 16, 10),
                    battery_percent, appearance_foreground());
  prv_draw_cell_value(ctx, cell, percent);
}

// The origin is the first column after the preceding digit's ink.
static void prv_draw_date_separator(GContext *ctx, char separator, GPoint origin) {
  const int left = origin.x + 1;
  const int top = origin.y + DATE_INK_TOP;
  switch (separator) {
    case '/':
      // A two pixel stroke keeps the slash as heavy as the bold digits. Dividing
      // by the full height gives every step a similar number of rows, so no
      // single pixel sticks out at the top.
      for (int row = 0; row < DATE_INK_HEIGHT; ++row) {
        const int x = (DATE_INK_HEIGHT - 1 - row) * (DATE_SLASH_WIDTH - 1) / DATE_INK_HEIGHT;
        graphics_fill_rect(ctx, GRect(left + x, top + row, 2, 1), 0, GCornerNone);
      }
      break;
    case '-':
      graphics_fill_rect(ctx, GRect(left, top + DATE_INK_HEIGHT / 2 - 1, DATE_DASH_WIDTH, 2),
                         0, GCornerNone);
      break;
  }
}

static int prv_value_text_width(const char *text, size_t length) {
  char prefix[sizeof(face_state()->date)];
  const size_t count = length < sizeof(prefix) - 1 ? length : sizeof(prefix) - 1;
  memcpy(prefix, text, count);
  prefix[count] = '\0';
  return graphics_text_layout_get_content_size(prefix, s_value_font,
                                               GRect(0, 0, 200, STATUS_HEIGHT),
                                               GTextOverflowModeFill, GTextAlignmentLeft).w;
}

// Gothic draws slashes and dashes much wider than dots. Every format therefore
// keeps the digit positions of the dotted date and only draws its own
// separator shape in the space a dot would take.
static void prv_draw_date(GContext *ctx, GRect box) {
  const char *date = face_state()->date;
  graphics_context_set_text_color(ctx, appearance_foreground());
  graphics_context_set_fill_color(ctx, appearance_foreground());
  const char separator = date[2];
  if (separator == '.' || strlen(date) != 8) {
    graphics_draw_text(ctx, date, s_value_font, box,
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    return;
  }
  char dotted[sizeof(face_state()->date)];
  memcpy(dotted, date, sizeof(dotted));
  dotted[2] = '.';
  dotted[5] = '.';
  int previous_end = 0;
  for (size_t index = 0; index < 8; index += 3) {
    const char pair[] = {dotted[index], dotted[index + 1], '\0'};
    const int shift = (int)(index / 3) * DATE_SEPARATOR_EXTRA;
    const int end = prv_value_text_width(dotted, index + 2) + shift;
    const int start = end - prv_value_text_width(pair, 2);
    graphics_draw_text(ctx, pair, s_value_font,
                       GRect(box.origin.x + start, box.origin.y, box.size.w - start, box.size.h),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    if (index > 0) {
      prv_draw_date_separator(ctx, separator, GPoint(box.origin.x + previous_end, box.origin.y));
    }
    previous_end = end;
  }
}

static void prv_draw_header(GContext *ctx, int width) {
  const GRect header_cell = GRect(CONTENT_MARGIN, OUTER_MARGIN + 1,
                                  width - 2 * CONTENT_MARGIN, STATUS_HEIGHT);
  const int date_x = width / 2 + CELL_GAP / 2;
  if (settings_notifications_hidden()) {
    prv_draw_header_battery(ctx, header_cell);
  } else {
    prv_draw_header_notifications(ctx, header_cell, date_x);
  }
  pixel_text_draw(ctx, face_state()->weekday,
                  GPoint(date_x, header_cell.origin.y + LABEL_Y), appearance_foreground());
  icon_draw_calendar(ctx, GPoint(date_x, header_cell.origin.y + ICON_Y),
                     appearance_foreground(), appearance_background());
  const int value_x = date_x + DATE_VALUE_X_OFFSET;
  prv_draw_date(ctx, GRect(value_x, header_cell.origin.y + VALUE_Y,
                           width - OUTER_MARGIN - 1 - value_x, STATUS_HEIGHT));
}

static void prv_draw_time(GContext *ctx, GRect area) {
  // Use the 80px raster bounds to centre the visible digits even when 1 leads.
  // The right and bottom edges are exclusive.
  static const struct {
    uint8_t width;
    uint8_t right;
    uint8_t top;
    uint8_t bottom;
  } ink[10] = {
    {40, 52, 16, 97}, {8, 52, 20, 93}, {40, 52, 16, 97},
    {38, 53, 16, 97}, {40, 52, 20, 93}, {40, 52, 16, 97},
    {40, 52, 16, 97}, {38, 53, 16, 93}, {40, 52, 16, 97},
    {40, 52, 16, 97},
  };

  const char *time_text = face_state()->time;
  const int pair_width = TIME_DIGIT_PITCH + TIME_DIGIT_WIDTH;
  const int colon_x = pair_width + COLON_GAP;
  const int minutes_x = colon_x + COLON_SIZE + COLON_GAP;
  const int digit_slots[] = {0, TIME_DIGIT_PITCH, minutes_x,
                             minutes_x + TIME_DIGIT_PITCH};
  const int first_digit = time_text[0] - '0';
  const int minute_tens = time_text[2] - '0';
  const int leading_space = TIME_DIGIT_WIDTH - ink[first_digit].width;
  const int visible_width = minutes_x + pair_width - leading_space;
  const int x = area.origin.x + (area.size.w - visible_width) / 2 - leading_space;
  // A narrow minute digit leaves more space before its ink within the slot.
  const int dot_x = x + colon_x + (TIME_DIGIT_WIDTH - ink[minute_tens].width) / 2;

  int top = ink[first_digit].top;
  int bottom = ink[first_digit].bottom;
  for (size_t i = 1; i < ARRAY_LENGTH(digit_slots); ++i) {
    const int digit = time_text[i] - '0';
    if (ink[digit].top < top) {
      top = ink[digit].top;
    }
    if (ink[digit].bottom > bottom) {
      bottom = ink[digit].bottom;
    }
  }
  const int visible_height = bottom - top;
  const int text_y = area.origin.y + (area.size.h - visible_height) / 2 - top;
  const int dot_y = text_y + top + (visible_height - COLON_SIZE) / 2;

  graphics_context_set_text_color(ctx, appearance_foreground());
  for (size_t i = 0; i < ARRAY_LENGTH(digit_slots); ++i) {
    const char glyph[] = {time_text[i], '\0'};
    const int digit = glyph[0] - '0';
    const int glyph_x = x + digit_slots[i] + TIME_DIGIT_WIDTH - ink[digit].right;
    graphics_draw_text(ctx, glyph, s_time_font,
                       GRect(glyph_x, text_y, 70, 110),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
  graphics_context_set_fill_color(ctx, appearance_foreground());
  graphics_fill_rect(ctx, GRect(dot_x, dot_y - COLON_DOT_OFFSET,
                                COLON_SIZE, COLON_SIZE), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(dot_x, dot_y + COLON_DOT_OFFSET,
                                COLON_SIZE, COLON_SIZE), 0, GCornerNone);
}

// Reversed text sets the small indicators apart from the plain cell labels.
static void prv_draw_badge(GContext *ctx, const char *text, int x) {
  graphics_context_set_fill_color(ctx, appearance_foreground());
  graphics_fill_rect(ctx, GRect(x, TIME_INDICATOR_Y,
                                pixel_text_width(text) + 2 * TIME_INDICATOR_PADDING,
                                TIME_INDICATOR_HEIGHT),
                     0, GCornerNone);
  pixel_text_draw(ctx, text, GPoint(x + TIME_INDICATOR_PADDING,
                                    TIME_INDICATOR_Y + TIME_INDICATOR_PADDING),
                  appearance_background());
}

static void prv_draw_time_indicators(GContext *ctx, int width) {
  const FaceState *face = face_state();
  if (!settings_notifications_hidden()) {
    icon_draw_battery(ctx, GRect(CONTENT_MARGIN, TIME_INDICATOR_Y,
                                 BATTERY_BODY_WIDTH, TIME_INDICATOR_HEIGHT),
                      face->battery_percent, appearance_foreground());
    // Red is hard to see on the watch, so a label warns about a low charge.
    if (face->battery_percent < LOW_BATTERY_PERCENT) {
      prv_draw_badge(ctx, "LOW", CONTENT_MARGIN + BATTERY_BODY_WIDTH +
                     BATTERY_TERMINAL_WIDTH + LOW_BATTERY_BADGE_GAP);
    }
  }

  const char *indicator = face->ampm[0] == '\0' ? "24H" : face->ampm;
  const int indicator_width = pixel_text_width(indicator) + 2 * TIME_INDICATOR_PADDING;
  prv_draw_badge(ctx, indicator, width - CONTENT_MARGIN - indicator_width);
}

static void prv_draw_info_cells(GContext *ctx, int width, int first_info_y, int second_info_y) {
  const FaceState *face = face_state();
  const struct {
    InfoIcon icon;
    const char *label;
    const char *value;
  } cells[] = {
    {InfoIconSteps, "STEP", face->steps},
    {InfoIconHeart, "BPM", face->heart},
    {InfoIconSunrise, "RISE", face->sunrise},
    {InfoIconSunset, "SET", face->sunset},
  };
  const int cell_width = (width - 2 * CONTENT_MARGIN - CELL_GAP) / 2;
  // Two rows of two cells, filled left to right.
  for (size_t i = 0; i < ARRAY_LENGTH(cells); ++i) {
    const int x = CONTENT_MARGIN + (int)(i % 2) * (cell_width + CELL_GAP);
    const int y = i < 2 ? first_info_y : second_info_y;
    prv_draw_info_cell(ctx, GRect(x, y, cell_width, INFO_HEIGHT),
                       cells[i].icon, cells[i].label, cells[i].value);
  }
}

static void prv_canvas_update_proc(Layer *layer, GContext *ctx) {
  const GRect bounds = layer_get_bounds(layer);
  const int width = bounds.size.w;
  const int height = bounds.size.h;
  const int content_width = width - 2 * CONTENT_MARGIN;
  const int second_info_y = height - OUTER_MARGIN - 1 - STATUS_HEIGHT;
  const int first_info_y = second_info_y - 1 - STATUS_HEIGHT;
  const int time_top = TIME_INDICATOR_Y + TIME_INDICATOR_HEIGHT;
  const int time_bottom = first_info_y - 1;
  const GRect time_area = GRect(CONTENT_MARGIN, time_top, content_width,
                                time_bottom - time_top);

  graphics_context_set_fill_color(ctx, appearance_background());
  graphics_fill_rect(ctx, bounds, 0, GCornerNone);
  graphics_context_set_stroke_color(ctx, appearance_foreground());
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_antialiased(ctx, false);
  graphics_draw_round_rect(ctx, GRect(OUTER_MARGIN, OUTER_MARGIN,
                                width - 2 * OUTER_MARGIN,
                                height - 2 * OUTER_MARGIN), FRAME_RADIUS);
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, HEADER_SEPARATOR_Y),
                     GPoint(width - OUTER_MARGIN - 1, HEADER_SEPARATOR_Y));
  graphics_draw_line(ctx, GPoint(width / 2, OUTER_MARGIN),
                     GPoint(width / 2, HEADER_SEPARATOR_Y));
  // Each shared boundary is drawn once, using the outer frame's coordinates.
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, first_info_y - 1),
                     GPoint(width - OUTER_MARGIN - 1, first_info_y - 1));
  graphics_draw_line(ctx, GPoint(OUTER_MARGIN, second_info_y - 1),
                     GPoint(width - OUTER_MARGIN - 1, second_info_y - 1));
  graphics_draw_line(ctx, GPoint(width / 2, first_info_y - 1),
                     GPoint(width / 2, height - OUTER_MARGIN - 1));

  prv_draw_header(ctx, width);
  prv_draw_time(ctx, time_area);
  prv_draw_time_indicators(ctx, width);
  prv_draw_info_cells(ctx, width, first_info_y, second_info_y);
}

void render_load(Window *window) {
  Layer *window_layer = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(window_layer);
  s_time_font = fonts_load_custom_font(
      resource_get_handle(RESOURCE_ID_FONT_DIGITAL_80));
  s_value_font = fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD);
  s_compact_value_font = fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD);
  s_canvas_layer = layer_create(bounds);
  if (s_canvas_layer) {
    layer_set_update_proc(s_canvas_layer, prv_canvas_update_proc);
    layer_add_child(window_layer, s_canvas_layer);
  }
}

void render_unload(void) {
  if (s_canvas_layer) {
    layer_destroy(s_canvas_layer);
    s_canvas_layer = NULL;
  }
  if (s_time_font) {
    fonts_unload_custom_font(s_time_font);
    s_time_font = NULL;
  }
  s_value_font = NULL;
  s_compact_value_font = NULL;
}
