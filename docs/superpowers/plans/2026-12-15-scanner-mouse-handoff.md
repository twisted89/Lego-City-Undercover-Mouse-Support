# Scanner Mouse Handoff Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Suspend the mod's mouse camera during criminal, data, and audio scanning, then restore it through the existing safe camera-resynchronization path when modal scanning ends.

**Architecture:** Hook the native common scanner-mode activation and deactivation routines and classify mode objects by their verified vtables. An allocation-free atomic registry publishes whether any requested modal scanner is active; the existing camera gate consumes that signal without changing the user's F8 preference.

**Tech Stack:** C++17, Win64, MinHook, Raw Input, MSBuild, standalone MSVC tests

**Spec:** `docs/scanning-mouse-support.md`

## Global Constraints

- Support only executable version `1.0.0.15609011`; all scanner function and vtable RVAs are version-specific.
- Suspend only criminal/physical, data, and audio modal scanner modes.
- Leave detective scan, camera, album, snapshot, unknown modes, and the disguise-wheel routing behavior unchanged.
- Never write the game's first-person flag, an assumed camera Y field, or any unverified scanner memory.
- Preserve the user's F8 enabled state across scanner entry and exit, including F8 changes made during a scan.
- Keep deterministic scanner classification/state outside the Windows hook layer.
- Use tabs, Allman braces, existing naming conventions, and comments that explain reverse-engineered evidence or non-obvious invariants.
- Do not commit or publish externally unless the user separately requests it.

## Review Focus

- A duplicate activation callback must not require two deactivations or leave mouse capture permanently suspended.
- Two player contexts may scan at the same time; closing one scanner must not resume the mouse while the other remains active.
- Camera, album, snapshot, detective, and unknown modes must never suspend the mouse camera.
- Pressing F8 off during a scan must keep the mouse disabled after scanner teardown.
- Hook rollback and teardown must clear scanner state and leave no live detour or stale active-mode object.

---

### Task 1: Deterministic modal-scanner classification and registry

**Files:**
- Create: `src/camera/ScannerModeState.h`
- Create: `src/camera/ScannerModeState.cpp`
- Create: `src/tests/ScannerModeStateTests.cpp`
- Modify: `scripts/Build-Release.ps1`
- Modify: `lcu_mouse.vcxproj`
- Modify: `lcu_mouse.vcxproj.filters`

**Interfaces:**
- Consumes: executable module base and the native mode object's vtable address.
- Produces: `scanner_mode::Mode ClassifyModeVtable(std::uintptr_t moduleBase, std::uintptr_t vtable)` and `scanner_mode::ActiveModes::{Activate, Deactivate, IsActive, Clear}`.

- [x] **Step 1: Write the failing classification tests**

Add `ScannerModeStateTests.cpp` cases asserting that a synthetic module base plus vtable RVAs `0xC8A0C8`, `0xC8A548`, and `0xC8B118` classify as `Criminal`, `Data`, and `Audio`. Assert that `0xC8AA18`, zero, an address below the module base, and an arbitrary unknown RVA classify as `None`.

- [x] **Step 2: Run the classification test to verify RED**

Run from a Visual Studio Developer PowerShell:

```powershell
cl /nologo /std:c++17 /EHsc /W4 /WX src\tests\ScannerModeStateTests.cpp src\camera\ScannerModeState.cpp /Fe:Release\obj\ScannerModeStateTests.exe
```

Expected: compilation fails because `ScannerModeState.*` and its interfaces do not exist.

- [x] **Step 3: Add the classification interface and minimal implementation**

Define:

```cpp
enum class Mode { None, Criminal, Data, Audio };
Mode ClassifyModeVtable(std::uintptr_t moduleBase, std::uintptr_t vtable);
```

Keep the verified vtable RVAs in `ScannerModeState.cpp`. Comment why physical mode maps to criminal scanning and why camera mode is intentionally excluded.

- [x] **Step 4: Run the classification test to verify GREEN**

Run the command from Step 2, then:

```powershell
.\Release\obj\ScannerModeStateTests.exe
```

Expected: `ScannerModeStateTests passed`.

- [x] **Step 5: Write failing registry lifecycle tests**

