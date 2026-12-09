// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

var SunTimes = require('./sun_times');
var LOCATION_MAX_AGE_MS = 6 * 60 * 60 * 1000;
var LOCATION_TIMEOUT_MS = 15000;
var LOCATION_DEADLINE_MS = 45000;
var SUN_FORECAST_DAYS = 7;
var requestInProgress = false;

function sendToWatch(payload) {
  Pebble.sendAppMessage(payload, function() {
    console.log('simply-digital: message sent');
  }, function(error) {
    console.log('simply-digital: message failed: ' + JSON.stringify(error));
  });
}

function sendSunTimes(position) {
  var date = new Date();
  date.setHours(12, 0, 0, 0);
  var latitude = position.coords.latitude;
  var longitude = position.coords.longitude;
  var today = SunTimes.calculate(date, latitude, longitude);
  var forecast = [];
  for (var day = 1; day < SUN_FORECAST_DAYS; day++) {
    date.setDate(date.getDate() + 1);
    var result = SunTimes.calculate(date, latitude, longitude);
    var sunrise = result.sunrise + 1;
    var sunset = result.sunset + 1;
    // Eight bytes per day fit the watch inbox. Zero represents no sun event.
    forecast.push(result.date & 255, (result.date >>> 8) & 255,
        (result.date >>> 16) & 255, result.date >>> 24,
        sunrise & 255, sunrise >>> 8, sunset & 255, sunset >>> 8);
  }
  sendToWatch({
    'SUNRISE_MINUTES': today.sunrise,
    'SUNSET_MINUTES': today.sunset,
    'SUN_DATE': today.date,
    'SUN_FORECAST': forecast
  });
}

function requestSunTimes() {
  if (requestInProgress) {
    return;
  }
  requestInProgress = true;
  var pending = true;
  // The native timeout may not cover a permission prompt or a missing callback.
  var deadline = setTimeout(function() {
    if (finishRequest()) {
      console.log('simply-digital: no location callback before deadline');
    }
  }, LOCATION_DEADLINE_MS);

  function finishRequest() {
    if (!pending) {
      return false;
    }
    pending = false;
    clearTimeout(deadline);
    requestInProgress = false;
    return true;
  }

  try {
    navigator.geolocation.getCurrentPosition(function(position) {
      if (!finishRequest()) {
        return;
      }
      try {
        sendSunTimes(position);
      } catch (error) {
        console.log('simply-digital: could not send sun times: ' + error.message);
      }
    }, function(error) {
      if (finishRequest()) {
        console.log('simply-digital: location unavailable (' + error.code + ')');
      }
    }, {
      enableHighAccuracy: false,
      maximumAge: LOCATION_MAX_AGE_MS,
      timeout: LOCATION_TIMEOUT_MS
    });
  } catch (error) {
    if (finishRequest()) {
      console.log('simply-digital: location request failed to start');
    }
  }
}

Pebble.addEventListener('ready', function() {
  sendToWatch({'JS_READY': 1});
});

Pebble.addEventListener('appmessage', function(event) {
  if (event.payload && event.payload.REQUEST_SUN) {
    requestSunTimes();
  }
});
