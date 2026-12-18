// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

#define PIXEL_GLYPH_WIDTH 5
#define PIXEL_GLYPH_HEIGHT 7
#define PIXEL_GLYPH_PITCH 6
#define PIXEL_TEXT_WIDTH(n) ((n) * PIXEL_GLYPH_PITCH - 1)

int pixel_text_width(const char *text);
void pixel_text_draw(GContext *ctx, const char *text, GPoint origin, GColor color);
