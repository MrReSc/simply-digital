'use strict';

var assert = require('assert');
var fs = require('fs');
var vm = require('vm');
var SunTimes = require('../src/pkjs/sun_times');
var scriptPath = require.resolve('../src/pkjs/index');

var handlers = {};
var messages = [];
var requests = [];
var deadlines = new Map();
var storage = new Map();
var nextTimer = 0;
var locationAvailable = true;
var storageAvailable = true;
var bridgeAvailable = true;
var latitude = 47.3769;
var longitude = 8.5417;
var now = new Date(2026, 2, 28, 23, 50);

function startWatchface() {
  handlers = {};
  vm.runInNewContext(fs.readFileSync(scriptPath, 'utf8'), {
    require: function() { return SunTimes; },
    Date: function() { return new Date(now.getTime()); },
    console: {log: function() {}},
    setTimeout: function(callback, delay) {
      deadlines.set(++nextTimer, {callback: callback, delay: delay});
      return nextTimer;
    },
    clearTimeout: function(timer) { deadlines.delete(timer); },
    localStorage: {
      getItem: function(key) { return storage.has(key) ? storage.get(key) : null; },
      setItem: function(key, value) {
        if (!storageAvailable) {
          throw new Error('storage unavailable');
        }
        storage.set(key, value);
      }
    },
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
      sendAppMessage: function(payload, acknowledge, fail) {
        if (!bridgeAvailable) {
          throw new Error('Pebble bridge unavailable');
        }
        messages.push({payload: payload, acknowledge: acknowledge, fail: fail});
      }
    }
  }, {filename: require('node:url').pathToFileURL(scriptPath).href});
  handlers.ready();
  var ready = messages.shift();
  assert.strictEqual(ready.payload.JS_READY, 1);
  ready.acknowledge();
}

function elapse(delay) {
  var deadline = deadlines.values().next().value;
  assert.strictEqual(deadline.delay, delay);
  deadline.callback();
}

function requestSun() {
  handlers.appmessage({payload: {REQUEST_SUN: 1}});
}

function sendPosition(request) {
  request.success({coords: {latitude: latitude, longitude: longitude}});
}

function configure(type, coordinates) {
  var reply;
  handlers.configmessage({
    data: {type: type, coordinates: coordinates},
    respond: function(value) { reply = value; }
  });
  return JSON.parse(JSON.stringify(reply));
}

function takeForecast(coordinates) {
  var message = messages.shift();
  // Coordinates must stay on the phone, including after a reconnect.
  assert.deepStrictEqual(Object.keys(message.payload).sort(),
      ['SUNRISE_MINUTES', 'SUNSET_MINUTES', 'SUN_DATE', 'SUN_FORECAST']);
  var expected = SunTimes.calculate(now, coordinates.latitude, coordinates.longitude);
  assert.strictEqual(message.payload.SUN_DATE, expected.date);
  assert.strictEqual(message.payload.SUNRISE_MINUTES, expected.sunrise);
  assert.strictEqual(message.payload.SUNSET_MINUTES, expected.sunset);
  return message;
}

startWatchface();
assert.strictEqual(requests.length, 0);
assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: null});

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
elapse(45000);
assert.strictEqual(deadlines.size, 0);
requestSun();
assert.strictEqual(requests.length, 3);
sendPosition(requests[1]);
assert.strictEqual(messages.length, 0);
assert.strictEqual(deadlines.size, 1);
sendPosition(requests[2]);

var delivered = takeForecast({latitude: latitude, longitude: longitude});
var payload = delivered.payload;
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
assert.strictEqual(requests.length, 3);
elapse(12000);
requestSun();
assert.strictEqual(requests.length, 4);
now = new Date(2026, 11, 21, 12);
latitude = 90;
sendPosition(requests[3]);
var polarMessage = messages.shift();
delivered.acknowledge();
assert.strictEqual(deadlines.size, 1);
polarMessage.acknowledge();
assert.strictEqual(deadlines.size, 0);
var polar = polarMessage.payload;
assert.strictEqual(polar.SUNRISE_MINUTES, SunTimes.NO_SUN_EVENT);
assert.strictEqual(polar.SUNSET_MINUTES, SunTimes.NO_SUN_EVENT);
assert.strictEqual(Buffer.from(polar.SUN_FORECAST).readUInt32LE(4), 0);

