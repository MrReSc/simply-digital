// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

var SunTimes = require('./sun_times');
var LOCATION_MAX_AGE_MS = 6 * 60 * 60 * 1000;
var LOCATION_TIMEOUT_MS = 15000;
var LOCATION_DEADLINE_MS = 45000;
var SUN_FORECAST_DAYS = 7;
var SUN_LOCATION_STORAGE_KEY = 'sunLocation';
// Give PebbleKit time to report its own AppMessage timeout first.
var APP_MESSAGE_ACK_TIMEOUT_MS = 12000;
var NOTIFICATIONS_PLUGIN_UUID = '00000000-0000-0000-0001-000000000005';
var NOTIFICATION_COUNT_LIMIT = 200;
var NOTIFICATION_COUNT_UNAVAILABLE = -1;
var NOTIFICATION_RETRY_DELAYS_MS = [2000, 4000, 8000, 5 * 60 * 1000];
var DISPLAY_MAX_SETTING = 0x7FFFFFFF;
var BACKLIGHT_COLOR_MASK = 0xFFFFFF;
var BACKLIGHT_TIMEOUT_MS = 6000;
var BACKLIGHT_RETRY_MS = 250;
var sunLocation = loadSunLocation();
var cancelLocationRequest = null;
var sunDelivery = null;
var notificationSource = null;
var latestNotificationCount = null;
var deliveredNotificationCount = null;
var notificationDelivery = null;
var notificationRetryIndex = 0;
var nextBacklightRequestId;
var pendingBacklightRequest = null;

function sendToWatch(payload, onResult) {
  function failed(error) {
    console.log('simply-digital: message failed: ' + JSON.stringify(error));
    if (onResult) {
      onResult(false);
    }
  }

  try {
    Pebble.sendAppMessage(payload, function() {
      console.log('simply-digital: message sent');
      if (onResult) {
        onResult(true);
      }
    }, failed);
  } catch (error) {
    failed(error);
  }
}

function isDisplaySetting(value) {
  return Number.isInteger(value) && value >= 0 && value <= DISPLAY_MAX_SETTING;
}

function isBacklightColor(value) {
  return Number.isInteger(value) && value >= 0 && value <= BACKLIGHT_COLOR_MASK;
}

function finishBacklightRequest(request, reply) {
  if (pendingBacklightRequest !== request) {
    return;
  }
  pendingBacklightRequest = null;
  clearTimeout(request.timeout);
  request.respond(reply);
}

function configMessage(event) {
  var message = event.data || {};
  if (message.type === 'getSunLocation') {
    event.respond({ok: true, coordinates: sunLocation.coordinates});
    return;
  }
  if (message.type === 'setSunLocation') {
    setSunLocation(message.coordinates, event.respond.bind(event));
    return;
  }
  var writing = message.type === 'setBacklight';
  if ((!writing && message.type !== 'getBacklight') ||
      (writing && (!isDisplaySetting(message.setting) ||
       (message.customColor !== undefined && !isBacklightColor(message.customColor))))) {
    event.respond({ok: false, error: 'invalid'});
    return;
  }
  if (pendingBacklightRequest) {
    event.respond({ok: false, error: 'busy'});
    return;
  }

  if (nextBacklightRequestId === undefined) {
    nextBacklightRequestId = Date.now() % 0x40000000;
  }
  var payload = {BACKLIGHT_REQUEST_ID: ++nextBacklightRequestId};
  if (writing) {
    payload.BACKLIGHT_SETTING = message.setting;
    if (message.customColor !== undefined) {
      payload.BACKLIGHT_CUSTOM_COLOR = message.customColor;
    }
  }
  var request = {
    id: payload.BACKLIGHT_REQUEST_ID,
    respond: function(reply) { event.respond(reply); }
  };
  pendingBacklightRequest = request;
  request.timeout = setTimeout(function() {
    finishBacklightRequest(request, {ok: false, error: 'connection'});
  }, BACKLIGHT_TIMEOUT_MS);

  function send(retry) {
    if (pendingBacklightRequest !== request) {
      return;
    }
    try {
      Pebble.sendAppMessage(payload, function() {}, function() {
        // Other watchface messages can briefly occupy the connection.
        if (retry && pendingBacklightRequest === request) {
          setTimeout(function() { send(false); }, BACKLIGHT_RETRY_MS);
        } else {
          finishBacklightRequest(request, {ok: false, error: 'connection'});
        }
      });
    } catch (error) {
      finishBacklightRequest(request, {ok: false, error: 'connection'});
    }
  }
  send(true);
}

