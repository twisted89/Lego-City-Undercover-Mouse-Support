# Developer handoff

Updated November 21, 2026. This is a starting point for work on the mod.
Build and coding instructions are in [AGENTS.md](../AGENTS.md).

## Where things stand

The `v1.0.1` tag points to commit `1f2df62`, which fixes startup loading,
hook rollback, and release installation. The Release x64 build and automated
tests passed. The owner installed that build on Steam and reported that it
works. That report does not establish that every camera or ferry regression
check was repeated.

One installer issue remains: an invocation with `powershell.exe -File` failed
when the package directory was omitted. Supplying `-PackageDirectory` explicitly
worked. The commands in [INSTALL.md](INSTALL.md) include that workaround.

## Read what you need

| Task | Start here |
| --- | --- |
| Install, upgrade, or remove the mod | [Installation guide](INSTALL.md) |
| Understand the ferry and mouse fixes | [Camera guide](mousework-human.md) |
| Check camera investigation evidence and historical DLL hashes | [Camera investigation](mousework.md) |
| Understand the v1.0.0 startup failure and v1.0.1 tests | [Startup investigation](release-startup-analysis.md) |
| Find controls and configuration defaults | [README](../README.md) |

## Keep these behaviors intact

Only executable version **1.0.0.15609011** is supported. The hooks use
version-specific addresses and Windows x64 calling conventions.

- Leave scripted cameras under the game's control. The removed hook at
  `0x8ED0A0` caused ferry-arrival spinning; the regular camera hook is
  `0x991500`.
- Treat the reported first-person flag at `0x18152A4` as fallible. Recover from
  a stale flag only after prior third-person evidence, a loading gap, and a
  usable camera orbit. Never patch the game's flag.
- Register Raw Input to the persistent game window supplied by `WndProc`.
  A camera worker can exit during loading, taking any window it owns with it.
- Clear pending input and release synthesized buttons on disable or focus
  loss. After a transition, let the game update its camera before rebuilding
  the mod's rotation and distance.
- Check the enabled/focused state revision before resuming input, so an old
  camera update cannot undo a newer toggle.
- Keep rotation in floating point. `AdvanceRotation` uses `std::fmod` to
  preserve movements smaller than one degree.
- Remove owned hooks before allowing a failed startup to unload the DLL.
  If MinHook cleanup fails, terminate even if writing the diagnostic fails.

## Code map

| Area | Files |
| --- | --- |
| DLL lifecycle, game hooks, and configuration persistence | [dllmain.cpp](../src/game/dllmain.cpp) |
| Camera state, mode checks, and orbit math | [MouseCameraState.cpp](../src/camera/MouseCameraState.cpp) |
| Windows mouse registration and messages | [RawInput.cpp](../src/input/RawInput.cpp) |
| Settings defaults and validation | [Settings.cpp](../src/config/Settings.cpp) |
| Original DLL loading and Steam API forwarding | [steam_proxy/](../src/steam_proxy/) |
| Regression tests and build tools | [tests/](../src/tests/) and [scripts/](../scripts/) |

Use the full build/test workflow after code changes. Camera changes also need
in-game checks for F8, focus changes, loading, scripted cameras, and ferry travel
in both directions. The dated investigation records describe tests on particular
builds; they do not replace testing a new DLL.

The older handoff named commits `43106dd` and `47f9f3c`. They are historical
camera-fix milestones, not the current branch position.

- `msbuild LegoCitiesUndercoverPlus.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /v:minimal` - passed after source reorganization; produces `Release/steam_api64.dll`, with intermediates under `Release/obj/`. The existing `src/camera/Vector3.cpp(16)` C4244 warning remains.
- `cl /nologo /std:c++17 /EHsc /W4 /WX src\tests\MouseCameraStateTests.cpp src\camera\MouseCameraState.cpp /Fe:Release\obj\MouseCameraStateTests.exe`, then the executable - passed.
- `cl /nologo /std:c++17 /EHsc /W4 src\tests\RawInputLifecycleTests.cpp src\input\RawInput.cpp Setupapi.lib User32.lib /Fe:Release\obj\RawInputLifecycleTests.exe`, then the executable - passed (`RawInput stable-target tests passed`). The test compile reports the existing C4456 and C4018 warnings at `RawInput.cpp:282` and `RawInput.cpp:301`.
- `lcu_mouse.vcxproj.filters` mirrors the `src/` folder tree in Solution Explorer. `steam_api64.def` and the two standalone test sources are project items but are not compiled into the DLL.

