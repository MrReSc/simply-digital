# SPDX-FileCopyrightText: 2026 MrReSc
# SPDX-License-Identifier: Apache-2.0

import json
import os
import struct
import subprocess
import sys
import tempfile
from datetime import date, datetime, timedelta, timezone
from pathlib import Path
from time import monotonic, sleep
from zipfile import ZipFile

from PIL import Image


BUILD = Path(__file__).resolve().parents[1] / 'build'
BUNDLE = BUILD / 'simply-digital.pbw'
APP_COLOR = 0xFFB000
DARK = 1 << 25
SUNSET_THEME = 3 << 25
HIDE_NOTIFICATIONS = 1 << 27

SUN_AREA = (9, 192, 192, 223)
HEADER_VALUE = (34, 15, 96, 35)
BATTERY_ICON = (9, 42, 33, 56)
LOW_BADGE = (34, 42, 58, 56)
TIME_FORMAT = (166, 42, 192, 56)
CLOCK_DIGITS = (9, 57, 192, 156)
STEPS_VALUE = (34, 168, 96, 190)
HEART_VALUE = (130, 168, 191, 190)
# Emery shows the peek in the lowest 59 rows.
PEEK_AREA = (0, 169, 200, 228)
ABOVE_PEEK = (0, 0, 200, 169)
BACKGROUND = (0, 0)
BLACK = (0, 0, 0)
WHITE = (255, 255, 255)


def date_code(day):
    return day.year * 10000 + day.month * 100 + day.day


def pixels(image, box):
    return image.crop(box).tobytes()


class Emery:
    def __init__(self, directory, state):
        self.directory = directory
        self.env = dict(os.environ, TZ='UTC', TMPDIR=str(state))
        data_home = Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share')
        sdks = data_home / 'pebble-sdk' / 'SDKs'
        if sys.platform.startswith('linux') and sdks.is_dir() and not (Path.home() / '.pebble-sdk').exists():
            # Use the installed SDKs with a fresh emulator flash.
            test_sdk = state / 'pebble-sdk'
            # The CLI can initialise its account directory from two startup threads.
            (test_sdk / 'oauth_firebase').mkdir(parents=True)
            (test_sdk / 'SDKs').symlink_to(sdks, target_is_directory=True)
            self.env['XDG_DATA_HOME'] = str(state)
        with ZipFile(BUNDLE) as bundle:
            metadata = json.loads(bundle.read('appinfo.json'))
        self.uuid = metadata['uuid']
        self.keys = metadata['messageKeys']
        self.request_id = 1

    def command(self, command, *args):
        result = subprocess.run(
            ['pebble', command, '--emulator', 'emery', '--vnc', *map(str, args)],
            cwd=self.directory, env=self.env, timeout=35, capture_output=True, text=True)
        with (self.directory / 'commands.log').open('a') as log:
            print(command, *args, file=log)
            log.write(result.stdout)
            log.write(result.stderr)
        if result.returncode:
            raise AssertionError(f'{command} failed.\n{result.stdout}{result.stderr}')

    def message(self, **fields):
        arguments = []
        for kind, option in ((int, '--int'), (str, '--string'), (bytes, '--bytes')):
            values = [
                f'{self.keys[name]}={value.hex() if kind is bytes else value}'
                for name, value in fields.items() if isinstance(value, kind)
            ]
            if values:
                arguments.extend([option, *values])
        self.command('send-app-message', '--app-uuid', self.uuid, *arguments)

    def select_display(self, options=0):
        self.message(BACKLIGHT_REQUEST_ID=self.request_id, BACKLIGHT_SETTING=options | APP_COLOR,
                     BACKLIGHT_CUSTOM_COLOR=APP_COLOR)
        self.request_id += 1

    def set_time(self, day, hour=18, minute=7, second=5):
        instant = datetime(day.year, day.month, day.day, hour, minute, second, tzinfo=timezone.utc)
        self.command('emu-set-time', int(instant.timestamp()))

    def screen(self, name, expect=None):
        path = self.directory / f'{name}.png'
        deadline = monotonic() + 6
        sleep(0.5)
        while True:
            self.command('screenshot', '--no-open', path.name)
            with Image.open(path) as image:
                assert image.size == (200, 228), f'Unexpected screen size in {path}'
                frame = image.convert('RGB')
            if expect is None or expect(frame):
                return frame
            if monotonic() >= deadline:
                raise AssertionError(f'Unexpected screen state in {path}')
            sleep(0.3)