function sendNotificationCount() {
  if (notificationDelivery || latestNotificationCount === deliveredNotificationCount) {
    return;
  }
  var count = latestNotificationCount;
  var delivery = {};
  notificationDelivery = delivery;

  function finish() {
    // A callback from before a timeout or reconnect can arrive during a newer send.
    if (notificationDelivery !== delivery) {
      return false;
    }
    clearTimeout(delivery.timer);
    notificationDelivery = null;
    return true;
  }

  function retry() {
    if (!finish()) {
      return;
    }
    // The watch may have received the value even if its acknowledgement was lost.
    deliveredNotificationCount = null;
    notificationDelivery = {
      timer: setTimeout(function() {
        notificationDelivery = null;
        sendNotificationCount();
      }, NOTIFICATION_RETRY_DELAYS_MS[notificationRetryIndex])
    };
    notificationRetryIndex = Math.min(notificationRetryIndex + 1, NOTIFICATION_RETRY_DELAYS_MS.length - 1);
  }

  delivery.timer = setTimeout(retry, APP_MESSAGE_ACK_TIMEOUT_MS);
  try {
    Pebble.sendAppMessage({'NOTIFICATION_COUNT': count}, function() {
      if (!finish()) {
        return;
      }
      deliveredNotificationCount = count;
      notificationRetryIndex = 0;
      sendNotificationCount();
    }, retry);
  } catch (error) {
    retry();
  }
}

function setNotificationsEnabled(enabled) {
  if (notificationDelivery) {
    clearTimeout(notificationDelivery.timer);
    notificationDelivery = null;
  }
  deliveredNotificationCount = null;
  notificationRetryIndex = 0;

  if (!enabled) {
    var previousSource = notificationSource;
    notificationSource = null;
    latestNotificationCount = null;
    if (previousSource && previousSource.subscription) {
      previousSource.subscription.unsubscribe();
    }
    return;
  }
  if (typeof Pebble.subscribeToSource !== 'function') {
    return;
  }
  if (notificationSource && notificationSource.subscription) {
    sendNotificationCount();
    return;
  }
  var source = {};
  notificationSource = source;

  function markCountUnavailable() {
    if (notificationSource === source) {
      latestNotificationCount = NOTIFICATION_COUNT_UNAVAILABLE;
      sendNotificationCount();
    }
  }

  try {
    source.subscription = Pebble.subscribeToSource({
      category: 'notifications',
      item: 'notification',
      plugin: NOTIFICATIONS_PLUGIN_UUID,
      properties: [],
      limit: NOTIFICATION_COUNT_LIMIT,
      onData: function(update) {
        if (notificationSource !== source) {
          return;
        }
        // Pebble can fall back to another provider if its built-in source is absent.
        if (!update || update.pluginUuid !== NOTIFICATIONS_PLUGIN_UUID ||
            !Array.isArray(update.instances)) {
          markCountUnavailable();
          return;
        }
        latestNotificationCount = Math.min(update.instances.length, NOTIFICATION_COUNT_LIMIT);
        sendNotificationCount();
      },
      onError: markCountUnavailable
    });
  } catch (error) {
    markCountUnavailable();
  }
}

function validSunLocation(coordinates) {
  return coordinates === null ||
      (!!coordinates && SunTimes.isValidCoordinates(coordinates.latitude, coordinates.longitude));
}

function loadSunLocation() {
  try {
    var saved = JSON.parse(localStorage.getItem(SUN_LOCATION_STORAGE_KEY));
    if (saved && validSunLocation(saved.coordinates)) {
      return {coordinates: saved.coordinates, refreshPending: saved.refreshPending === true};
    }
  } catch (error) {
    // Older installations and unreadable settings both start in automatic mode.
  }
  return {coordinates: null, refreshPending: false};
}

function saveSunLocation(coordinates, refreshPending) {
  localStorage.setItem(SUN_LOCATION_STORAGE_KEY, JSON.stringify({
    coordinates: coordinates,
    refreshPending: refreshPending
  }));
}

