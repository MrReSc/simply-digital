// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#define OUTER_MARGIN 4
#define CONTENT_MARGIN 10
#define STATUS_HEIGHT 32
#define HEADER_SEPARATOR_Y (OUTER_MARGIN + STATUS_HEIGHT + 1)
#define INFO_HEIGHT STATUS_HEIGHT
#define CELL_GAP 12
#define ICON_SIZE 12
#define DATE_VALUE_X_OFFSET (ICON_SIZE + 5)
// Gothic 24 Bold digits occupy these rows below the text origin.
#define DATE_INK_TOP 10
#define DATE_INK_HEIGHT 14
#define DATE_SLASH_WIDTH 4
#define DATE_DASH_WIDTH 4
// A dot needs less room than the drawn separators, so each one widens its gap.
#define DATE_SEPARATOR_EXTRA 1
#define PIXEL_GLYPH_WIDTH 5
#define PIXEL_GLYPH_HEIGHT 7
#define PIXEL_GLYPH_PITCH 6
#define PIXEL_TEXT_WIDTH(n) ((n) * PIXEL_GLYPH_PITCH - 1)
#define INFO_VALUE_X_OFFSET (PIXEL_TEXT_WIDTH(4) + 2)
// The full date needs more width, so leave two clear rows below every label.
#define LABEL_Y 4
#define VALUE_Y 3
#define ICON_Y 16
#define FRAME_RADIUS 8
#define TIME_DIGIT_WIDTH 40
#define TIME_DIGIT_GAP 3
#define TIME_DIGIT_PITCH (TIME_DIGIT_WIDTH + TIME_DIGIT_GAP)
#define COLON_GAP 4
#define COLON_SIZE 6
#define COLON_DOT_OFFSET 20
#define TIME_INDICATOR_PADDING 2
#define TIME_INDICATOR_Y (HEADER_SEPARATOR_Y + 6)
#define TIME_INDICATOR_HEIGHT (PIXEL_GLYPH_HEIGHT + 2 * TIME_INDICATOR_PADDING)
#define BATTERY_BODY_WIDTH (PIXEL_TEXT_WIDTH(3) + 2 * TIME_INDICATOR_PADDING - BATTERY_TERMINAL_WIDTH)
#define BATTERY_TERMINAL_WIDTH 2
#define LOW_BATTERY_PERCENT 20
