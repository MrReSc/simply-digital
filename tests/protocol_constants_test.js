// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

// The watch, the phone script and the settings page each keep their own copy
// of the shared message values, because none of them can load the others.
// This test reads all three copies and fails as soon as one drifts.

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const root = path.join(__dirname, '..');
const read = file => fs.readFileSync(path.join(root, file), 'utf8');

// Only literals, names and integer operators, so evaluating them runs no other code.
const SIMPLE_EXPRESSION = /^[\w\s<>|&()+*-]+$/;

function evaluate(expression, known) {
  assert.match(expression, SIMPLE_EXPRESSION, 'Unexpected constant expression: ' + expression);
  const names = Object.keys(known);
  const value = new Function(...names, 'return (' + expression + ');')(...names.map(name => known[name]));
  // C treats the bit fields as unsigned, JavaScript bit operators return signed values.
  return value < 0 && /<<|\|/.test(expression) ? value >>> 0 : value;
}

function cDefines(source) {
  const defines = {};
  const lines = source.replace(/\\\n/g, ' ').split('\n');
  for (const line of lines) {
    const match = /^#define (\w+) (.+)$/.exec(line);
    if (match) {
      // Unsigned suffixes have no meaning in JavaScript.
      const expression = match[2].replace(/\b(0x[0-9a-f]+|\d+)u\b/gi, '$1');
      defines[match[1]] = evaluate(expression, defines);
    }
  }
  return defines;
}

function cEnum(source, name) {
  const match = new RegExp('typedef enum \\{([^}]*)\\} ' + name + ';').exec(source);
  assert.ok(match, 'Missing enum ' + name);
  return match[1].split(',').map(member => member.trim()).filter(Boolean);
}

function jsConstants(source, keyword) {
  const constants = {};
  const pattern = new RegExp('^\\s*' + keyword + ' ([A-Z][A-Z0-9_]*) = ([^;]+);$', 'gm');
  for (const [, name, expression] of source.matchAll(pattern)) {
    if (SIMPLE_EXPRESSION.test(expression)) {
      constants[name] = evaluate(expression, constants);
    }
  }
  return constants;
}

function radioValues(html, name) {
  const pattern = new RegExp('name="' + name + '" type="radio" value="(\\d+)"', 'g');
  return [...html.matchAll(pattern)].map(match => Number(match[1]));
}

const protocol = read('src/c/protocol.h');
const watch = cDefines(protocol);
const phone = jsConstants(read('src/pkjs/index.js'), 'var');
const sunTimes = jsConstants(read('src/pkjs/sun_times.js'), 'var');
const configHtml = read('config.html');
const settingsPage = jsConstants(configHtml, 'const');

// The phone script and the settings page.
const pairs = [
  [watch.BACKLIGHT_COLOR_MASK, phone.BACKLIGHT_COLOR_MASK, 'phone BACKLIGHT_COLOR_MASK'],
  [watch.DISPLAY_SETTINGS_MASK, phone.DISPLAY_MAX_SETTING, 'phone DISPLAY_MAX_SETTING'],
  [watch.NOTIFICATION_COUNT_LIMIT, phone.NOTIFICATION_COUNT_LIMIT, 'phone NOTIFICATION_COUNT_LIMIT'],
  [watch.NOTIFICATION_COUNT_UNAVAILABLE, phone.NOTIFICATION_COUNT_UNAVAILABLE,
    'phone NOTIFICATION_COUNT_UNAVAILABLE'],
  [watch.SUN_FORECAST_DAYS, phone.SUN_FORECAST_DAYS, 'phone SUN_FORECAST_DAYS'],
  [watch.NO_SUN_EVENT, sunTimes.NO_SUN_EVENT, 'sun_times NO_SUN_EVENT'],
  [watch.BACKLIGHT_ENABLED, settingsPage.ENABLED, 'settings ENABLED'],
  [watch.DISPLAY_THEME_MASK, settingsPage.THEME_MASK << settingsPage.THEME_SHIFT, 'settings THEME_MASK'],
  [watch.DISPLAY_DARK_THEME, settingsPage.DARK_THEME << settingsPage.THEME_SHIFT, 'settings DARK_THEME'],
  [watch.DISPLAY_QUIET_TIME_THEME, settingsPage.QUIET_TIME_THEME << settingsPage.THEME_SHIFT,
    'settings QUIET_TIME_THEME'],
  [watch.DISPLAY_SUNSET_THEME, settingsPage.SUNSET_THEME << settingsPage.THEME_SHIFT,
    'settings SUNSET_THEME'],
  [watch.DISPLAY_HIDE_NOTIFICATIONS, settingsPage.HIDE_NOTIFICATIONS, 'settings HIDE_NOTIFICATIONS'],
  [watch.BACKLIGHT_PRESET_SELECTED, settingsPage.PRESET_SELECTED, 'settings PRESET_SELECTED'],
  [watch.DISPLAY_DATE_FORMAT_SHIFT, settingsPage.DATE_FORMAT_SHIFT, 'settings DATE_FORMAT_SHIFT'],
  [watch.DISPLAY_DATE_FORMAT_MASK,
    (settingsPage.DATE_FORMAT_MASK << settingsPage.DATE_FORMAT_SHIFT) >>> 0, 'settings DATE_FORMAT_MASK'],
  [watch.DARK_DURING_QUIET_TIME, settingsPage.DARK_DURING_QUIET_TIME, 'settings DARK_DURING_QUIET_TIME'],
  [watch.DARK_WHILE_SUN_DOWN, settingsPage.DARK_WHILE_SUN_DOWN, 'settings DARK_WHILE_SUN_DOWN'],
  [watch.BACKLIGHT_AMBER_PRESET, settingsPage.AMBER_PRESET, 'settings AMBER_PRESET'],
  [watch.BACKLIGHT_DEFAULT_CUSTOM_COLOR, settingsPage.DEFAULT_CUSTOM_COLOR, 'settings DEFAULT_CUSTOM_COLOR'],
];
for (const [expected, actual, name] of pairs) {
  assert.notEqual(expected, undefined, name + ' has no counterpart in protocol.h');
  assert.equal(actual, expected, name + ' differs from protocol.h');
}

// The settings page offers exactly the choices the watch accepts.
const dateFormats = cEnum(protocol, 'DateFormat');
assert.equal(dateFormats.at(-1), 'DateFormatCount');
assert.deepEqual(radioValues(configHtml, 'date-format'), [...dateFormats.keys()].slice(0, -1));
assert.deepEqual(radioValues(configHtml, 'theme'),
    [0, settingsPage.DARK_THEME, settingsPage.QUIET_TIME_THEME, settingsPage.SUNSET_THEME]);

// index.js reads status 0 as success and 2 as a storage error.
assert.deepEqual(cEnum(protocol, 'BacklightStatus'),
    ['BacklightStatusOk', 'BacklightStatusInvalid', 'BacklightStatusStorageError']);
