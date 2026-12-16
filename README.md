# Lego City Undercover Plus


## Features

- Control the camera using your mouse
- Mouse sensitivity can be adjusted
- Right, Left, Middle, and Side mouse buttons all function
- Toggle mouse support on/off
- Toggle fullscreen / windowed mode.
- Persistent state for Red Brick extras (no more setting them every game!)
- The minimap now has the cardinal directions: N, S, E, W
- The minimap can be toggled to lock it into a "North is always up" state
- Configure Free Run challenge time, including an unlimited-time option.


## Installation

If you have trouble, please read [installation, upgrade, rollback, and troubleshooting guide](docs/INSTALL.md) for more detailed instructions.
It also discusses installing the mod manually, which is also very easy.

1. Close the game.
2. Download and extract the release ZIP to a separate folder.
3. Open PowerShell in the extracted ZIP folder and run this. Replace the game folder and edition as needed.

   ```powershell
   .\Install.ps1 -GameFolder "D:\Program Files (x86)\Steam\steamapps\common\LEGO City Undercover" -Edition Steam
   ```


## Build and package

With Visual Studio 2026 C++ tools (v145) and the Windows SDK installed:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/Build-Release.ps1
```

This builds Release x64, runs the existing and startup/proxy regression tests, then creates and checks a local ZIP under `Release/packages/`. It never publishes
a release or includes the game's original Steam or GOG DLL.  See the[startup investigation and v1.0.1 checklist](docs/release-startup-analysis.md).


## Usage

- Toggle Red Brick extras as usual. The mod keeps each slot's On and Off choices in `lcu-red-bricks.ini` and restores them when that slot is loaded. Each extra still needs to be unlocked in the loaded save.
- Mouse scroll adjusts camera distance (camera zoom)
- Adjust mouse sensitivity: in-game with Home/End buttons (increase/decrease sensitivity by `0.001`) or in the config file `lcu.ini`
- Toggle mouse support with F8.  Rebind with `lcu.ini` with a friendly name (e.g. `HOME`), single characters (e.g. `m`), or numeric/hexadecimal virtual-key codes.
- If the mouse stops working after a fast travel / limo ride / boat ride, toggle mouse support off with F8, wait a second, and toggle it back on.  Re-enabling gives the mod a chance to recover the camera without switching away from the game.
- Toggle fullscreen / windowed mode with F9.  Rebind with `[window] toggle`.  The default `mode=scale` uses `window_scale=0.80` of the largest window with the correct aspect ratio that fits the monitor.  Set `mode=fixed` to choose `window_width` and `window_height` client dimensions instead (default `1280x720`).
- Mouse-camera sensitivity is stored as `[mouse] sensitivity` and is adjusted in game with Home/End. Missing or invalid values use `0.003`.
- Hold the middle mouse button or the game's disguise wheel key, move toward a disguise, and release to select it. Escape cancels. [Mouse disguise wheel settings](docs/mouse-disguise-wheel.md)
- Scale only Free Run starting time and time-icon awards with `[freerun] FreeRunTimeMultiplier` in `lcu.ini`. The default is `1`; valid values are `0` through `10`. `0` hides the countdown and disables timeout while preserving all icon, finish, and reward requirements. [Free Run timer details](docs/free-run-time-multiplier.md)
- By default Left and right click are bound to Q + E.  Edit the ini file to change these or adjust your in game mappings accordingly.  Use virtual keycodes in ini https://learn.microsoft.com/en-us/windows/win32/inputdev/virtual-key-codes

## Recent Changes

- Added configurable, keyboard-only F8/F9 toggle bindings, with validation and defaults for invalid settings.
- Added scale-based and fixed-client-size windowed modes while preserving the game's aspect ratio in scale mode.
- `lcu.ini` is created with explanatory comments; updates retain comments while saving Home/End sensitivity changes.
- Added a Free Run-only timer multiplier with scaled time-icon awards and a completion-safe unlimited mode.
