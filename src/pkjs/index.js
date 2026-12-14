// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

var SunTimes = require('./sun_times');
var LOCATION_MAX_AGE_MS = 6 * 60 * 60 * 1000;
var LOCATION_TIMEOUT_MS = 15000;
var LOCATION_DEADLINE_MS = 45000;
var SUN_FORECAST_DAYS = 7;
var NOTIFICATIONS_PLUGIN_UUID = '00000000-0000-0000-0001-000000000005';
var NOTIFICATION_COUNT_LIMIT = 200;
var NOTIFICATION_COUNT_UNAVAILABLE = -1;
var NOTIFICATION_RETRY_MS = 2000;
var NOTIFICATION_MAX_RETRY_MS = 30000;
var NOTIFICATION_ACK_TIMEOUT_MS = 5000;
var DISPLAY_MAX_SETTING = 0x1FFFFFFF;
var BACKLIGHT_COLOR_MASK = 0xFFFFFF;
var BACKLIGHT_TIMEOUT_MS = 6000;
var BACKLIGHT_RETRY_MS = 250;
var requestInProgress = false;
var notificationSource = null;
var latestNotificationCount = null;
var deliveredNotificationCount = null;
var notificationDelivery = null;
var notificationRetryDelay = NOTIFICATION_RETRY_MS;
var nextBacklightRequestId;
var pendingBacklightRequest = null;

function sendToWatch(payload) {
  Pebble.sendAppMessage(payload, function() {
    console.log('simply-digital: message sent');
  }, function(error) {
    console.log('simply-digital: message failed: ' + JSON.stringify(error));
  });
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
      }, notificationRetryDelay)
    };
    notificationRetryDelay = Math.min(notificationRetryDelay * 2, NOTIFICATION_MAX_RETRY_MS);
  }

  delivery.timer = setTimeout(retry, NOTIFICATION_ACK_TIMEOUT_MS);
  try {
    Pebble.sendAppMessage({'NOTIFICATION_COUNT': count}, function() {
      if (!finish()) {
        return;
      }
      deliveredNotificationCount = count;
      notificationRetryDelay = NOTIFICATION_RETRY_MS;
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
  notificationRetryDelay = NOTIFICATION_RETRY_MS;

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
