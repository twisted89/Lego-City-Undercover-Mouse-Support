# Minimap compass

The compass uses the angle consumed by the PDA compass and draws four upright labels on the primary gameplay minimap. The optional north-up mode changes the native gameplay map's rotation target.

## Configuration

Press **F10** during gameplay to switch between the original rotating minimap and north-up. The shortcut changes the current session's orientation, and `MinimapNorthUp` sets the starting orientation for the next launch.

The mod adds this section to `lcu.ini` when it creates the file or updates an older file. Restart the game after editing the file. The Boolean settings accept `true` or `false` and `1` or `0`. `MinimapNorthUpToggle` accepts a key name such as `F10`, a virtual-key code, or `off` to disable the shortcut.

```ini
[minimap]
MinimapCompass=true
MinimapNorthUp=false
MinimapNorthUpToggle=F10
```

Set both Boolean options to `false` to start with the game's original minimap. Set `MinimapNorthUpToggle=off` as well to disable all minimap hooks. The shortcut works with the compass hidden.

## Reverse-engineering evidence

The observations below refer to the Steam DX11 executable `1.0.0.15609011`.

- The per-player map contexts in `GAME7.DAT` both load `map/map.baml`. Its named layers include `mapBG` and `mapTiles`. The separate `mapoverlays/compass.baml` contains `_compassElement` with `compassArrow` and `compassN` image children. It has no E/S/W labels.
- The PDA initializes the compass helper at RVA `0x2761A0` with the map model at `UIPlayerMap + 0x100`. RVA `0x24DB50` resolves `compass` and then `_compassElement`. RVA `0x250060` reads the float at map model `+0x16C` and passes its negation to the UI rotation setter at `0x1E92A0`.
- The map transform path at `0x22C5C0` reads the same field, wraps it against π and 2π, and applies its negative to the map surface. The mod uses that angular reference, with zero at the top just as in the PDA compass asset. The asset and code establish the convention. Live landmark comparison remains a separate check.
- The native marker update at `0x23E1F0` calculates a heading from the character or vehicle transform. At `0x23E2E1` it subtracts the map angle before setting the marker rotation. This is the reason to investigate the native target for north-up.
- The normal camera-follow path in `0x23E000` sends the target angle in `xmm1` to `0x2384B0` at two call sites. North-up substitutes zero for the target at those sites. The native map model, smoothing, waypoint and pin code continue to run. Other callers of the rotation setter retain their original target.
- The compass samples the native map submission at `0x23D280`, on the call from `0x254B80`. This call runs after the renderer's HUD check and after the map update. The mod also checks the player map's active flag, the PDA overlay flag and the existence of a map surface. The DXGI frame-end routine at `0x442610` resolves the existing swap chain. Its `Present` call at `0x442B50` supplies the rendering point and its HRESULT is preserved.

## Rendering and limitations

Instantiating `_compassElement` under the gameplay HUD would require a verified way to attach a PDA layout component to the live gameplay HUD tree. Its native asset also supplies only N and the arrow. The fallback draws four small outlined glyphs on the current DX11 back buffer using `ID3D11DeviceContext1::ClearView`. It uses two calls, draws without changing graphics pipeline state, and releases the render target view before the game presents so the view does not pin a resizable back buffer.

The labels use an inset based on the primary player's hexagon in the stock 1280×720 PC HUD. The overlay scales with the back buffer. The native UI's live HUD rectangle has yet to be identified, so unusual aspect ratios and split-screen layouts need separate checks. The overlay currently labels player one only. [PC HUD reference screenshot](https://www.pcgames.de/LEGO-City-Undercover-Spiel-11871/Tests/review-1226138/)

## In-game checks

1. Load free roam at the Cherry Tree Hills police station. Open the PDA, use its N marker to orient the full map, and note which side of the station the waterfront and Auburn Bay Bridge are on. Close the PDA and compare those same features against the minimap labels.
2. Rotate the camera through a full turn without moving. The four labels should stay upright and move around the same perimeter as the roads. Walk, drive and fly with an active waypoint. Repeat while turning each vehicle and check that the direction to the waypoint agrees with the full map.
3. Press F10 to enter north-up and hold it briefly. The mode should switch once. Turn on foot and in each vehicle. The streets and cardinals should stay north-up, the player arrow should show heading, and the waypoint and pins should stay on their geographic positions. Press F10 again and confirm the minimap rotates normally. Check the PDA opens and still rotates normally.
4. Test windowed and fullscreen layouts, pause, loading, HUD hide, and a ferry transition. Run once with only north-up enabled and again with both settings disabled. Compare frame pacing to the original HUD under the same conditions.

`scripts/Build-Release.ps1 -SkipPackage` builds the DLL and runs automated settings, compass geometry, input, proxy and hook startup tests. It does not exercise the game renderer, landmark comparison or vehicle transitions.