def check_forecast(watch, today):
    watch.select_display()
    watch.message(SUN_DATE=date_code(today), SUNRISE_MINUTES=-1, SUNSET_MINUTES=-1)
    empty = pixels(watch.screen('sun-empty', lambda frame: frame.getpixel(BACKGROUND) == WHITE), SUN_AREA)
    tomorrow = today + timedelta(days=1)
    forecast = b''.join(
        struct.pack('<IHH', date_code(today + timedelta(days=offset)), 540 + offset + 1, 960 + offset + 1)
        for offset in range(1, 7)
    )
    current = dict(SUN_DATE=date_code(today), SUNRISE_MINUTES=540, SUNSET_MINUTES=960, SUN_FORECAST=forecast)
    watch.message(**current)
    shown = pixels(watch.screen('sun-today', lambda frame: pixels(frame, SUN_AREA) != empty), SUN_AREA)

    invalid_messages = (
        ('type', dict(SUNRISE_MINUTES='07:30', SUNSET_MINUTES=1020)),
        ('size', dict(SUNRISE_MINUTES=450, SUNSET_MINUTES=b'\x02')),
        ('range', dict(SUNRISE_MINUTES=1440, SUNSET_MINUTES=1020)),
        ('partial', dict(SUNRISE_MINUTES=-1, SUNSET_MINUTES=1020)),
        ('date', dict(SUN_DATE=date_code(tomorrow), SUNRISE_MINUTES=450)),
        ('forecast-length', dict(SUNRISE_MINUTES=450, SUN_FORECAST=forecast[:-1])),
        ('forecast-order', dict(SUNRISE_MINUTES=450, SUN_FORECAST=forecast[:8] * 6)),
    )
    for name, changes in invalid_messages:
        watch.message(**(current | changes))
        actual = pixels(watch.screen(f'sun-rejected-{name}'), SUN_AREA)
        assert actual == shown, f'An invalid sun message changed the display ({name})'

    watch.message(SUN_DATE=date_code(today), SUNRISE_MINUTES=-1, SUNSET_MINUTES=-1)
    watch.screen('sun-no-events', lambda frame: pixels(frame, SUN_AREA) == empty)
    watch.message(**current)
    watch.screen('sun-restored', lambda frame: pixels(frame, SUN_AREA) == shown)

    watch.command('install', BUNDLE)
    watch.screen('sun-cache-after-reload', lambda frame: pixels(frame, SUN_AREA) == shown)
    watch.set_time(tomorrow, minute=8)
    cached = pixels(watch.screen('sun-from-cache', lambda frame: pixels(frame, SUN_AREA) not in (empty, shown)), SUN_AREA)
    watch.message(SUN_DATE=date_code(tomorrow), SUNRISE_MINUTES=541, SUNSET_MINUTES=961)
    assert pixels(watch.screen('sun-tomorrow-reference'), SUN_AREA) == cached, 'Date rollover used the wrong forecast'
    print('PASS Sun message validation, polar days and date rollover after reloading the cache', flush=True)


def check_notifications_and_battery(watch):
    def has_warning(frame):
        return len(frame.crop(LOW_BADGE).getcolors()) > 1

    watch.select_display()
    watch.command('emu-battery', '--percent', 10)
    watch.message(NOTIFICATION_COUNT=-1)
    empty = pixels(watch.screen('status-without-count'), HEADER_VALUE)
    watch.message(NOTIFICATION_COUNT=0)
    zero = pixels(watch.screen('status-count-zero', lambda frame: pixels(frame, HEADER_VALUE) != empty), HEADER_VALUE)
    watch.message(NOTIFICATION_COUNT=200)
    capped = pixels(watch.screen('status-count-limit', lambda frame: pixels(frame, HEADER_VALUE) not in (empty, zero)), HEADER_VALUE)
    watch.message(NOTIFICATION_COUNT=201)
    assert pixels(watch.screen('status-invalid-count'), HEADER_VALUE) == capped, 'Out-of-range count changed the display'
    watch.message(NOTIFICATION_COUNT=-1)
    watch.screen('status-count-unavailable', lambda frame: pixels(frame, HEADER_VALUE) == empty)

    watch.command('emu-battery', '--percent', 9)
    low = watch.screen('battery-low', has_warning)
    assert {color for _, color in low.crop(BATTERY_ICON).getcolors()} == {BLACK, WHITE}, 'The low battery icon is tinted'
    watch.command('emu-battery', '--percent', 10)
    watch.screen('battery-at-threshold', lambda frame: not has_warning(frame))

    watch.select_display(DARK | HIDE_NOTIFICATIONS)
    dark = watch.screen('status-battery-layout', lambda frame: frame.getpixel(BACKGROUND) == BLACK)
    battery_value = pixels(dark, HEADER_VALUE)
    watch.message(NOTIFICATION_COUNT=42)
    assert pixels(watch.screen('status-hidden-count'), HEADER_VALUE) == battery_value, 'A count changed the battery layout'
    watch.command('emu-battery', '--percent', 9)
    low = watch.screen('status-battery-low', lambda frame: pixels(frame, HEADER_VALUE) != battery_value)
    assert not has_warning(low), 'The battery layout shows its percentage and needs no label'
    watch.command('emu-battery', '--percent', 100)
    full = watch.screen('status-full-battery', lambda frame: pixels(frame, HEADER_VALUE) != battery_value)
    battery_value = pixels(full, HEADER_VALUE)
    watch.command('install', BUNDLE)
    restored = watch.screen('status-settings-restored', lambda frame: frame.getpixel(BACKGROUND) == BLACK)
    assert pixels(restored, HEADER_VALUE) == battery_value, 'Display settings were lost on reload'
    print('PASS Notification delivery, low battery threshold and saved display settings', flush=True)


