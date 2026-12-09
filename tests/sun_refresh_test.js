'use strict';

var assert = require('assert');
var fs = require('fs');
var vm = require('vm');
var SunTimes = require('../src/pkjs/sun_times');

var handlers = {};
var messages = [];
var requests = [];
var deadlines = new Map();
var nextTimer = 0;
var locationAvailable = true;
var latitude = 47.3769;
var longitude = 8.5417;
var now = new Date(2026, 2, 28, 23, 50);

vm.runInNewContext(fs.readFileSync(require.resolve('../src/pkjs/index'), 'utf8'), {
  require: function() { return SunTimes; },
  Date: function() { return new Date(now.getTime()); },
  console: {log: function() {}},
  setTimeout: function(callback, delay) {
    assert.ok(delay > 15000);
    deadlines.set(++nextTimer, callback);
    return nextTimer;
  },
  clearTimeout: function(timer) { deadlines.delete(timer); },
  navigator: {
    geolocation: {
      getCurrentPosition: function(success, error, options) {
        if (!locationAvailable) {
          throw new Error('location bridge unavailable');
        }
        requests.push({success: success, error: error, options: options});
      }
    }
  },
  Pebble: {
    addEventListener: function(event, handler) { handlers[event] = handler; },
    sendAppMessage: function(message) { messages.push(message); }
  }
});

function requestSun() {
  handlers.appmessage({payload: {REQUEST_SUN: 1}});
}

function sendPosition(request) {
  request.success({coords: {latitude: latitude, longitude: longitude}});
}

handlers.ready();
assert.strictEqual(messages.shift().JS_READY, 1);
assert.strictEqual(requests.length, 0);

locationAvailable = false;
requestSun();
assert.strictEqual(deadlines.size, 0);
locationAvailable = true;

requestSun();
requestSun();
assert.strictEqual(requests.length, 1);
assert.strictEqual(requests[0].options.enableHighAccuracy, false);
assert.strictEqual(requests[0].options.timeout, 15000);
requests[0].error({code: 1});
assert.strictEqual(deadlines.size, 0);
assert.strictEqual(messages.length, 0);

requestSun();
deadlines.values().next().value();
assert.strictEqual(deadlines.size, 0);
requestSun();
assert.strictEqual(requests.length, 3);
sendPosition(requests[1]);
assert.strictEqual(messages.length, 0);
assert.strictEqual(deadlines.size, 1);
sendPosition(requests[2]);
assert.strictEqual(deadlines.size, 0);

var payload = messages.shift();
var today = SunTimes.calculate(now, latitude, longitude);
assert.strictEqual(payload.SUN_DATE, today.date);
assert.strictEqual(payload.SUNRISE_MINUTES, today.sunrise);
assert.strictEqual(payload.SUNSET_MINUTES, today.sunset);
var forecast = Buffer.from(payload.SUN_FORECAST);
assert.strictEqual(forecast.length, 48);
for (var offset = 0; offset < forecast.length; offset += 8) {
  var date = new Date(2026, 2, 29 + offset / 8, 12);
  var expected = SunTimes.calculate(date, latitude, longitude);
  assert.strictEqual(forecast.readUInt32LE(offset), expected.date);
  assert.strictEqual(forecast.readUInt16LE(offset + 4) - 1, expected.sunrise);
  assert.strictEqual(forecast.readUInt16LE(offset + 6) - 1, expected.sunset);
}

// A lost AppMessage callback must not hold the location request open.
requestSun();
assert.strictEqual(requests.length, 4);
now = new Date(2026, 11, 21, 12);
latitude = 90;
sendPosition(requests[3]);
var polar = messages.shift();
assert.strictEqual(polar.SUNRISE_MINUTES, SunTimes.NO_SUN_EVENT);
assert.strictEqual(polar.SUNSET_MINUTES, SunTimes.NO_SUN_EVENT);
assert.strictEqual(Buffer.from(polar.SUN_FORECAST).readUInt32LE(4), 0);

console.log('sun_refresh_test: ok');
