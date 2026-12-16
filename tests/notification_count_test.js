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
var bridgeAvailable = true;

function startWatchface(subscribeToSource) {
  var messages = [];
  var timers = new Map();
  var handlers = {};
  vm.runInNewContext(script, {
    require: requireFromWatchface,
    console: {log: function() {}},
    setTimeout: function(callback, delay) {
      var timer = {delay: delay};
      timers.set(timer, callback);
      return timer;
    },
    clearTimeout: function(timer) { timers.delete(timer); },
    Pebble: {
      addEventListener: function(event, handler) { handlers[event] = handler; },
      subscribeToSource: subscribeToSource,
      sendAppMessage: function(payload, acknowledge, fail) {
        if (!bridgeAvailable) {
          throw new Error('Pebble bridge unavailable');
        }
        messages.push({payload: payload, acknowledge: acknowledge, fail: fail});
      }
    }
  }, {filename: require('node:url').pathToFileURL(scriptPath).href});
  handlers.ready();
  assert.strictEqual(messages.shift().payload.JS_READY, 1);
  return {
    messages: messages,
    timers: timers,
    enabled: function(enabled) {
      handlers.appmessage({payload: {NOTIFICATION_ENABLED: enabled ? 1 : 0}});
    },
    elapse: function(delay) {
      var timer = timers.keys().next().value;
      assert.ok(timer);
      assert.strictEqual(timer.delay, delay);
      var callback = timers.get(timer);
      timers.delete(timer);
      callback();
    }
  };
}

function takeCount(watchface, count) {
  var message = watchface.messages.shift();
  assert.ok(message);
  assert.deepStrictEqual(Object.keys(message.payload), ['NOTIFICATION_COUNT']);
  assert.strictEqual(message.payload.NOTIFICATION_COUNT, count);
  return message;
}

var unsupported = startWatchface(undefined);
unsupported.enabled(true);
assert.strictEqual(unsupported.messages.length, 0);

var unavailable = startWatchface(function() { throw new Error('API unavailable'); });
unavailable.enabled(true);
takeCount(unavailable, -1).acknowledge();

var subscription;
var subscriptions = 0;
var unsubscriptions = 0;
var watchface = startWatchface(function(options) {
  ++subscriptions;
  subscription = options;
  return {unsubscribe: function() { ++unsubscriptions; }};
});
watchface.enabled(false);
assert.strictEqual(subscriptions, 0);
watchface.enabled(true);
assert.strictEqual(subscriptions, 1);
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
assert.strictEqual(watchface.timers.size, 1);
update(42);
subscription.onError({code: 'PERMISSION_DENIED'});
assert.strictEqual(watchface.messages.length, 0);
watchface.elapse(2000);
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

update(12);
var lost = takeCount(watchface, 12);
update(13);
watchface.elapse(12000);
watchface.elapse(2000);
var resent = takeCount(watchface, 13);
lost.acknowledge();
assert.strictEqual(watchface.timers.size, 1);
resent.acknowledge();

watchface.enabled(true);
assert.strictEqual(subscriptions, 1);
takeCount(watchface, 13).acknowledge();

update(14);
takeCount(watchface, 14).fail();
[2000, 4000, 8000].forEach(function(delay) {
  watchface.elapse(delay);
  takeCount(watchface, 14).fail();
});
update(15);
assert.strictEqual(watchface.messages.length, 0);
watchface.elapse(300000);
takeCount(watchface, 15).fail();
watchface.elapse(300000);
takeCount(watchface, 15).fail();
update(16);
watchface.enabled(true);
takeCount(watchface, 16).acknowledge();
assert.strictEqual(watchface.timers.size, 0);

update(15);
var beforeHide = takeCount(watchface, 15);
var previousSubscription = subscription;
watchface.enabled(false);
assert.strictEqual(unsubscriptions, 1);
assert.strictEqual(watchface.timers.size, 0);
beforeHide.fail();
update(16);
assert.strictEqual(watchface.messages.length, 0);
watchface.enabled(true);
assert.strictEqual(subscriptions, 2);
previousSubscription.onError({code: 'PERMISSION_DENIED'});
assert.strictEqual(watchface.messages.length, 0);
update(17);
takeCount(watchface, 17).acknowledge();
assert.strictEqual(watchface.timers.size, 0);

update(18);
takeCount(watchface, 18).fail();
assert.strictEqual(watchface.timers.size, 1);
watchface.enabled(false);
assert.strictEqual(watchface.timers.size, 0);
assert.strictEqual(watchface.messages.length, 0);

watchface.enabled(true);
bridgeAvailable = false;
update(19);
assert.strictEqual(watchface.messages.length, 0);
bridgeAvailable = true;
update(20);
watchface.elapse(2000);
takeCount(watchface, 20).acknowledge();
assert.strictEqual(watchface.timers.size, 0);
assert.strictEqual(watchface.messages.length, 0);

console.log('notification_count_test: ok');