`docs/mousework.md` records successful in-game validation on 2026-10-20 for mainland-to-Albatross ferry travel, return travel, F8 hold/disable/re-enable, focus loss, and smooth low-speed rotation at `sensitivity=0.160000`. The historically installed validated DLL hash is `C91F779BC2B9C803BCDD38AB377FE4980D4D40F2EA0269D9FAC11AA578C67041`; the currently installed game copy was not rechecked during this handoff.

## Unresolved / next steps

1. Update `docs/mousework-human.md` if documentation consistency is requested; its sections 2, 9, 13, 15, and conclusion describe the superseded message-window design or validation as still pending.
2. Optionally clean the two `/W4` warnings in `RawInput.cpp`, then make the Raw Input test compile under `/WX` and document its canonical command.
3. For any camera-gate change, manually retest ferry both ways, F8, focus loss, Criminal Scanner, cutscenes/scripted cameras, and a genuine first-person-like sequence. The narrow residual risk is a special camera with non-zero horizontal orbit plus a load-sized gap being mistaken for stale third-person state.
4. If installing another build, rebuild Release x64, compare source/destination SHA-256 hashes, ensure the game is stopped during replacement, and repeat the relevant in-game checks.

## Flying feature handoff — 2026-11-13

### Request

- Implement flight for the player character, not a free-fly camera.
- Default toggle is F10 and must be configurable.
- While flying, preserve walking speed, acceleration, and collision behavior. Turning flight off must restore normal gravity and controls.
- The user’s forward key is Numpad 8. This was confirmed with a short in-game movement sample.
- Space/Ctrl for vertical movement with WASD for horizontal movement was suggested, but the user has not confirmed that mapping. Clarify before implementing it.

### Current state

- No source files have been changed and no tests have been run.
- The running game is `D:\Program Files (x86)\Steam\steamapps\common\LEGO City Undercover\LEGOLCUR_DX11.exe`, version `1.0.0.15609011`. The game and this project’s `steam_api64.dll` proxy were confirmed loaded.
- The game was visible and controllable in a safe port area after refreshing the Computer Use window binding. Earlier black captures were a capture/binding issue, not evidence that the game was stopped. The game is already windowed; do not press F9.
- `src/game/dllmain.cpp` currently hooks the camera update at RVA `0x991500`; it does not hook player movement or physics. Do not treat the camera `playerPos` argument as a verified writable player-physics field.
- Cheat Engine 7.5 is installed and was opened, but its window could not be inspected through Computer Use. It was not attached to the game, and no game memory was written. No usable WinDbg, cdb, IDA, or Ghidra installation was found.
- A read-only `VirtualQueryEx` map showed about 5.17 GB of writable committed memory across roughly 3,935 regions. Avoid a blind full-memory scan; it is noisy and unnecessarily broad.
- The working tree previously showed an unrelated untracked `.idea/` directory, and `main` was one commit behind `origin/main`. Preserve both states.

### Next steps

1. Resume without restarting or closing the game unless needed; the user paused for the night.
2. Use a debugger or a narrowly scoped, read-only trace to identify the player movement/physics update and how its gravity/flight state is represented for this exact executable build.
3. Only after verifying the movement hook and ABI, add the configurable F10 toggle and flight state. Keep normal input, collision, acceleration, and gravity behavior intact when flight is disabled.
4. Add focused tests for toggle edges and restoring normal movement state, then build and test. In-game verification is still required.
