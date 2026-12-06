# Red Brick persistence

The mod writes choices for all 40 Red Brick extras to `lcu-red-bricks.ini` beside `steam_api64.dll`. The four save slots have separate sections. One `ringtone` key records the selected ringtone or Off, and `brick6` through `brick40` follow the menu order for the rest of the extras. Missing choices use the game's defaults. An explicit Off replaces a previously saved On. If a stud multiplier has no saved choice in the new file, the mod reads its choice from the earlier `lcu-studs.ini` file if present.

## Steam executable evidence

Offsets below are RVAs in `LEGOLCUR_DX11.exe` version `1.0.0.15609011`, SHA-256 `624FED07274BBD105D1D571ECB97A290DF6F6F0AFF76898C516890DA6D136F76`. The hooks check the mapped executable's architecture, size, and relevant instruction bytes before installation.

| RVA or field | Evidence |
| --- | --- |
| `0x264CAA`, `0x7F182F` | Both Extras toggle paths invert the current state and call `0x7EFD10`. The mod recognizes the two call return addresses to record player choices. |
| `0x7EFD10` | Takes the descriptor in RCX and the toggle value in EDX. Callers also supply an integer in R8D, which this executable overwrites before reading. Returns the descriptor's index in EAX, or `-1`. Updates the active byte, rebuilds cached flags, and sends the game's Extras event. |
| `0x80D96E`, `0x8E9156` | World setup and update call the refresh thunk at `0x7EFDD0`, which jumps to `0x7EFDE0`. The native setter calls `0x7EFDE0` directly, so a restored choice can refresh the cached flags without reentering the mod's restore code. |
| `0x7EF800`, `0x7EF9B0` | The PC menu checks availability and unlock status before toggling. The mod uses both checks before restoring a choice. |
| `0x3A37A`–`0x3A464` | The Extras event turns the other four ringtones off when a ringtone is enabled. The mod retains a single choice for the group. |
| `0x1C7A830` with `+0x335D` | `0x3E221`–`0x3E246` sets this mode flag for `Lego_City`. The native Extras event and world setup reject Nitrous, Instant Vehicles, Unlimited Dynamite, and Super Minifigure outside that mode. |
| `0x1C7D3E0`, `0x34930` | The first is the primary player pointer returned by `0x7E43C0`. Restore waits for it before emitting Extras events. The second is the placement check called by the legacy Extras menu before enabling Super Minifigure. The mod attempts it once per world and slot, with another attempt allowed on return to the city. |
| `0x11755F8`, entry `+0x1A` | The Extras manager pointer leads to the entry array at `+0x00` and count at `+0x08`. The setter uses a `0x20`-byte stride and writes the active byte at `+0x1A`. Read-only inspection verified all 40 descriptor pointers and their names in the running Steam game. The mod checks each pointer against the corresponding entry in `redBrickDescriptors` before applying or recording a choice. |
| `0x11772A0`, `0x1177300`, `0x1177348` | The first settings file used `x2`, `x4`, and `x6` for these three descriptors, verified at zero-based indices 11, 12, and 13. |
| `0x1A98068`, `0xDCF598`, `0x2EB240` | The Steam save manager pointer, its vtable, and its slot getter. The native path builder at `0xB546E0` uses the getter and adds one to format `Slot%d` for indices 0–3. Runtime inspection confirmed index 3 for Slot 4. |

The game clears active extras during loading at `0x7EFE70`. The mod restores choices on the world update once the player and the loaded slot are ready. Only the game's setter changes the active extras, and the mod writes its preferences to its own file.

## In-game verification

1. Load a slot with several Red Bricks unlocked. Set a mix of On and Off in Extras across different types, such as a scan upgrade, a stud multiplier, and Instant Vehicles.
2. Quit to desktop, restart, and load that slot. Check the Extras settings and use the enabled effects.
3. Turn a previously enabled extra Off, restart, and check that it stays Off.
4. Load a different slot and check that it uses its own choices and unlocks. Return to the first slot and check that its choices are restored.
