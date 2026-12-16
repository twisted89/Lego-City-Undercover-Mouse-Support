# Free Run time multiplier

This document records the December 15, 2026 investigation and implementation
of configurable Free Run timing for LEGO City Undercover executable version
**1.0.0.15609011**. It covers the game script, native HUD timer, side-mission
scope, unlimited-time behavior, fixed RVAs, automated coverage, and the checks
required when maintaining the feature.

## Player configuration

The setting is stored in `lcu.ini`:

```ini
[freerun]
FreeRunTimeMultiplier=1.0
```

`FreeRunTimeMultiplier` accepts finite floating-point values from `0` through
`10`, inclusive:

- `1` preserves the unmodified game timing.
- Values between `0` and `1` shorten Free Runs.
- Values greater than `1` lengthen both the starting time and time-icon awards.
- `0` provides unlimited time. The countdown and low-time ticking are hidden,
  but the player must still collect every time icon, reach the finish, and
  complete the normal reward path.

Missing, malformed, non-finite, or out-of-range values fall back to `1.0`.
Examples of rejected values include `-0.01`, `10.01`, `nan`, `inf`, and values
with trailing text. The configuration is read when the DLL starts, so edit it
while the game is closed and restart the game.

## Terminology and scope

The player-visible activity is called **Free Run**. Internally, these challenges
are implemented as `Parkour` side missions. General parkour movement, police
training, vehicle time trials, story timers, and every other HUD countdown are
outside the feature.

The side-mission data contains 19 Free Runs. Every internal mission name ends
in `_Parkour`; examples include `SF_RD_0922_Parkour` and
`NY_DT_1924_Parkour`. The suffix is an internal, non-localized identifier, not
text displayed to the player. The hook uses the complete suffix to avoid false
matches such as the unrelated `ParkourChallenge` statistic.

## Game archive evidence

The following files were recovered from the installed game archives during the
investigation:

| Archive member | Finding |
| --- | --- |
| `stuff/SideMissions/ParkourInfo.txt` | Defines 19 side missions with `Type "Parkour"`, their internal names, UI text, and rewards. |
| `jobs/scripts/city_setup/city_bonus_missions/parkour_timetrials/parkour_timetrials.sf` | Owns Free Run setup, countdown failure, time icons, finish requirements, and completion. |
| `stuff/parkour.txt` | Configures general traversal moves; it is not the Free Run countdown owner. |