Extend the test with distinct synthetic object addresses and assertions that:

- each modal mode activates the registry;
- duplicate activation is idempotent and one matching deactivation clears it;
- two active objects remain active after only one closes;
- `Mode::None`, object address zero, and an unknown deactivation do not change state;
- `Clear()` empties every occupied slot.

- [x] **Step 6: Run the lifecycle test to verify RED**

Run the compile and executable commands from Steps 2 and 4.

Expected: compilation fails because `ActiveModes` is not defined.

- [x] **Step 7: Implement the fixed-capacity atomic registry**

Define:

```cpp
class ActiveModes
{
public:
	bool Activate(std::uintptr_t object, Mode mode);
	bool Deactivate(std::uintptr_t object);
	bool IsActive() const;
	void Clear();
};
```

Use a fixed array of atomic object addresses with enough slots for both player contexts and transition overlap. Do not allocate or lock inside scanner hooks. Comments must explain the capacity assumption, duplicate suppression, and cross-thread publication to the camera worker.

- [x] **Step 8: Run the scanner-state test to verify GREEN**

Run the compile and executable commands from Steps 2 and 4.

Expected: `ScannerModeStateTests passed` with compiler exit code 0 under `/W4 /WX`.

- [x] **Step 9: Register the source and test with the project and release workflow**

Add the `.cpp`, `.h`, and test item to `lcu_mouse.vcxproj` and matching camera/tests filters to `lcu_mouse.vcxproj.filters`. Add the `/W4 /WX` compile and executable invocation to `scripts/Build-Release.ps1` immediately after `MouseCameraStateTests`.

- [x] **Step 10: Re-run the standalone scanner-state test**

Run the compile and executable commands from Steps 2 and 4 again after project/script edits.

Expected: the test still passes and no project XML error is introduced.

### Task 2: Native scanner hooks and camera suspension

**Files:**
- Create: `src/game/ScannerModeHooks.h`
- Create: `src/game/ScannerModeHooks.cpp`
- Modify: `src/game/dllmain.cpp`
- Modify: `src/tests/HookStartupTests.cpp`
- Modify: `scripts/Test-HookStartup.ps1`
- Modify: `lcu_mouse.vcxproj`
- Modify: `lcu_mouse.vcxproj.filters`

**Interfaces:**
- Consumes: `scanner_mode::ClassifyModeVtable`, `scanner_mode::ActiveModes`, module base, and MinHook ownership from DLL startup.
- Produces: `lcu_scanner::PrepareHooks(std::uintptr_t)`, `EnableHooks()`, `ReleaseHooks()`, and `IsModalScanActive()`.

- [x] **Step 1: Write failing hook startup and lifecycle assertions**

Update the MinHook test double to retain four targets/detours, require all four hooks to be created before any are enabled, and expect four active hooks after successful attach. Add create/enable failure scenarios for the third and fourth hooks.

Add a `modal-scanner-lifecycle` scenario that invokes the recorded activation detour with a fake physical-mode object, verifies `IsModalScanActive()`, runs `UpdateCamDetour`, and verifies mouse input is suspended while `desiredState.Get().enabled` remains true. Invoke the recorded deactivation detour and verify the next camera update resynchronizes and accepts mouse input again. Repeat with F8 disabled during the scan and verify scanner exit does not re-enable it.

