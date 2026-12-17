// SPDX-FileCopyrightText: 2026 MrReSc
// SPDX-License-Identifier: Apache-2.0

'use strict';

(() => {
  const handlers = new Map();
  const emit = (name, data) => (handlers.get(name) || []).forEach(handler => handler(data));
  // Start with YY-MM-DD so loading has to restore a non-default date format.
  let setting = 0x10D33B08 | (2 << 29);
  let customColor = 0xFFB000;
  let watchWrites = 0;
  let storageFull = false;
  let darkModes = 0;
  let holdWrite = false;
  let pendingReply;
  let rejectLocationRead = true;
  let phoneLocationRequests = 0;
  const forecasts = [];

  Object.defineProperty(navigator, 'geolocation', {value: {
    getCurrentPosition(success, failure) {
      phoneLocationRequests++;
      failure({code: 1});
    }
  }});

  window.Pebble = {
    addEventListener(name, handler) {
      handlers.set(name, [...(handlers.get(name) || []), handler]);
    },
    sendMessage(target, data) {
      if (target !== 'pkjs') {
        return Promise.reject(new Error('Unexpected settings message target'));
      }
      if (data.type === 'getSunLocation' && rejectLocationRead) {
        rejectLocationRead = false;
        return Promise.reject(new Error('Bridge unavailable'));
      }
      return new Promise(resolve => {
        emit('configmessage', {
          data: JSON.parse(JSON.stringify(data)),
          respond: value => resolve(JSON.parse(JSON.stringify(value)))
        });
      });
    },
    sendAppMessage(payload, acknowledge) {
      queueMicrotask(() => acknowledge());
      if (payload.SUN_FORECAST) {
        forecasts.push(payload);
      }
      if (payload.BACKLIGHT_REQUEST_ID === undefined) {
        return;
      }
      const writing = payload.BACKLIGHT_SETTING !== undefined;
      const rejected = writing && storageFull;
      if (writing) {
        watchWrites++;
      }
      if (writing && !rejected) {
        setting = payload.BACKLIGHT_SETTING;
        customColor = payload.BACKLIGHT_CUSTOM_COLOR;
      }
      const reply = {payload: {
        BACKLIGHT_REQUEST_ID: payload.BACKLIGHT_REQUEST_ID,
        BACKLIGHT_STATUS: rejected ? 2 : 0,
        BACKLIGHT_SETTING: setting,
        BACKLIGHT_CUSTOM_COLOR: customColor,
        DISPLAY_DARK_MODES: darkModes
      }};
      const sendReply = () => emit('appmessage', reply);
      if (writing && holdWrite) {
        holdWrite = false;
        pendingReply = sendReply;
      } else {
        queueMicrotask(sendReply);
      }
    }
  };

  const find = id => document.getElementById(id);
  const pause = delay => new Promise(resolve => setTimeout(resolve, delay));

  function expect(condition, reason) {
    if (!condition) {
      throw new Error(reason);
    }
  }

  async function until(condition, reason, timeout = 2000) {
    const deadline = Date.now() + timeout;
    while (!condition() && Date.now() < deadline) {
      await pause(20);
    }
    expect(condition(), reason);
  }

  function change(id, value) {
    const input = find(id);
    if (typeof value === 'boolean') {
      input.checked = value;
    } else {
      input.value = value;
    }
    input.dispatchEvent(new Event('change', {bubbles: true}));
  }

  function edit(id, value) {
    const input = find(id);
    input.value = value;
    input.dispatchEvent(new Event('input', {bubbles: true}));
  }

  const visiblePreview = () => {
    const shown = [...find('preview').querySelectorAll('img')].filter(image => !image.hidden);
    return shown.length === 1 ? shown[0].dataset.layout + '/' + shown[0].dataset.format : 'none';
  };
  const watchApplied = () => find('status').textContent === 'Applied to watch';
  const locationSaved = () => find('location-status').textContent.startsWith('Saved on phone.');

  window.addEventListener('load', async () => {
    const passed = [];
    try {
      emit('ready', {target: 'pkjs'});
      await until(() => !find('settings').disabled, 'Watch settings did not load');
      const connectionStatus = find('status').parentElement;
      expect(find('settings').nextElementSibling === find('sun-location') &&
          find('sun-location').nextElementSibling === connectionStatus && !connectionStatus.nextElementSibling,
          'Location and connection status are in the wrong order');
      expect(find('status').textContent === 'Connected to watch', 'Connection status was not displayed');
      expect(find('light-theme').checked && find('notifications').checked, 'Stored settings were not shown');
      expect(find('date-ymd').checked, 'Stored date format was not shown');
      expect(visiblePreview() === 'notifications/2', 'Wrong preview at startup');
      await until(() => find('save-location').textContent === 'Try again', 'Failed location read could not be retried');
      find('save-location').click();
      await until(() => !find('location-fields').disabled, 'Location read did not recover');
      expect(!find('manual-location').checked && find('coordinates').hidden && find('location-actions').hidden,
          'Wrong default location');
      passed.push('Loads watch settings and recovers from a failed location read');

      change('enabled', true);
      await until(watchApplied, 'Backlight toggle was not applied');
      expect(!find('colors').hidden, 'Backlight controls are hidden');
      const red = [...find('presets').children].find(button => button.textContent === 'Red');
      red.click();
      await until(() => watchApplied() && (setting & 0xFFFFFF) === 0xFF0000, 'Red preset was not applied');
      expect(red.getAttribute('aria-pressed') === 'true', 'Preset selection was not reflected');
      const beforeInvalidHex = watchWrites;
      edit('hex', '#F00');
      await pause(300);
      expect(!find('hex-error').hidden && watchWrites === beforeInvalidHex, 'Incomplete hex color was sent');
      edit('hex', '#00feda');
      await until(() => watchApplied() && customColor === 0x00FEDA, 'Custom color was not applied');
      expect(red.getAttribute('aria-pressed') === 'false' && find('hex-error').hidden, 'Invalid color state remained');
      change('blue', '128');
      await until(() => watchApplied() && customColor === 0x00FE80, 'Changing a color channel did not apply it');
      expect(find('hex').value === '#00FE80', 'Color fields became inconsistent');
      passed.push('Applies presets, validates hex colors and synchronises the color controls');

      holdWrite = true;
      change('dark-theme', true);
      await until(() => pendingReply, 'Dark theme was not sent');
      const firstWrite = watchWrites;
      change('notifications', false);
      expect(watchWrites === firstWrite, 'A second write was sent before the first reply');
      pendingReply();
      pendingReply = null;
      await until(() => watchApplied() && (setting & (1 << 27)) !== 0, 'Edit made during a write was lost');
      expect(find('preview').classList.contains('dark') && visiblePreview() === 'battery/2',
          'Preview did not follow new settings');
      passed.push('Applies the latest edits when a previous write is awaiting its reply');

      holdWrite = true;
      change('notifications', true);
      await until(() => pendingReply, 'Notification setting was not sent');
      await until(() => !find('retry').hidden && find('status').textContent.includes('Could not confirm'),
          'A missing reply did not offer a retry', 8500);
      find('retry').click();
      await until(watchApplied, 'Retry did not confirm the saved setting');
      pendingReply();
      pendingReply = null;
      expect(watchApplied(), 'A late reply changed the result');
      passed.push('Offers a retry when a saved setting cannot be confirmed');

      const previousSetting = setting;
      storageFull = true;
      change('quiet-theme', true);
      await until(() => !find('retry').hidden && find('status').textContent.includes('could not save'),
          'A storage error was not reported');
      expect(setting === previousSetting && find('quiet-theme').checked, 'The pending selection was lost');
      storageFull = false;
      darkModes = 1;
      find('retry').click();
      await until(() => watchApplied() && ((setting >> 25) & 3) === 2, 'Retry did not save Quiet Time');
      expect(find('preview').classList.contains('dark'), 'Active Quiet Time did not darken the preview');
      passed.push('Preserves the selected theme after a watch storage error and retries it');

      for (const [mode, theme, dark] of [[1, 'sunset', false], [2, 'quiet', false], [2, 'sunset', true]]) {
        darkModes = mode;
        const writes = watchWrites;
        change(theme + '-theme', true);
        await until(() => watchWrites > writes && watchApplied(), 'Theme did not reach the watch');
        expect(find('preview').classList.contains('dark') === dark,
            `Wrong ${theme} preview for watch flags ${mode}`);
      }
      passed.push('Distinguishes Quiet Time from sunset in the theme preview');

      for (const [id, format] of [['date-mdy', 1], ['date-dmy', 0]]) {
        change(id, true);
        expect(visiblePreview() === 'notifications/' + format, `Preview did not show date format ${format}`);
        await until(() => watchApplied() && (setting >>> 29) === format, `Date format ${format} was not applied`);
      }
      passed.push('Applies the date format and shows it in the preview');

      find('manual-location').click();
      expect(!find('coordinates').hidden && !find('save-location').hidden, 'Manual controls did not appear');
      expect(find('latitude').placeholder === '47.19669' && find('longitude').placeholder === '7.59655' &&
          find('latitude').title.includes('Enter Technikwelt Solothurn') &&
          find('longitude').title.includes('Enter Technikwelt Solothurn') &&
          find('latitude').value === '' && find('longitude').value === '',
          'Museum examples are missing or have filled the coordinate fields');
      edit('latitude', '91');
      edit('longitude', '174.7633');
      find('save-location').click();
      expect(find('latitude').getAttribute('aria-invalid') === 'true' && forecasts.length === 0,
          'Invalid latitude was accepted');
      expect(find('location-status').textContent === '' && document.activeElement === find('latitude'),
          'The invalid field should receive focus without a message');
      edit('latitude', '-36,8485');
      find('save-location').click();
      await until(() => locationSaved() && forecasts.length === 1, 'Manual save did not send a forecast');
      const manual = await Pebble.sendMessage('pkjs', {type: 'getSunLocation'});
      expect(manual.coordinates.latitude === -36.8485 && manual.coordinates.longitude === 174.7633,
          'Coordinates were not saved as entered');
      expect(phoneLocationRequests === 0 && forecasts[0].SUN_FORECAST.length === 48,
          'Manual mode used geolocation or sent an incomplete forecast');
      find('manual-location').click();
      expect(find('location-actions').hidden, 'Switching off manual location showed a status message');
      await until(() => !find('location-fields').disabled && phoneLocationRequests === 1,
          'Switching off manual location did not immediately resume automatic mode');
      const automatic = await Pebble.sendMessage('pkjs', {type: 'getSunLocation'});
      expect(automatic.coordinates === null && find('coordinates').hidden && find('location-actions').hidden,
          'Automatic mode retained manual coordinates, controls or status');
      passed.push('Toggles manual location, saves coordinates without permission and restores automatic location');
    } catch (error) {
      await fetch('/result', {method: 'POST', body: JSON.stringify({passed, error: `${error.message}\n${error.stack}`})});
      return;
    }
    await fetch('/result', {method: 'POST', body: JSON.stringify({passed})});
  });
})();
