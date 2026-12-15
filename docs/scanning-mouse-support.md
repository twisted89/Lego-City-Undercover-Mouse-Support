# Scanning and mouse-camera support

This document records the December 15, 2026 investigation of mouse behavior
while scanning in executable version **1.0.0.15609011**. It also defines the
initial scanner handoff: modal scanning uses the game's keyboard controls while
the mod temporarily suspends its mouse camera.

## Current limitation

Raw Input supplies both horizontal and vertical mouse deltas. The camera path
stores both values, but `ConsumeHorizontalMouseDelta` reads only the horizontal
value and then clears the entire input state. The vertical value is therefore
discarded every frame.

The camera detour reconstructs and rotates an orbit only in the world X/Z
plane. It writes `camPos[0]` and `camPos[2]`; it has no pitch state and never
writes `camPos[1]` or submits the vertical mouse delta to a native scanner
control. Left/right movement in a modal scan is the ordinary third-person yaw
detour affecting the scanner camera, not scanner-specific mouse support.

This behavior dates back to the initial mouse implementation. The existing
camera tests verify that vertical input can be accumulated and cleared, but
they test only horizontal rotation. No vertical scanner behavior is currently
covered.

## Four scanning types

| Scan type | Native evidence | New mouse-camera behavior |
| --- | --- | --- |
| Criminal scan | Modal `CityPDA_Scanner_PhysicalMode` | Suspend the mouse camera until the modal scan closes. |
| Data scan | Modal `CityPDA_Scanner_DataMode` | Suspend the mouse camera until the modal scan closes. |
| Audio scan | Modal `CityPDA_Scanner_AudioMode` | Suspend the mouse camera until the modal scan closes. |
| Detective scan | Uses the `DetectiveMode` transition without opening a modal scanner screen | Leave normal mouse-camera behavior unchanged. |

The executable also contains camera, snapshot, and album scanner modes. They
are not part of this change and must not be mistaken for the three requested
modal scan types.

## Verified native layout

All addresses are RVAs for Steam DX11 executable `1.0.0.15609011`.

| RVA | Meaning |
| --- | --- |
| `0x28D740` | Common `CityPDA_ScannerMode` activation path. It marks the mode active, enables its scanner environment, and calls the mode-specific virtual activation callback. |
| `0x28D790` | Common `CityPDA_ScannerMode` deactivation path. It disables the scanner environment, calls the mode-specific virtual deactivation callback, and performs common cleanup. |
| `0xC8A0C8` | `CityPDA_Scanner_PhysicalMode` vtable used by criminal scanning. |
| `0xC8A548` | `CityPDA_Scanner_DataMode` vtable. |
| `0xC8B118` | `CityPDA_Scanner_AudioMode` vtable. |
| `0xC8AA18` | `CityPDA_Scanner_CameraMode` vtable; explicitly excluded. |
| `0x231F60` | Scan-transition request path. Its native type names include `AudioScan`, `CriminalScan`, and `DetectiveMode`; it is not used as the mouse-suspension signal because removal and data-scan behavior take different paths. |

RTTI shows that the physical, data, camera, and audio classes independently
derive from `CityPDA_ScannerMode`. The common activation and deactivation
functions are therefore a narrower signal than the general camera-mode flag or
camera geometry. They identify the native scanner lifecycle without treating
cutscenes and other special cameras as scans.

## Approved design

Hook the common scanner-mode activation and deactivation functions. Classify a
mode from its vtable and track only physical, data, and audio mode objects in a
small fixed-capacity, thread-safe registry. A fixed registry avoids allocating
memory inside a game hook and supports the two simultaneous player contexts
that local co-op can create.

The camera detour treats an active modal scan as a temporary reason that mouse
control is unavailable. It follows the existing suspension path, which clears
pending deltas, releases synthesized mouse-button key presses, removes camera
capture, and calls the original game camera update. Repeated scan frames keep
camera resynchronization pending.

When the final tracked modal scan deactivates, the camera detour follows its
existing resynchronization sequence: let the game update first, rebuild the
horizontal orbit from the resulting positions, and resume capture only if the
normal focus, F8 preference, state revision, camera mode, and geometry checks
still pass. Scanner hooks do not toggle `DesiredState`, so entering a scan does
not overwrite the user's F8 preference. An F8 change made during scanning is
therefore honored after scanning ends.

Detective scan, camera, album, snapshot, and unknown scanner modes do not enter
the registry. The disguise-wheel input path remains independent; the game is
expected to keep that UI unavailable during modal scanning.

## Verification

Automated tests cover:

- classification of criminal, data, and audio vtables as modal scans;
- exclusion of camera and unknown vtables;
- activation and deactivation of each modal scan object;
- duplicate activation and deactivation without stale state or underflow;
- simultaneous active mode objects, as can occur with two player contexts;
- clearing all state during hook teardown;
- camera eligibility while a modal scan is active without changing the saved
  F8 enabled state.

The deployed Release DLL was verified in-game on December 15, 2026. Criminal,
data, and audio scans correctly suspend the mouse camera, keyboard scanner
controls remain usable, leaving a scan restores the mouse camera, and detective
scan remains unaffected. The user's F8 preference also survives the scanner
handoff as designed.

Broader regression checks remain recommended for focus loss, loading and fast
travel, ferry travel in both directions, scripted cameras, and local co-op if
available.

## Future vertical mouse scanning notes

**TODO:** Implement native two-axis mouse control for criminal, data, and audio
scanning.

Do not implement vertical scanning by writing an assumed `camPos[1]`. That
would bypass unverified native pitch limits and may conflict with scanner
targeting or scripted camera ownership. Continue from the native scanner-mode
code instead:

- `CityPDA_ScannerMode` has a shared update path at `0x28D7F0`. It invokes
  mode-specific virtual functions, making it a useful starting point for
  tracing directional input.
- The derived vtables have mode-specific update and activation callbacks. The
  physical, data, and audio vtables above should be compared to find where each
  consumes the common pad-input representation.
- RTTI identifies `CityPDA_Scanner_PadInput`,
  `CityPDA_ScannerPlayerContext`, `CityPDA_DataScannerReticle`, and
  `CityPDA_AudioScannerReticle`. These are better candidates for native input
  substitution than the generic camera position passed to `UpdateCamDetour`.
- Script actions include `SAction_PDAScan_SetDirection`, which may reveal the
  scanner's native yaw/pitch representation and clamping rules.
- The general transition helper at `0x231F60` maps native transition types to
  `AudioScan`, `CriminalScan`, and `DetectiveMode`. Data scanning also has a
  distinct `DataScanner` PDA state, so future input work must verify all three
  modal entry paths rather than assuming the transition enum is exhaustive.
- Preserve keyboard/controller takeover, native sensitivity and dead zones,
  pitch/yaw limits, target locking, reticle movement, co-op ownership, and
  clean handoff back to third-person mouse control.

Runtime tracing should first record which native input values change when the
keyboard moves each modal scanner left, right, up, and down. Only after those
values and their owner object are verified should raw mouse deltas be supplied
to that path.

## Documentation follow-up

- **TODO:** Document the current scanner limitation and automatic keyboard
  handoff in `README.md`.
- Release `v1.0.5` documents the limitation and automatic keyboard handoff in
  both the `origin` and `upstream` GitHub repositories.
