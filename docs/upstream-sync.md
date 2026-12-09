# Selective upstream integration

CapGo originates from [sniplite](https://github.com/MrTangLuyao/sniplite), via the
[previous fork](https://github.com/dark-hxx/sniplite). The new repository is
https://github.com/dark-hxx/CapGo. The records below preserve pre-migration commit
IDs and validation results; those commits are not part of a newly initialized
repository unless its history is explicitly imported.

CapGo keeps its local feature set and imports individual upstream fixes. Start
from the current local `main`, rather than replacing files with upstream versions
or merging the complete upstream branch. Do not mark skipped upstream changes as
merged: they must remain available for later review.

For each candidate:

1. Confirm the problem exists in this fork and inspect the patch's dependencies.
2. When source commits are available locally, use `git cherry-pick -x` for independent patches. When implementations differ,
   port the fix and record the full upstream commit IDs in the commit message.
3. Keep fixes in separate commits so that each can be reviewed or reverted.
4. Build and test the affected behavior and the local features that share it.
5. Promote the tested integration branch to `main` after reviewing its diff.

## Branch and remote setup

Configure `upstream` as a read-only remote with tag auto-fetch disabled so upstream
release tags do not collide with CapGo tags. After Git initialization, `origin`
must point to `https://github.com/dark-hxx/CapGo.git`; upstream setup is optional:

```powershell
git remote add upstream https://github.com/MrTangLuyao/sniplite.git
git config remote.upstream.tagOpt --no-tags
git remote set-url --push upstream no_push
git fetch upstream
git branch --track upstream-main upstream/main
```

### Branch roles

- `main`: CapGo mainline and sole release branch.
- `upstream-main`: Read-only local mirror tracking `upstream/main`. Never commit
  fork-specific changes directly to this branch.
- `feat/*` / `fix/*`: Fork feature and bugfix branches cut from `main`.
- `sync/upstream-YYYYMMDD`: Selective upstream integration branches cut from `main`
  and merged back after diff review and validation.
- `pr/*`: Clean branches for contributing general fixes back to
  `MrTangLuyao/sniplite`. Always cut from `upstream-main`, never from fork `main`.

### Daily workflows

- **Update the `upstream-main` mirror**:
  - Without leaving `main`:
    `git fetch upstream && git branch -f upstream-main upstream/main`
  - Or fast-forward on the mirror branch:
    `git switch upstream-main && git pull --ff-only`
  - If publishing the mirror to `origin`, run `git push origin upstream-main`
    without `-u` so local `upstream-main` continues tracking `upstream/main`.
- **Inspect new upstream commits since the last watermark**:
  `git log --oneline --no-merges <last-reviewed-sha>..upstream-main`
- **Prepare an upstream PR from fork fixes**:
  Cut `git switch -c pr/<topic> upstream-main`, then cherry-pick or port only the
  intended general fix from `main` before opening a PR against
  `MrTangLuyao/sniplite`.

## Batch: 2026-12-08

- Local baseline: `e45f254`.
- Reviewed upstream: `MrTangLuyao/sniplite`, through
  `e28a57edba2dd733634391713af592a3f754258a` (after tag `v1.7.2`).
- Integration branch: `sync/upstream-fixes-20261208`.

### Selected fixes

| Fix | Upstream source | Integration |
| --- | --- | --- |
| Prevent taskbar flicker from pin windows | `19fc5e6ab6340b66ee423c2c45c09bece173e0da` | Cherry-pick the `NonRudeHWND` property and its cleanup. |
| Record when DXGI capture is unavailable | `6f2c6c7c59f87fe8034bbcc39a3a8402036f3a01`, `55ad56bd3d5d76ca9d20e61d82904b9bae83150e` | Adapt GDI fallback and display resource cleanup to `src/rec_av.c`. DLLs and entry points for DXGI/D3D11 become optional. Recovery can also switch to GDI while retaining encoder dimensions. |

GDI feeds the existing clean desktop buffer. The existing optional cursor and
click effects run afterward, and both MP4 and GIF use the same encoding paths as
before. The upstream implementation's unconditional cursor drawing is not used,
so the local cursor toggle still applies.

The production changes in this batch are limited to `src/pin.c` and
`src/rec_av.c`. It retains the local GIF encoder, WASAPI system/microphone audio,
countdown, cursor toggle, click effects, Lucide icons, outside-selection expansion,
default element detection, shape styles, color sampling and ruler tools. This
batch does not change the configuration schema, shortcuts or product version.

### Deferred changes

- New element-name and color-partition detection: feature work with overlay and
  capture dependencies. The pointer bug fixed by upstream `bae5d82` was introduced
  in that upstream feature series; this fork does not have the affected name
  buffer code, so that crash fix is not needed independently.
- Pin/long-image editing, annotation sliders, random mosaic and toolbar keyboard
  navigation: evaluate separately against the local editor and icon changes.
- Upstream MP4/WMV recorder and recording configuration: retain local GIF/audio
  features; evaluate additional quality or format options separately.
- INI, installer, updater and NSIS build changes: a separate migration with
  configuration and packaging compatibility checks. Preferences presentation is
  selectively integrated in Batch 3 below; the configuration migration remains deferred.
- Ruler removal and changed defaults: retain the fork's existing behavior.
- Shape fill/color sampling: already present locally; do not duplicate the patch.

### Validation

- Full application, console client and installer built with the existing compiler
  flags into `build/upstream-fixes/`, leaving running binaries untouched.
- `./tools/check_rec_fallback.ps1`: 49 checks passed. Covers missing DXGI/D3D11
  DLLs, missing exports, failed factory creation, region clipping, even frame
  dimensions, coordinate conversion, recovery, invalid regions and GDI resource
  cleanup. Fault injection exists only in the test executable.
- All 12 generated recordings (native plus five injected failure modes, each in
  MP4 and GIF) decoded successfully with OpenCV/Pillow: four frames per file at
  128 by 96 pixels.
- Existing local `tests/overlay_styles.c` suite: 1,394 checks passed, linking the
  current `rec_av.c` and `icons.c` alongside its original source list.

These checks do not replace interactive verification of recording controls,
actual microphone/system audio content or taskbar behavior on affected machines.
The fallback checks record short desktop clips into ignored
`build/rec-fallback-check/`; they do not change settings or clipboard contents.

## Batch 2: element-at-point detection

- Local baseline: `3887949` (includes the fork release/documentation changes).
- Upstream source: `980c0333ccee594d87a4697fe24780babaebf7ee`.
- Integration branch: `sync/upstream-fixes-20261208`.

Port the point-first UI Automation query to the existing rectangle-only detector
in `src/snap.c`. A deep root tree no longer needs to be traversed before finding
the hovered control. Its control-view parents provide larger selection areas,
with at most eight elements visited. The original root traversal still supplies
neighbouring controls and serves as fallback if the point query is unsupported.

Both queries share the existing background session, time/node budgets, cached
properties, clipping, deduplication and cancellation. Do not start a root query
after the point query exhausts the budget or the session is cancelled. Release
all returned elements and the walker, including interrupted ancestor walks.

The production change is limited to `src/snap.c`. Keep the existing control-type
filter, including support for small buttons; do not import upstream's additional
minimum-size filter, element names/IDs or colour-partition detection. Keep the
default `elements` mode, manual selection, wheel choice and outside-selection
expansion, including its undo/redo and double-click suppression.

Validation:

- `./tools/check_snap_point.ps1`: 44 checks passed against the real search and
  selection functions with deterministic UIA providers. Covers point-first order,
  root fallback, missing walker, failed parent/property reads, depth bounds,
  budget expiry, cancellation, COM reference cleanup, duplicate/clipped bounds,
  wheel-choice preservation, negative monitor origins, mixed-DPI coordinates,
  cross-monitor fallback and selection stability during a drag.
- A real Windows UIA query against a temporary native window/button fixture
  returned the exact button rectangle plus its parent selection area. No user
  application input or clipboard contents were changed.
- Full application, console client and installer built into
  `build/snap-point-check/` without replacing the running binaries.
- Existing overlay style checks plus additional integration checks: 1,413 passed.
  The added checks cover the default detection mode and outside-selection
  expansion, one-step undo/redo and double-click suppression at 100%, 125% and
  200% scaling.

The deterministic provider checks and native fixture do not establish detection
quality in every browser or third-party UIA provider. Those applications still
need interactive coverage as part of release acceptance.

## Batch 3: preferences and notification-area menu

- Local baseline: `7760016`.
- Integration branch: `sync/upstream-ui-20261208`.
- Upstream presentation series, adapted through
  `e28a57edba2dd733634391713af592a3f754258a`:
  - `6f0913289cb104d29145e1ffd0709d82245e5124`
  - `04d8c06b9ca1467eeeccf951427d4b3324bdb7b6`
  - `6fd64fac7b51fa5e6cfa34f7e10c93f89b7bafe8`
  - `e28a57edba2dd733634391713af592a3f754258a`

Port the sidebar, nine feature pages, light/dark/system palette, native themed
controls, button feedback, lazy page creation, scrolling and DPI-aware flow
layout. `preferences_style.inc` and `preferences_pages.inc` hold presentation;
`ripple.c`/`ripple.h` implement the preferences-only animation. Keep the fork's
existing configuration schema, installer/updater, OCR lifecycle, shortcut
recording semantics and fixed built-in shortcut list. Place dynamic control IDs
in `res/resource.h`. The language and theme controls remain in General; theme
changes now also repaint the preferences window.

Adapt Recording to the local MP4/GIF engine: frame rate, audio source, countdown,
cursor and click effects are editable, and GIF disables audio selection without
discarding the MP4 audio preference. Capture and recording folders can be edited
or browsed; recording can follow the capture folder. Preserve changes made by a
recording/pin/picker helper while preferences is open, and restore the last saved
values if writing the INI fails. Settings CLI page routing also accepts
`capture`, `pin`, `record` and `picker`.

The tray menu groups existing pins into a submenu, offers pause/resume/stop only
after recording starts, and leaves Update/About in Settings. Keep all three local
ruler actions in a ruler submenu with independent edge/crosshair checkmarks.
The menu reads the local recorder's state through a bounded message query;
while open, a temporary timer dismisses stale recording actions. Explicit pause
and resume commands are idempotent and use the existing recording toolbar paths.
The existing stop hotkey and pause-toggle messages retain their behavior.

No version bump, tag, release, configuration relocation, configurable overlay
bindings, WMV encoder, upstream installer migration or ruler removal is included.
The local overlay, Lucide icons, GIF/audio capture, editing and measuring features
are retained. User documentation is updated in all eight languages.

Validation:

- Full `build.bat` succeeded for the application, CLI and installer with the
  existing no-CRT flags. Outputs: 471,040 / 43,520 / 565,760 bytes respectively.
- CLI `help` and `version` returned zero; the application imports only Windows
  system DLLs (`dwmapi`, `GDI32`, `IMM32`, `KERNEL32`, `USER32`). `git diff --check`
  passed.
- `tools/check_preferences.ps1`: 3,505 checks, zero failures. Real native controls
  exercise eight languages, light/dark themes, portable/installed layouts, nine
  pages and three page widths, recording settings, folder validation, external
  helper changes, page reset, scrolling and failed settings/language saves. The
  fixture disconnects daemon lookup and keeps its INI under
  `build/preferences-check/`; file picker/shortcut COM operations are stubbed.
- `tools/check_tray.ps1`: 135 checks, zero failures. Real native menus cover
  pin visibility, ruler checkmarks, hotkey labels, disabled hotkeys and recorder
  state. Actual recorder message handling verifies pause/resume idempotence,
  stop/save signaling and ignoring stale stop actions during preparation.
- Visually inspected native-window renders of General, Recording and Hotkeys in
  light/dark themes. Renders come from the isolated fixture's `--render` mode.

The Windows computer-use service was unavailable (native pipe not found), so
visual QA used fixture-owned window rendering. Real notification-area mouse
interaction, screen-reader behavior and moving the window between monitors with
different DPI still need interactive release acceptance. These checks do not
record the desktop, change the clipboard or modify the running user's settings.