var zurich = {latitude: 47.3769, longitude: 8.5417};
var auckland = {latitude: -36.8485, longitude: 174.7633};
assert.deepStrictEqual(configure('setSunLocation', {latitude: '47', longitude: 8}), {ok: false, error: 'invalid'});
assert.deepStrictEqual(configure('setSunLocation', {latitude: 0, longitude: 181}), {ok: false, error: 'invalid'});
assert.deepStrictEqual(configure('setSunLocation'), {ok: false, error: 'invalid'});
assert.strictEqual(messages.length, 0);

requestSun();
assert.strictEqual(requests.length, 5);
locationAvailable = false;
assert.deepStrictEqual(configure('setSunLocation', zurich), {ok: true, coordinates: zurich});
var firstManual = takeForecast(zurich);
sendPosition(requests[4]);
assert.strictEqual(messages.length, 0);

assert.deepStrictEqual(configure('setSunLocation', auckland), {ok: true, coordinates: auckland});
assert.strictEqual(messages.length, 0);
firstManual.acknowledge();
var secondManual = takeForecast(auckland);
secondManual.fail();
assert.strictEqual(deadlines.size, 0);

// A new PebbleKit JS context on reconnect must send the pending location.
startWatchface();
assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: auckland});
takeForecast(auckland).acknowledge();
assert.strictEqual(requests.length, 5);
startWatchface();
assert.strictEqual(messages.length, 0);
requestSun();
takeForecast(auckland).acknowledge();
assert.strictEqual(requests.length, 5);

storageAvailable = false;
assert.deepStrictEqual(configure('setSunLocation', zurich), {ok: false, error: 'storage'});
assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: auckland});
assert.strictEqual(messages.length, 0);
storageAvailable = true;
locationAvailable = true;
assert.deepStrictEqual(configure('setSunLocation', null), {ok: true, coordinates: null});
assert.strictEqual(requests.length, 6);
latitude = zurich.latitude;
sendPosition(requests[5]);
takeForecast(zurich).acknowledge();
startWatchface();
assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: null});
assert.strictEqual(messages.length, 0);

['broken JSON', JSON.stringify({coordinates: {latitude: 100, longitude: 8}, refreshPending: true})]
    .forEach(function(saved) {
      storage.set('sunLocation', saved);
      startWatchface();
      assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: null});
      assert.strictEqual(messages.length, 0);
    });

// PebbleKit can signal a missing location without passing an error object.
requestSun();
requests.at(-1).error();
assert.strictEqual(messages.length, 0);
assert.strictEqual(deadlines.size, 0);
requestSun();
requests.at(-1).success({coords: {latitude: 91, longitude: 0}});
assert.strictEqual(messages.length, 0);
assert.strictEqual(deadlines.size, 0);
requestSun();
sendPosition(requests.at(-1));
takeForecast(zurich).acknowledge();

bridgeAvailable = false;
assert.deepStrictEqual(configure('setSunLocation', auckland), {ok: true, coordinates: auckland});
assert.strictEqual(deadlines.size, 0);
bridgeAvailable = true;
startWatchface();
var retry = takeForecast(auckland);
// A failed local write after delivery must not lose the saved manual location.
storageAvailable = false;
retry.acknowledge();
storageAvailable = true;
startWatchface();
assert.deepStrictEqual(configure('getSunLocation'), {ok: true, coordinates: auckland});
takeForecast(auckland).acknowledge();
startWatchface();
assert.deepStrictEqual(configure('setSunLocation', auckland), {ok: true, coordinates: auckland});
assert.strictEqual(messages.length, 0);
var east = {latitude: auckland.latitude, longitude: auckland.longitude + 1};
assert.deepStrictEqual(configure('setSunLocation', east), {ok: true, coordinates: east});
takeForecast(east).acknowledge();
assert.strictEqual(deadlines.size, 0);

console.log('sun_refresh_test: ok');
