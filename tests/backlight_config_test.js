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
      messages.push({payload, ack, nack});
    }
  }
});

function configure(type, setting) {
  handlers.configmessage({
    data: {type, setting},
    respond(reply) { replies.push({...reply}); }
  });
}

function watchReply(id, setting, status = 0, darkModes = 0) {
  handlers.appmessage({payload: {
    BACKLIGHT_REQUEST_ID: id,
    BACKLIGHT_SETTING: setting,
    BACKLIGHT_STATUS: status,
    DISPLAY_DARK_MODES: darkModes
  }});
}

function elapse(delay) {
  const timer = [...timers.keys()].find(timer => timer.delay === delay);
  assert.ok(timer);
  const callback = timers.get(timer);
  timers.delete(timer);
  callback();
}

configure('getBacklight');
const read = messages.shift();
assert.deepEqual(Object.keys(read.payload), ['BACKLIGHT_REQUEST_ID']);
read.ack();
assert.equal(replies.length, 0);
watchReply(read.payload.BACKLIGHT_REQUEST_ID + 1, 0);
assert.equal(replies.length, 0);
watchReply(read.payload.BACKLIGHT_REQUEST_ID, 0xFFB000);
assert.deepEqual(replies.shift(), {ok: true, setting: 0xFFB000, darkModes: 0});

configure('setBacklight', 0x8000000);
assert.deepEqual(replies.shift(), {ok: false, error: 'invalid'});
assert.equal(messages.length, 0);

configure('setBacklight', 0x7000000);
const write = messages.shift();
assert.equal(write.payload.BACKLIGHT_SETTING, 0x7000000);
configure('getBacklight');
assert.deepEqual(replies.shift(), {ok: false, error: 'busy'});
write.nack();
elapse(250);
const retry = messages.shift();
assert.deepEqual(retry.payload, write.payload);
watchReply(retry.payload.BACKLIGHT_REQUEST_ID, 0x7000000, 0, 3);
assert.deepEqual(replies.shift(), {ok: true, setting: 0x7000000, darkModes: 3});

configure('setBacklight', 0);
const failed = messages.shift();
watchReply(failed.payload.BACKLIGHT_REQUEST_ID, 0x7000000, 2);
assert.deepEqual(replies.shift(), {ok: false, error: 'storage'});

configure('getBacklight');
const timedOut = messages.shift();
elapse(6000);
assert.deepEqual(replies.shift(), {ok: false, error: 'connection'});
watchReply(timedOut.payload.BACKLIGHT_REQUEST_ID, 0);
assert.equal(replies.length, 0);
assert.equal(timers.size, 0);

console.log('backlight_config_test: ok');
