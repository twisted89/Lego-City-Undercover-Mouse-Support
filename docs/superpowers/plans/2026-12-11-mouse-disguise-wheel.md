# Mouse-controlled disguise wheel implementation plan

> **For agentic workers:** Use superpowers:executing-plans and test-driven development. The steps below track implementation.

**Goal:** Add mouse steering and optional middle-button hold and release to the native disguise wheel.

**Architecture:** Keep the radial gesture independent of Win32 and the game. Bridge the current raw mouse callback and the verified single-player HUD callbacks. Scope analog substitution to the wheel's native selector and let the original update close, confirm and switch disguises.

**Tech stack:** C++17, Win32 Raw Input, MinHook, mINI, MSVC x64.

**Spec:** `docs/superpowers/specs/2026-12-11-mouse-disguise-wheel-design.md`.

## Global constraints

- Verify Steam DX11 `1.0.0.15609011` hook signatures. Disable the feature on unknown paths.
- Preserve native rendering, controls, gameplay restrictions and assigned characters.
- Leave the native wheel available to both players in co-op. Use the mouse only with one active player until routing is verified.
- Keep F8 and the wheel setting independent. Preserve legacy mouse messages when only the wheel requires raw input.

## Review focus

- A late delta into the dead zone must prevent confirmation of a stale highlight.
- A focus change or co-op join must discard the current mouse selection and its key or button edges.
- Escape must cancel without opening pause or reopening the wheel while its activation control is held.
- A locked mouse selection must never reach the native commit.
- The camera must discard both the previous camera delta at opening and the wheel delta at closing.

## Tasks

- [x] Add `MouseDisguiseWheelTests.cpp` and the pure gesture state in `src/input/MouseDisguiseWheel.*`. Cover the eight sectors, dead-zone return, hysteresis, release eligibility, motion after release and mouse binding conflicts.
- [x] Add settings tests for the defaults, alternatives and invalid values. Integrate with `Settings` and the existing INI migration in `dllmain.cpp`.
- [x] Add a raw-input lifecycle case for observing wheel input with legacy messages enabled and extend the registration modes.
- [x] Add `src/game/MouseDisguiseWheelHooks.*` and connect Raw Input, native wheel activation, highlight, confirmation and Escape handling.
- [x] Run `scripts/Build-Release.ps1 -SkipPackage`, check `git diff --check`, and review the change. A separate process mapped the installed Steam executable without running it and verified that all five wheel hooks install and remove successfully.
- [x] Verify the rendered order in the live Steam wheel. Deploy the corrected DLL, verify its SHA-256, and confirm the corrected directions with the player.
- [ ] Complete the broader gameplay checks for stock and remapped controls, Escape, menus, Free Play and co-op.
