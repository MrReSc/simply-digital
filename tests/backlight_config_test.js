// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const scriptPath = require.resolve('../src/pkjs/index');
const handlers = {};
const messages = [];
const replies = [];
const timers = new Map();
let bridgeAvailable = true;

vm.runInNewContext(fs.readFileSync(scriptPath, 'utf8'), {
  require: require('node:module').createRequire(scriptPath),
  setTimeout(callback, delay) {
    const timer = {delay};
    timers.set(timer, callback);
    return timer;
  },
  clearTimeout(timer) {
    timers.delete(timer);
  },
  Pebble: {
    addEventListener(event, handler) {
      handlers[event] = handler;
    },
    sendAppMessage(payload, ack, nack) {
      if (!bridgeAvailable) {
        throw new Error('Pebble bridge unavailable');
      }
      messages.push({payload, ack, nack});
    }
  }
}, {filename: require('node:url').pathToFileURL(scriptPath).href});

function configure(type, setting, customColor) {
  handlers.configmessage({
    data: {type, setting, customColor},
    respond(reply) { replies.push({...reply}); }
  });
}

function watchReply(id, setting, status = 0, darkModes = 0, customColor) {
  handlers.appmessage({payload: {
    BACKLIGHT_REQUEST_ID: id,
    BACKLIGHT_SETTING: setting,
    BACKLIGHT_STATUS: status,
    DISPLAY_DARK_MODES: darkModes,
    BACKLIGHT_CUSTOM_COLOR: customColor
  }});
}

function elapse(delay) {
  const timer = [...timers.keys()].find(timer => timer.delay === delay);
  assert.ok(timer);
  const callback = timers.get(timer);
  timers.delete(timer);
  callback();
}

handlers.configmessage({respond(reply) { replies.push({...reply}); }});
assert.deepEqual(replies.shift(), {ok: false, error: 'invalid'});
assert.equal(messages.length, 0);

configure('getBacklight');
const read = messages.shift();
assert.deepEqual(Object.keys(read.payload), ['BACKLIGHT_REQUEST_ID']);
read.ack();
handlers.appmessage({});
assert.equal(replies.length, 0);
watchReply(read.payload.BACKLIGHT_REQUEST_ID + 1, 0);
assert.equal(replies.length, 0);
watchReply(read.payload.BACKLIGHT_REQUEST_ID, 0xFFB000);
assert.deepEqual(replies.shift(), {ok: true, setting: 0xFFB000, darkModes: 0, customColor: 0xFFB000});

configure('setBacklight', 0x20000000);
assert.deepEqual(replies.shift(), {ok: false, error: 'invalid'});
assert.equal(messages.length, 0);

configure('setBacklight', 0, 0x1000000);
assert.deepEqual(replies.shift(), {ok: false, error: 'invalid'});
assert.equal(messages.length, 0);

const amberPreset = 0x1FD33B08;
const customColor = 0x12AB34;
configure('setBacklight', amberPreset, customColor);
const write = messages.shift();
assert.equal(write.payload.BACKLIGHT_SETTING, amberPreset);
assert.equal(write.payload.BACKLIGHT_CUSTOM_COLOR, customColor);
configure('getBacklight');
assert.deepEqual(replies.shift(), {ok: false, error: 'busy'});
write.nack();
elapse(250);
const retry = messages.shift();
assert.deepEqual(retry.payload, write.payload);
watchReply(retry.payload.BACKLIGHT_REQUEST_ID, amberPreset, 0, 3, customColor);
assert.deepEqual(replies.shift(), {ok: true, setting: amberPreset, darkModes: 3, customColor});

configure('setBacklight', 0);
const failed = messages.shift();
watchReply(failed.payload.BACKLIGHT_REQUEST_ID, amberPreset, 2, 0, customColor);
assert.deepEqual(replies.shift(), {ok: false, error: 'storage'});

configure('getBacklight');
const timedOut = messages.shift();
elapse(6000);
assert.deepEqual(replies.shift(), {ok: false, error: 'connection'});
watchReply(timedOut.payload.BACKLIGHT_REQUEST_ID, 0);
assert.equal(replies.length, 0);
assert.equal(timers.size, 0);

configure('getBacklight');
const rejected = messages.shift();
rejected.nack();
elapse(250);
messages.shift().nack();
assert.deepEqual(replies.shift(), {ok: false, error: 'connection'});
assert.equal(timers.size, 0);

configure('getBacklight');
const recovered = messages.shift();
watchReply(rejected.payload.BACKLIGHT_REQUEST_ID, 0);
assert.equal(replies.length, 0);
watchReply(recovered.payload.BACKLIGHT_REQUEST_ID, amberPreset, 0, 0, 0x1000000);
assert.deepEqual(replies.shift(), {ok: false, error: 'invalid'});
assert.equal(timers.size, 0);

bridgeAvailable = false;
configure('getBacklight');
assert.deepEqual(replies.shift(), {ok: false, error: 'connection'});
assert.equal(timers.size, 0);
bridgeAvailable = true;

// A lost acknowledgement can schedule a retry even though the watch applied the setting.
configure('setBacklight', amberPreset, customColor);
const applied = messages.shift();
applied.nack();
watchReply(applied.payload.BACKLIGHT_REQUEST_ID, amberPreset, 0, 1, customColor);
assert.deepEqual(replies.shift(), {ok: true, setting: amberPreset, darkModes: 1, customColor});
configure('getBacklight');
const current = messages.shift();
elapse(250);
assert.equal(messages.length, 0);
watchReply(current.payload.BACKLIGHT_REQUEST_ID, amberPreset, 0, 2, customColor);
assert.deepEqual(replies.shift(), {ok: true, setting: amberPreset, darkModes: 2, customColor});

configure('getBacklight');
const expired = messages.shift();
elapse(6000);
assert.deepEqual(replies.shift(), {ok: false, error: 'connection'});
configure('getBacklight');
const next = messages.shift();
expired.nack();
assert.equal(replies.length, 0);
watchReply(next.payload.BACKLIGHT_REQUEST_ID, 0);
assert.equal(replies.shift().ok, true);
assert.equal(timers.size, 0);

console.log('backlight_config_test: ok');
