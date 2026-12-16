'use strict';

var assert = require('assert');
var SunTimes = require('../src/pkjs/sun_times');

process.env.TZ = 'Europe/Zurich';

var result = SunTimes.calculate(new Date(2026, 8, 7, 1, 2, 3), 47.3769, 8.5417);
assert.strictEqual(result.date, 20260907);
assert.ok(result.sunrise >= 0 && result.sunrise < 1440);
assert.ok(result.sunset >= 0 && result.sunset < 1440);
assert.throws(function() {
  SunTimes.calculate(new Date(), 91, 0);
}, /invalid coordinates/);
assert.throws(function() {
  SunTimes.calculate(new Date('invalid'), 0, 0);
}, /invalid date/);

var polar = SunTimes.calculate(new Date(2026, 11, 21, 12), 90, 0);
assert.strictEqual(polar.sunrise, SunTimes.NO_SUN_EVENT);
assert.strictEqual(polar.sunset, SunTimes.NO_SUN_EVENT);

var beforeSummerTime = new Date(2026, 2, 28, 23, 55);
var beforeCalculation = beforeSummerTime.getTime();
assert.deepStrictEqual(SunTimes.calculate(beforeSummerTime, 47.3769, 8.5417), {
  date: 20260328, sunrise: 374, sunset: 1129
});
assert.strictEqual(beforeSummerTime.getTime(), beforeCalculation);
assert.deepStrictEqual(SunTimes.calculate(new Date(2026, 2, 29, 0, 5), 47.3769, 8.5417), {
  date: 20260329, sunrise: 432, sunset: 1191
});

assert.strictEqual(SunTimes.isValidCoordinates(0, 0), true);
assert.strictEqual(SunTimes.isValidCoordinates(-90, 180), true);
[[NaN, 0], [0, Infinity], [0, -181], [-91, 0], ['0', 0], [0, null]].forEach(function(pair) {
  assert.strictEqual(SunTimes.isValidCoordinates(pair[0], pair[1]), false);
});

console.log('sun_times_test: ok');
