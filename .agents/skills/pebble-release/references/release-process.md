# Simply Digital release process

Follow this sequence for a release of this repository. Substitute the approved
version and release notes where shown.

## 1. Preconditions

1. Confirm the current branch, worktree changes, remote, latest release tag,
   and that the target version and tag do not already exist.
2. Preserve unrelated user changes. Stop if they overlap release files or make
   the release contents ambiguous.
3. Confirm explicit authorization before Git push, live Appstore publication,
   or `--replace-screenshots`. These operations are independent permissions.
4. Keep the application UUID and the `emery` target unchanged for an ordinary
   release.

## 2. Prepare the release

1. Update `package.json` to the approved semantic version.
2. Add concise English release notes to `STORE_LISTING.md`, retaining earlier
   release notes as history.
3. Make the approved product changes without editing the external skill
   submodule.
4. Review the diff and validate JSON before building.

While the release version is being confirmed, prepare the media and other work
that does not depend on it. Use the confirmed version for the release commit
and tag.

## 3. Build and verify in Emery

1. Run `pebble build` and verify that `build/simply-digital.pbw` exists and
   contains the intended version and UUID.
2. Start buffered log capture before installation, install on a clean Emery
   emulator when stale state is possible, and relaunch the watchface if the
   emulator remains in the launcher.
3. Exercise release-specific states. For battery presentation changes, inspect
   `0`, `73`, and `100` percent. Check cropping, positioning, colors, contrast,
   status-row visibility, and logs after every material visual change.
4. Stop the background log process when verification is complete.

### Build commands and emulator setup

Run the JavaScript tests and build from the repository root.

```bash
node --test tests/*.js &&
  pebble build &&
  unzip -p build/simply-digital.pbw appinfo.json
```

Also check the target platform in the bundle metadata. Start the emulator from
a directory under `build/` and pass the PBW path explicitly to keep emulator
state separate from the tracked `pb-emulator.json`. On a headless host, set
`SDL_VIDEODRIVER=dummy` and `SDL_AUDIODRIVER=dummy`. Use
`PYTHONUNBUFFERED=1 pebble logs --emulator emery` to flush messages to the
captured log.

For the clock area battery indicator, also check that the `LOW` label appears
at `9` percent and is absent at `10` percent. When testing 12-hour or 24-hour
format, set the emulated time after changing the format so the display updates.

## 4. Capture deterministic Store screenshots

Use these fixtures for the Store gallery:

- battery: `73%`
- steps: `12345`
- heart rate: `72 bpm`
- sunrise: `401` minutes (`06:41`)
- sunset: `1207` minutes (`20:07`)
- Timeline Quick View: off
- clock time: `06:07`
- sun date: the emulator's current local date as `YYYYMMDD`

After installation, set fixtures explicitly with the emulator commands rather
than relying on persisted state. Send sun values with message keys `10002`,
`10003`, and `10004` to application UUID
`cb6e0725-1a55-40fe-b12c-91047312f57f`.

On Emery, `pebble emu-heart-rate 72` sets the pulse of the simulated sensor.
The firmware takes an injected value at the next minute boundary of the watch
clock, and the watchface reads it on the same minute tick. Inject the value,
then set the clock to `06:06:58` on the fixture date. The BPM field shows `72`
about two seconds later, when the clock reaches `06:07`. This also works
after the clock moves back or jumps by days, so repeat the injection and the
clock setting for each fixture date. Without the clock change the value can
take minutes to appear, and after a jump by days it may not appear at all.
Setting the clock to the same minute again and again while polling keeps the
face from ever showing it. A reading stays valid for 15 minutes of watch time.

The step count returns to zero when the clock moves back. Set it with
`pebble emu-steps 12345` after the last clock change before the captures.
Screenshot capture can also return a transitional frame immediately after a
redraw. Capture again and keep only a visually complete frame.

Capture the four stills in `store-assets/appstore-24h/` in 24-hour format. Use
the notification count in Light and the battery percentage in Dark. Capture
both themes with the backlight off and with a custom backlight color. Use Retro
Blue (`#00EAFE`) for Light and Retro Amber (`#FB8B00`) for Dark. Use the QEMU
display capture for the lit screens so the backlight is visible. Assemble the
four stills in filename order into `emery_00_overview.gif` for the first slot.

Open all images at original detail. Verify the `24H` marker, the heart icon
and `72`, the notification and battery layouts, and the color and contrast of
both themes. Check that no content is clipped. Keep the existing Store icons
for watchface-only visual changes.

### Capture commands and gallery settings

For the notification fixture, send `10006=2`. Send each display setting with
a distinct request ID in key `10007` and the display value in key `10008`.
Set key `10011` to the custom RGB value listed below. Use Bash arithmetic
expansion to pass hexadecimal values as decimal arguments to `--int`.

Save each Emery still at its native size of `200 × 228` pixels.

| File | Layout | Backlight | Display setting `10008` | Custom RGB `10011` |
| --- | --- | --- | --- | --- |
| `emery_01_light_notifications.png` | Light, notifications | Off | `0x00FFB000` | `0xFFB000` |
| `emery_02_dark_battery.png` | Dark, battery | Off | `0x0AFFB000` | `0xFFB000` |
| `emery_03_light_retro_blue_notifications.png` | Light, notifications | Retro Blue | `0x0100EAFE` | `0x00EAFE` |
| `emery_04_dark_retro_amber_battery.png` | Dark, battery | Retro Amber | `0x0BFB8B00` | `0xFB8B00` |