def check_time_theme_and_health(watch, day):
    watch.select_display(SUNSET_THEME)
    watch.screen('theme-after-sunset', lambda frame: frame.getpixel(BACKGROUND) == BLACK)
    watch.command('emu-time-format', '--format', '24h')
    watch.set_time(day, hour=13, minute=6, second=58)
    sleep(3)
    light = watch.screen('theme-day-24h', lambda frame: frame.getpixel(BACKGROUND) == WHITE)
    format_24h = pixels(light, TIME_FORMAT)
    digits_24h = pixels(light, CLOCK_DIGITS)

    watch.command('emu-time-format', '--format', '12h')
    watch.set_time(day, hour=13, minute=6, second=58)
    sleep(3)
    clock_12h = watch.screen('clock-day-12h', lambda frame: pixels(frame, TIME_FORMAT) != format_24h)
    assert pixels(clock_12h, CLOCK_DIGITS) != digits_24h, 'Clock digits did not change to 12-hour time'
    watch.command('emu-time-format', '--format', '24h')
    watch.set_time(day, hour=13, minute=6, second=58)
    sleep(3)
    restored = watch.screen('clock-day-24h-restored', lambda frame: pixels(frame, TIME_FORMAT) == format_24h)
    assert pixels(restored, CLOCK_DIGITS) == digits_24h, 'Clock digits did not return to 24-hour time'

    watch.command('emu-steps', 0)
    before = watch.screen('health-initial')
    watch.command('emu-steps', 99999)
    steps = watch.screen('health-steps', lambda frame: pixels(frame, STEPS_VALUE) != pixels(before, STEPS_VALUE))
    assert steps.crop(HEART_VALUE).getextrema()[0] == (0, 255), 'The heart rate placeholder was not drawn'
    assert pixels(steps, HEART_VALUE) == pixels(before, HEART_VALUE), 'A step update changed the heart rate field'
    print('PASS Sunset theme, clock formats, step updates and the heart rate placeholder', flush=True)


def check_timeline_peek(watch, day):
    # The peek covers the lower rows on purpose, so everything above it must stay in place.
    watch.set_time(day)
    before = watch.screen('peek-before')
    watch.command('emu-set-timeline-quick-view', 'on')
    covered = watch.screen('peek-visible', lambda frame: pixels(frame, PEEK_AREA) != pixels(before, PEEK_AREA))
    assert pixels(covered, ABOVE_PEEK) == pixels(before, ABOVE_PEEK), 'Timeline Peek moved the face'
    watch.command('emu-set-timeline-quick-view', 'off')
    watch.screen('peek-hidden', lambda frame: frame.tobytes() == before.tobytes())
    print('PASS Timeline Peek covers only the lower rows and the face returns unchanged', flush=True)


def main():
    work = Path(tempfile.mkdtemp(prefix='emery-test-', dir=BUILD))
    print(f'Emulator screenshots and command log: {work}', flush=True)
    today = date(2030, 5, 21)
    with tempfile.TemporaryDirectory(prefix='state-', dir=work) as directory:
        watch = Emery(work, Path(directory))
        try:
            watch.command('emu-set-timeline-quick-view', 'off')
            watch.set_time(today)
            watch.command('install', BUNDLE)
            watch.screen('initial', lambda frame: frame.getpixel((4, 115)) != frame.getpixel(BACKGROUND))
            check_forecast(watch, today)
            check_notifications_and_battery(watch)
            check_time_theme_and_health(watch, today + timedelta(days=1))
            check_timeline_peek(watch, today + timedelta(days=1))
        finally:
            subprocess.run(['pebble', 'kill'], cwd=work, env=watch.env, check=False, timeout=20,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == '__main__':
    main()
