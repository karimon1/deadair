**SLOPARENA**: a fast multiplayer arena shooter set inside a late-90s broadcast that went wrong.

### New in 1.2.0
- Renamed the game identity to SLOPARENA, with a black menu backdrop and a compact Windows-era server-browser interface.
- Added Xbox-compatible SDL gamepad support with analog movement/look, triggers, menu navigation and weapon cycling. Right-click / LT aims the Noise Carbine through its open red-dot sight.
- The armament panel now lists only weapons currently carried.
- Refined the Noise Carbine optic: an open hood, blended clear lens, centered red aiming point and roughly 2× ADS zoom.
- Added two original AK-inspired automatic weapons: STATIC RIFLE and SHORTWAVE CARBINE, with
  procedural models, pickups, ammunition, bot preferences and appearances on both arenas.
- Added layered firearm synthesis, one-shot muzzle effects, casings, impact sparks, weapon kick and
  recovering aim climb. Automatic-fire spread grows during a burst and recovers after release.
- Replaced typed control names with key, mouse-button and wheel capture in Controls. Duplicate keys
  are cleared, Backspace/Delete clears a binding, and RESET TO DEFAULTS restores shipped controls.
- Removed the full-screen CRT emulation pass and its scanline, curvature, interlace and vignette
  settings. Remaining analog signal effects stay independently configurable.
- Network protocol version 4 carries ammo for all five weapons. Version 3 clients and servers cannot
  join version 4 games; every player must update.

### New in 1.1.0
- New map **LONGWAVE // TRANSMISSION LINE** (`longwave`): a long, wide level running from a tall
  lobby through the zigzag archive stacks and an open-sky antenna yard with a sludge canal to the
  pillared switching hall. A service tunnel loops back to the start. Pick it under *Arena* in the
  single-player or host menu.
- Fix: large floors no longer vanish when a pillar or crate stands at their centre.


### Windows
Download `SLOPARENA-windows-x64.zip`, extract it anywhere and run `deadair.exe`. Read
`README-WINDOWS.txt` for hosting and joining.

### Linux
Build from source: `./run_game.sh` (see README.md and DEVELOPMENT_ENVIRONMENT.md).

Windows and Linux players can play together: the network protocol is identical.