The catalog and extraction approach was cross-checked against
[NTT-Dat-Exporter](https://github.com/Divengerss/NTT-Dat-Exporter), which lists
the DX11 edition of LEGO City Undercover among its tested games, and
[TTDAT](https://github.com/mhvuze/TTDAT). Extracted copyrighted game assets are
investigation material only and are not committed or distributed with the mod.

The inspected executable was:

| Property | Value |
| --- | --- |
| File | `LEGOLCUR_DX11.exe` |
| File version | `1.0.0.15609011` |
| SHA-256 | `624FED07274BBD105D1D571ECB97A290DF6F6F0AFF76898C516890DA6D136F76` |
| Preferred image base | `0x140000000` |

## Course data found in the script

Every course assigns 30 seconds initially. Time-icon awards and required icon
counts vary by course:

| Internal mission | Tile | Initial seconds | Icon award | Required icons |
| --- | ---: | ---: | ---: | ---: |
| `SF_DO_0916_Parkour` | `0916` | 30 | 20 | 7 |
| `NY_CT_1717_Parkour` | `1717` | 30 | 20 | 4 |
| `NY_DTE_2320_Parkour` | `2320` | 30 | 20 | 8 |
| `SF_RD_0922_Parkour` | `0922` | 30 | 20 | 7 |
| `WI_FO_0602_Parkour` | `0602` | 30 | 20 | 6 |
| `BR_BB_1521_Parkour` | `1521` | 30 | 20 | 7 |
| `NY_DTW_1820_Parkour` | `1820` | 30 | 20 | 5 |
| `NY_DT_1924_Parkour` | `1924` | 30 | 22 | 6 |
| `IS_SC_3422_Parkour` | `3422` | 30 | 10 | 7 |
| `IS_LI_1213_Parkour` | `1213` | 30 | 15 | 3 |
| `NY_TS_1713_Parkour` | `1713` | 30 | 15 | 8 |
| `NY_CP_1707_Parkour` | `1707` | 30 | 10 | 3 |
| `BR_GG_0714_Parkour` | `0714` | 30 | 20 | 7 |
| `IS_PI_1526_Parkour` | `1526` | 30 | 20 | 5 |
| `NY_BE_2312_Parkour` | `2312` | 30 | 10 | 3 |
| `WI_FL_0705_Parkour` | `0705` | 30 | 15 | 3 |
| `NY_LI_2417_Parkour` | `2417` | 30 | 15 | 5 |
| `NY_UT_1605_Parkour` | `1605` | 30 | 15 | 4 |
| `NY_LCX_2004_Parkour` | `2004` | 30 | 15 | 4 |

The script declares separate values for the original maximum time, per-icon
award, collected icon count, required icon count, and current logical limit.
At race start it shows the HUD timer, sets it to the course's 30-second value,
enables pausing during minicuts, and enables the low-time tick.

During the race, the script performs three independent operations:

1. It completes only when the active character is in the finish trigger and
   every required time icon has been collected.
2. It fails when the HUD timer's reported elapsed time reaches the script's
   current logical limit.
3. On an icon pickup it calculates a new logical duration from the 30-second
   base, elapsed time since the previous reset, and the course's icon award;
   it then resets the HUD timer to that duration.

Completion subsequently calls the ordinary objective and side-mission
completion actions. That path awards the configured token and Gold Brick. The
timer does not award or complete anything itself.

### Native repeated-icon behavior

The stock script uses its original 30-second `nMaxTime` value when calculating
every later reset; it does not simply add the award to an indefinitely
accumulating deadline. This is existing game behavior. The mod scales the real
time represented by every native reset, preserving the game's ordering and
arithmetic instead of rewriting course balance or script state.

## Native timer evidence

The Free Run script uses the generic HUD timer actions. RTTI and disassembly
connect those actions to the following routines in the supported executable:

| RVA | Role |
| --- | --- |
| `0x10C7D0` | `SAction_UI_SetHUDTimer` execution method for the action variants. |
| `0x20E4E0` | Two-argument positive-duration HUD timer setter used by Free Run. |
| `0x10B8F0` | `SAction_UI_GetHUDTimerTime` execution method. |
| `0x20C110` | HUD elapsed-time getter. |
| `0x10D6A0` | `SAction_UI_ShowHUDTimer` execution method. |
| `0x20E790` | Native HUD timer visibility routine. |
| `0x27AA00` | `SAction_UI_Timer_SetLoudTick` execution method. |
| `0x1803BB8` | Boolean global written by the loud-tick action. |
| `0x1016640` | Floating-point low-time threshold written by that action. |

For a positive duration, `0x20E4E0` writes the supplied float into the timer's
two time fields and selects the positive/countdown mode. `0x20C110` returns the
difference between the baseline and current timer fields. The script uses that
value as elapsed time.

This establishes a critical constraint: multiplying only the timer setter is
incorrect. The generic timer would run longer, but the Free Run script would
compare scaled elapsed seconds against its unscaled logical limit and could
fail at the wrong time.

## Side-mission scope evidence

The Parkour script calls `SideMissions_SetCurrent` before its start screen and
passes the internal mission name. It calls `SideMissions_ExitCurrent` for
decline, abort, interruption, and final cleanup, and
`SideMissions_CompleteCurrent` after successful objective completion.

| RVA | Role |
| --- | --- |
| `0xD0BA0` | Native `CitySideMissions::SetCurrent`; receives the per-player controller, internal mission name, and completion flag. |
| `0xCF590` | Native exit-current routine; clears the controller's current mission. |
| `0xCE900` | Native complete-current routine; performs normal completion work and clears the current mission. |

`0xD0BA0` hashes the supplied mission name and searches the loaded side-mission
records. Its second argument is therefore a reliable, allocation-free scope
signal. The mod records a controller only when that argument ends exactly in
`_Parkour`. Selecting another mission with the same controller removes the old
classification defensively.

The tracker has four atomic slots. Two cover both local players; two additional
slots tolerate a retiring controller and replacement overlapping during a
transition. No allocation or lock is required from a game detour. If capacity
is unexpectedly exhausted, the feature fails open by leaving the unknown timer
unmodified rather than risking changes to another challenge.

## Implemented transformation

For an active Free Run and finite multiplier `M > 0`, let `T` be a duration the
script sends to the HUD and `E` be elapsed real time returned by the HUD:

```text
native duration = T × M
script elapsed  = E ÷ M
```

The script continues to operate in its original logical seconds. The HUD and
player receive multiplied real seconds. This applies to the initial timer and
every time-icon reset through the same setter, so no course-specific constants
are patched.

With `M = 2`, a 30-second start becomes 60 real seconds. A logical reset that
represents a 20-second icon award is also doubled in real time. When 18 real
seconds have elapsed, the script sees 9 logical seconds.

With `M = 1`, both transformations return the original float unchanged. When
no tracked `_Parkour` mission is current, all timer, visibility, and loud-tick
arguments pass through unchanged regardless of the configured multiplier.

## Unlimited-time implementation

Zero cannot be passed through as a duration. The script compares elapsed time
against a positive logical limit, and a native zero-duration timer would be an
invalid or immediately expired representation.

For an active Free Run with multiplier zero, the implementation instead:

1. Keeps the script's positive duration in the hidden native timer, avoiding a
   timer-state edge case.
2. Returns `0` elapsed seconds to the Parkour script, so its
   `elapsed >= logical limit` failure condition remains false.
3. Forces requests to show the countdown to `false` because the shipped HUD has
   no infinity presentation.
4. Lets the native loud-tick action run, preserving its action result, and then
   clears the loud-tick Boolean so the hidden timer cannot begin warning at ten
   seconds.

The mod does **not** set the icon counter, activate the finish trigger, mark the
city objective complete, or call the completion routine. Unlimited mode still
uses every normal collection, finish, save, and reward step.

## Hook lifecycle and failure safety

The seven Free Run hooks participate in the same two-phase startup transaction
as the camera, window, and scanner hooks:

1. Create all detours without enabling any.
2. Enable them in deterministic creation order only after every creation
   succeeds.
3. If any creation or enable operation fails, uninitialize MinHook and refuse a
   partially hooked startup.
4. During explicit DLL teardown, remove detours before clearing original
   function pointers and tracked controller addresses.

The paired setter/getter transformations therefore cannot be left half-active
after a handled startup failure. Injected startup tests cover failure on the
first and last Free Run hook during both creation and enabling.

## Source layout

| File | Responsibility |
| --- | --- |
| `src/config/Settings.*` | Default, range validation, and INI parsing. |
| `src/game/FreeRunTimerState.*` | Testable mission classification, controller registry, and timer transformations. |
| `src/game/FreeRunTimerHooks.*` | Version-specific RVAs, Win64 signatures, native detours, and hook lifecycle. |
| `src/game/dllmain.cpp` | Documented `lcu.ini` template and startup transaction integration. |
| `src/tests/FreeRunTimerStateTests.cpp` | Pure behavior and two-player state coverage. |
| `src/tests/FreeRunTimerHooksTests.cpp` | Hook order, RVAs, ABI argument forwarding, and unlimited boundary behavior. |
| `src/tests/FreeRunTimerNativeTests.cpp` | MinHook trampoline creation against an inert mapping of the supported executable. |
| `src/tests/SettingsTests.cpp` | Configuration boundaries and invalid-value fallback. |
| `src/tests/HookStartupTests.cpp` | Atomic startup, rollback, and generated configuration coverage. |

## Automated verification

The tests cover:

- the default, zero, fractional, and maximum configuration values;
- rejection of negative, excessive, non-finite, malformed, and trailing-text
  values;
- exact `_Parkour` suffix classification and rejection of near matches;
- inactive pass-through for non-Free Run timers;
- initial and time-icon duration multiplication;
- elapsed-time division back into script time;
- multiplier-one pass-through;
- two simultaneous per-player side-mission controllers;
- controller reuse by another mission and explicit exit/completion cleanup;
- unlimited elapsed-time masking, timer hiding, and loud-tick suppression;
- all seven hook RVAs and their create/enable order;
- successful MinHook decoding, trampoline creation, enablement, and removal for
  all seven RVAs in the mapped supported executable;
- preservation of native timer mode, mission calls, action results, and teardown;
- first-launch generation of the documented INI section;
- startup rollback when the first or last Free Run hook fails to create or
  enable.

## Manual verification checklist

Use a clean supported executable and edit `lcu.ini` only while the game is
closed. At minimum, test:

1. `1`: compare a Free Run with the unmodified 30-second start and native icon
   awards.
2. `2`: verify a 60-second start and doubled real time after icons with 10, 15,
   20, and 22-second award values.
3. `0.5`: verify the initial countdown and icon effects are halved.
4. `10`: verify long-duration minute formatting and that the countdown remains
   stable above 99 seconds.
5. `0`: wait longer than the original and icon-adjusted deadlines; verify no
   countdown or ticking, collect every icon, finish normally, and confirm the
   ordinary token/Gold Brick reward.
6. Fail, retry, abort, and restart a Free Run; confirm scaling remains active on
   retry and clears after leaving.
7. Immediately start a vehicle time trial or encounter another story/HUD timer;
   confirm it retains native timing.
8. Exercise pause/minicut behavior, loading interruption, and both local-player
   contexts if co-op is available.

## Maintenance notes for another executable

Do not copy these RVAs to another game build based only on a matching nearby
string. Before enabling the feature for another executable:

1. Record its version and SHA-256.
2. Re-extract the Parkour script and confirm its timer, pickup, failure, exit,
   and completion flow.
3. Recover the relevant action RTTI and vtables again.
4. Verify the two-argument setter still accepts a float in XMM1 and mode in R8D.
5. Verify the getter still returns elapsed time and determine its field formula.
6. Verify side-mission `SetCurrent` still receives the internal name and that
   Parkour mission identifiers retain the complete `_Parkour` suffix.
7. Verify exit and completion clear the same per-player current mission.
8. Locate the loud-tick storage again; never write to `0x1803BB8` in another
   executable without new evidence.
9. Run all automated tests and repeat the manual matrix above.

Changing the generic HUD timer without a verified Free Run scope risks altering
vehicle races, story objectives, or unrelated side missions. Patching the game
archive would also make an INI-controlled multiplier harder to maintain and
would distribute modified game assets. The DLL-side, side-mission-scoped paired
transformation avoids both problems.
