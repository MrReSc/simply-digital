// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <pebble.h>

void appearance_init(Window *window);
GColor appearance_foreground(void);
GColor appearance_background(void);
// Returns true when the colors changed and the face needs a redraw.
bool appearance_apply_theme(void);
void appearance_set_focus(bool has_focus);
void appearance_set_obstructed(bool obstructed);
void appearance_apply_backlight(void);