Use `pebble screenshot --no-open --emulator emery` for the unlit images.
For the colored stills, press Back in the emulator while the watchface is
visible to activate the backlight. Connect to the QEMU monitor port recorded
in the emulator state file and send
`screendump "/absolute/path/capture.ppm"`. Convert the result to PNG and
check that the corresponding tint is visible.

Use a 1.25-second delay per frame and loop the GIF. Run the command from the
repository root after checking the four PNGs.

```bash
gallery=store-assets/appstore-24h
magick -delay 125 -loop 0 "$gallery"/emery_0[1-4]*.png \
  "$gallery/emery_00_overview.gif"
```

### Settings previews and banner

The settings page shows one unlit Light preview per layout and date format.
Capture them in a single emulator session, within one minute after setting
the clock, so the time and date match. Bits 29 and 30 of key `10008` select
the date format.

| File | Display setting `10008` |
| --- | --- |
| `resources/images/settings_preview_notifications_dmy.png` | `0x00FFB000` |
| `resources/images/settings_preview_notifications_mdy.png` | `0x20FFB000` |
| `resources/images/settings_preview_notifications_ymd.png` | `0x40FFB000` |
| `resources/images/settings_preview_battery_dmy.png` | `0x08FFB000` |
| `resources/images/settings_preview_battery_mdy.png` | `0x28FFB000` |
| `resources/images/settings_preview_battery_ymd.png` | `0x48FFB000` |

Build again so `wscript` embeds all six files in the bundle's `config.html`.
Check that the embedded PNGs match the project files.

If the banner shows the changed layout, refresh `store-assets/emery_banner.png`
with the new watchface capture. The banner is `720 × 320` and represents the
display at a larger scale. Use a resampling filter that smooths uneven edges,
such as ImageMagick's Triangle filter. Check the result at its actual Store
size before uploading.

## 5. Commit, tag, and push

1. Review the final diff, confirm that only intended tracked files changed, and
   run the final build/checks.
2. Commit the complete release, including updated tracked screenshots.
3. Create an annotated tag named exactly as the package version, matching this
   repository's existing tag convention (no `v` prefix).
4. If authorized, push the branch first and then the exact tag. Verify both
   remote refs before publishing.

Never tag an unverified build. Never move or overwrite an existing release tag.

### When the maintainer handles the push

Give the maintainer the branch and exact tag commands once the local release
is ready. Run these from the repository root.

```bash
release_version=$(node -p 'require("./package.json").version')
git push origin main && git push origin "refs/tags/$release_version"
```

Check the remote refs before publishing.

```bash
git ls-remote origin refs/heads/main "refs/tags/$release_version" \
  "refs/tags/$release_version^{}"
```

The branch and the peeled tag, marked by `^{}`, should match the release
commit. The tag object should match the local annotated tag. If there is a
gap between the build and the upload, record and recheck the verified PBW's
checksum.

## 6. Publish to the Pebble Appstore

1. Check `pebble login --status`. If credentials are absent or cannot refresh,
   run `pebble login` and complete the browser flow before continuing.
2. For the existing app, run `pebble publish --non-interactive` with the exact
   release notes and approved visibility. Add `--is-published` only when live
   publication is authorized.
3. Use `--no-gif-all-platforms` for this static Emery-only watchface. When
   screenshot replacement is authorized, pass the tracked Emery gallery in
   filename order with `--screenshots` and add `--replace-screenshots`.
4. Confirm from the CLI response that the existing UUID was resolved, the PBW
   version matches, the upload succeeded, and the release is visible when live
   publication was requested.

Screenshot replacement is irreversible through the CLI. Do not add that flag
by default and do not retry an ambiguous failed request until the Store state
has been checked.

### Upload commands and banner

For an authorized live release with an authorized gallery replacement, set
`release_notes` to the matching text in `STORE_LISTING.md` and use

```bash
pebble publish --non-interactive --pbw build/simply-digital.pbw \
  --no-gif-all-platforms --is-published --release-notes "$release_notes" \
  --replace-screenshots --screenshots store-assets/appstore-24h/emery_0[0-4]*
```

Check that the CLI reports all five gallery files as uploaded. To replace the
banner, edit the existing Simply Digital listing in the
[Pebble Developer Dashboard](https://developer.repebble.com/dashboard) and
upload the new banner under Emery. Save with the gallery and existing
listing details intact.

## 7. Completion checks

Verify the local worktree is clean, the remote branch and annotated tag resolve
to the release commit, and the Store reports the intended version. Report the
PBW path, commit, tag, push result, Store result, and verified screenshots. If
publication fails after Git push, preserve the immutable Git release and report
the Store failure precisely; retry only when it is clear that no release was
created or a safe idempotent retry is supported.

### Checking the published media

Check the release visibility in the Dashboard. Compare the five uploaded
gallery files and the banner with the local assets. Compare the rendered
pixels and GIF timing, since the Store can re-encode images. If the public
listing still shows an older gallery, check the media URLs from the Dashboard
directly while the public cache expires.

If the release exists but the media upload failed, correct the affected
listing assets on the existing release.
