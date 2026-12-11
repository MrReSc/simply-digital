// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

var assert = require('assert');
var fs = require('fs');
var vm = require('vm');
var scriptPath = require.resolve('../src/pkjs/index');
var script = fs.readFileSync(scriptPath, 'utf8');
var requireFromWatchface = require('module').createRequire(scriptPath);
var notificationsPlugin = '00000000-0000-0000-0001-000000000005';

function startWatchface(subscribeToSource) {
  var messages = [];
  var timers = [];
  var ready;
  vm.runInNewContext(script, {
    require: requireFromWatchface,
    console: {log: function() {}},
    setTimeout: function(callback, delay) {
      assert.strictEqual(delay, 2000);
      timers.push(callback);
    },
    Pebble: {
      addEventListener: function(event, handler) {
        if (event === 'ready') {
          ready = handler;
        }
      },
      subscribeToSource: subscribeToSource,
      sendAppMessage: function(payload, acknowledge, fail) {
        messages.push({payload: payload, acknowledge: acknowledge, fail: fail});
      }
    }
  });
  ready();
  assert.strictEqual(messages.shift().payload.JS_READY, 1);
  return {messages: messages, timers: timers};
}

function takeCount(watchface, count) {
  var message = watchface.messages.shift();
  assert.ok(message);
  assert.deepStrictEqual(Object.keys(message.payload), ['NOTIFICATION_COUNT']);
  assert.strictEqual(message.payload.NOTIFICATION_COUNT, count);
  return message;
}

var unsupported = startWatchface(undefined);
assert.strictEqual(unsupported.messages.length, 0);

var unavailable = startWatchface(function() { throw new Error('API unavailable'); });
takeCount(unavailable, -1).acknowledge();

var subscription;
var watchface = startWatchface(function(options) { subscription = options; });
assert.strictEqual(subscription.category, 'notifications');
assert.strictEqual(subscription.item, 'notification');
assert.strictEqual(subscription.plugin, notificationsPlugin);
assert.strictEqual(subscription.properties.length, 0);
assert.strictEqual(subscription.limit, 200);

function update(count, plugin) {
  subscription.onData({
    pluginUuid: plugin || notificationsPlugin,
    instances: Array(count).fill({properties: {body: {longText: {text: 'private'}}}})
  });
}

update(0);
takeCount(watchface, 0).acknowledge();
update(2);
var pending = takeCount(watchface, 2);
update(3);
update(1);
assert.strictEqual(watchface.messages.length, 0);
pending.acknowledge();
takeCount(watchface, 1).acknowledge();
update(1);
assert.strictEqual(watchface.messages.length, 0);

update(0);
takeCount(watchface, 0).acknowledge();
update(200);
takeCount(watchface, 200).fail();
assert.strictEqual(watchface.timers.length, 1);
update(42);
subscription.onError({code: 'PERMISSION_DENIED'});
assert.strictEqual(watchface.messages.length, 0);
watchface.timers.shift()();
takeCount(watchface, -1).acknowledge();
update(0);
takeCount(watchface, 0).acknowledge();

update(201);
takeCount(watchface, 200).acknowledge();
update(1, 'other-plugin');
takeCount(watchface, -1).acknowledge();
update(9);
takeCount(watchface, 9).acknowledge();
subscription.onData({pluginUuid: notificationsPlugin});
takeCount(watchface, -1).acknowledge();
assert.strictEqual(watchface.messages.length, 0);

console.log('notification_count_test: ok');