function setSunLocation(coordinates, respond) {
  if (!validSunLocation(coordinates)) {
    respond({ok: false, error: 'invalid'});
    return;
  }
  var previous = sunLocation.coordinates;
  if (coordinates !== null) {
    coordinates = {latitude: coordinates.latitude, longitude: coordinates.longitude};
  }
  var same = previous === coordinates || (previous && coordinates &&
      previous.latitude === coordinates.latitude && previous.longitude === coordinates.longitude);
  if (!same) {
    try {
      saveSunLocation(coordinates, true);
    } catch (error) {
      respond({ok: false, error: 'storage'});
      return;
    }
    sunLocation = {coordinates: coordinates, refreshPending: true};
    if (cancelLocationRequest) {
      cancelLocationRequest();
    }
  }
  respond({ok: true, coordinates: sunLocation.coordinates});
  if (sunLocation.refreshPending) {
    requestSunTimes();
  }
}

function sendSunTimes(coordinates, location) {
  var date = new Date();
  date.setHours(12, 0, 0, 0);
  var latitude = coordinates.latitude;
  var longitude = coordinates.longitude;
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
  var delivery = {};
  sunDelivery = delivery;

  function finishDelivery(sent) {
    if (sunDelivery !== delivery) {
      return;
    }
    clearTimeout(delivery.timeout);
    sunDelivery = null;
    if (sunLocation !== location) {
      // Finish the transfer before sending the newly selected location.
      requestSunTimes();
    } else if (sent && location.refreshPending) {
      try {
        saveSunLocation(location.coordinates, false);
        location.refreshPending = false;
      } catch (error) {
        console.log('simply-digital: could not record sun times delivery');
      }
    }
  }

  delivery.timeout = setTimeout(function() {
    finishDelivery(false);
  }, APP_MESSAGE_ACK_TIMEOUT_MS);
  sendToWatch({
    'SUNRISE_MINUTES': today.sunrise,
    'SUNSET_MINUTES': today.sunset,
    'SUN_DATE': today.date,
    'SUN_FORECAST': forecast
  }, finishDelivery);
}

function requestSunTimes() {
  if (cancelLocationRequest || sunDelivery) {
    return;
  }
  var location = sunLocation;
  if (location.coordinates) {
    sendSunTimes(location.coordinates, location);
    return;
  }
  // The native timeout may not cover a permission prompt or a missing callback.
  var deadline = setTimeout(function() {
    if (finishRequest()) {
      console.log('simply-digital: no location callback before deadline');
    }
  }, LOCATION_DEADLINE_MS);

  function finishRequest() {
    if (cancelLocationRequest !== finishRequest) {
      return false;
    }
    cancelLocationRequest = null;
    clearTimeout(deadline);
    return true;
  }

  cancelLocationRequest = finishRequest;
  try {
    navigator.geolocation.getCurrentPosition(function(position) {
      if (!finishRequest()) {
        return;
      }
      try {
        sendSunTimes(position.coords, location);
      } catch (error) {
        console.log('simply-digital: could not send sun times: ' + error.message);
      }
    }, function(error) {
      if (finishRequest()) {
        var detail = error && error.code !== undefined ? ' (' + error.code + ')' : '';
        console.log('simply-digital: location unavailable' + detail);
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
  sendToWatch({'JS_READY': 1}, function() {
    if (sunLocation.refreshPending) {
      requestSunTimes();
    }
  });
});

Pebble.addEventListener('appmessage', function(event) {
  var payload = event.payload || {};
  if (pendingBacklightRequest && payload.BACKLIGHT_REQUEST_ID === pendingBacklightRequest.id) {
    var customColor = payload.BACKLIGHT_CUSTOM_COLOR;
    if (payload.BACKLIGHT_STATUS === 0 && isDisplaySetting(payload.BACKLIGHT_SETTING) &&
        (customColor === undefined || isBacklightColor(customColor))) {
      finishBacklightRequest(pendingBacklightRequest, {
        ok: true,
        setting: payload.BACKLIGHT_SETTING,
        darkModes: payload.DISPLAY_DARK_MODES & 3,
        customColor: customColor === undefined ? payload.BACKLIGHT_SETTING & BACKLIGHT_COLOR_MASK : customColor
      });
    } else {
      finishBacklightRequest(pendingBacklightRequest, {
        ok: false,
        error: payload.BACKLIGHT_STATUS === 2 ? 'storage' : 'invalid'
      });
    }
  }
  if (payload.REQUEST_SUN) {
    requestSunTimes();
  }
  if (payload.NOTIFICATION_ENABLED === 0 || payload.NOTIFICATION_ENABLED === 1) {
    setNotificationsEnabled(payload.NOTIFICATION_ENABLED === 1);
  }
});

Pebble.addEventListener('configmessage', configMessage);
