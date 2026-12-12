# Mouse disguise wheel

Hold the **middle mouse button** or your configured disguise wheel key. Move the mouse toward an icon and release the button or key to choose the highlighted disguise. Move back to the center or press **Escape** to cancel. The wheel uses the character assigned to the chosen category in the game.

Edit `lcu.ini` while the game is closed. The mod adds the section automatically to an older configuration.

```ini
[disguisewheel]
MouseDisguiseWheelEnabled=true
MouseDisguiseWheelButton=Middle
MouseDisguiseWheelSensitivity=1.0
MouseDisguiseWheelDeadZone=24
MouseDisguiseWheelHysteresisDegrees=5
```

`MouseDisguiseWheelButton` accepts `Middle`, `X1`, `X2`, or `off`. With `off`, open the wheel using the game's configured control and steer it with the mouse. F8 continues to toggle the mouse camera independently. The dead zone is measured in scaled raw mouse counts. `24` is the initial value pending live tuning across mouse sensitivities.

If your active game controls already use the chosen mouse button, the game keeps its binding. Use one of the other wheel buttons or your usual wheel key. The stock keyboard-and-mouse profile can already bind the middle button.

The mouse controls target player one in solo gameplay on the verified Steam DX11 layout. In local co-op, the game continues to handle its own wheel controls. The mod uses the original highlight and disguise transition, with an extra check that a released mouse gesture still matches the native highlight. The reverse-engineering notes give the native call sites and HUD layout findings. [Native integration design](superpowers/specs/2026-12-11-mouse-disguise-wheel-design.md)

Mouse gestures snap to the sectors shown on the gameplay wheel. Construction is straight left at 9 o’clock, and Astronaut is down-right. Controller and keyboard navigation still use the game's selector, which can step through an intermediate disguise.

The optional native regression test checks all 64 opening and target combinations in one update each. It also checks controller stepping, highlight sound, locked categories and return to center. Run the build with your Steam game folder to include it. The test maps a copy of the executable in its own process.

```powershell
.\scripts\Build-Release.ps1 -SkipPackage -GameFolder "D:\Program Files (x86)\Steam\steamapps\common\LEGO City Undercover"
```

## In-game verification

1. In free roam, open and release the wheel without moving. Hold again and try each of the eight directions. Repeat with the configured wheel key and the middle button. Check that locked slots preserve the current disguise.
2. Move out, return to center, then release. Repeat with Escape while still holding the opening control. Check that the game stays in gameplay and that pressing Escape anew can still open pause.
3. Repeat in Free Play and after reassigning a disguise at a booth. Check camera handoff with fast movements around opening and release, and repeat with the mouse camera toggled off.
4. Check focus loss and a second player joining. Compare wheel behavior with `MouseDisguiseWheelEnabled=false`.