- [x] **Step 2: Run hook startup tests to verify RED**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts\Test-HookStartup.ps1
```

Expected: failure because only the camera and window hooks exist and `lcu_scanner` is undefined.

- [x] **Step 3: Add the scanner hook module**

Declare in `ScannerModeHooks.h`:

```cpp
MH_STATUS PrepareHooks(std::uintptr_t moduleBase);
MH_STATUS EnableHooks();
void ReleaseHooks();
bool IsModalScanActive();
```

In `ScannerModeHooks.cpp`, create hooks at activation RVA `0x28D740` and deactivation RVA `0x28D790` with exact Win64 signatures `void (__fastcall*)(void*)`. On activation, classify `*reinterpret_cast<std::uintptr_t*>(modeObject)` and publish a modal object before calling the original. On deactivation, call the original before removing the object so capture stays suspended throughout native teardown. Document both ordering decisions and every verified RVA/vtable dependency.

- [x] **Step 4: Integrate hook ownership and camera gating**

In `dllmain.cpp`:

- include `ScannerModeHooks.h`;
- prepare both scanner hooks after the camera/window hooks and before enabling any hook;
- enable them after the camera/window hooks;
- call `ReleaseHooks()` only after successful `MH_Uninitialize()`;
- pass `!lcu_scanner::IsModalScanActive()` as the existing third-person eligibility input to `IsMouseCameraActive` at every camera-state recheck.

Use the current inactive-camera path rather than creating a second suspension mechanism. Comment that repeated modal frames keep `needsCameraResync` true and that scanner state deliberately does not mutate `DesiredState`.

- [x] **Step 5: Register scanner hooks with build and test scripts**

Add `ScannerModeHooks.cpp/.h` to the project and filters. Add `ScannerModeHooks.cpp` and `ScannerModeState.cpp` to `scripts/Test-HookStartup.ps1`, plus the new failure and lifecycle scenarios.

- [x] **Step 6: Run hook startup tests to verify GREEN**

Run the command from Step 2.

Expected: every child-process scenario passes, including scanner lifecycle, all four create/enable failures, rollback, detach, and the existing ride recovery case.

- [x] **Step 7: Run focused state and camera tests**

Run:

```powershell
cl /nologo /std:c++17 /EHsc /W4 /WX src\tests\ScannerModeStateTests.cpp src\camera\ScannerModeState.cpp /Fe:Release\obj\ScannerModeStateTests.exe
.\Release\obj\ScannerModeStateTests.exe
cl /nologo /std:c++17 /EHsc /W4 /WX src\tests\MouseCameraStateTests.cpp src\camera\MouseCameraState.cpp /Fe:Release\obj\MouseCameraStateTests.exe
.\Release\obj\MouseCameraStateTests.exe
```

Expected: both executables report passed.

### Task 3: Full verification and documentation audit

**Files:**
- Modify if evidence differs: `docs/scanning-mouse-support.md`
- Inspect: all changed source, project, script, test, and documentation files

**Interfaces:**
- Consumes: completed scanner state, native hooks, camera handoff, and approved documentation.
- Produces: a Release x64 DLL and complete automated verification record; no external publication or game deployment.

- [x] **Step 1: Run the complete release build and automated suite**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts\Build-Release.ps1 -SkipPackage
```

Expected: Release x64 build and every standalone/startup/proxy test pass. Record any existing warnings separately; do not describe a warning-producing run as pristine.

- [x] **Step 2: Check patch hygiene and repository state**

Run:

```powershell
git diff --check
git status --short
git diff --stat
git diff -- docs/scanning-mouse-support.md src/camera/ScannerModeState.h src/camera/ScannerModeState.cpp src/game/ScannerModeHooks.h src/game/ScannerModeHooks.cpp src/game/dllmain.cpp src/tests/ScannerModeStateTests.cpp src/tests/HookStartupTests.cpp scripts/Build-Release.ps1 scripts/Test-HookStartup.ps1 lcu_mouse.vcxproj lcu_mouse.vcxproj.filters
```

Expected: no whitespace errors; only intended files are changed; documentation still matches the final implementation.

- [x] **Step 3: Audit the requirements against the final diff**

Confirm all four scan types are documented, only the three modal types suspend capture, F8 state is preserved, valuable reverse-engineering comments are present, vertical scanning remains a documented TODO, and GitHub/README follow-up remains a TODO rather than an unauthorized external change.

- [x] **Step 4: Report automated and manual verification boundaries**

Report the exact commands and outcomes. State explicitly that live in-game checks for audio, criminal, data, and detective scanning remain required unless they were actually performed on the built DLL. Do not deploy to the game directory without separately verifying the game is stopped and the user wants deployment.

## Post-implementation verification

The Release DLL was deployed after confirming the game was stopped and matching
the source and destination SHA-256 hashes. On December 15, 2026, the user
confirmed that the requested scanner behavior works in-game. Criminal, data,
and audio scanning use keyboard controls without mouse-camera interference;
mouse-camera control returns after modal scanning; detective scan remains
unchanged.
