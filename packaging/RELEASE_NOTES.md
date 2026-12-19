**SLOPARENA**: a fast multiplayer arena shooter set inside a late-90s broadcast that went wrong.

### New in 1.3.0
- **Not compatible with 1.2.0 or older.** The network protocol is now version 5; players and servers
  must all update.
- Headshots: the server tests separate head and body volumes. Headshots deal double damage (2.5x for
  the sniper rifle) and get their own hit marker, sound and kill-feed tag.
- New weapon SIGNOFF, a bolt-action sniper rifle with a 4.5x scope. It replaces the beam-firing
  Broadcast Rifle, which is gone together with its pickups and ammo.
- New weapon names: DROPOUT (was Noise Carbine), BLACKOUT (Signal Mortar), HARDLINE (Static Rifle) and
  CROSSTALK (Shortwave Carbine).
- Rebuilt DROPOUT red dot: a large open sight with clear glass. The dot sits exactly on the line of
  fire, and aimed shots barely spread.
- More damage per hit: a full-health player falls to 5-7 body hits from the automatics. Armor
  absorbs half instead of two thirds.
- Fixed: shots at the top of a visible head passed through it; an empty weapon kept being re-selected
  while firing; a client clock running fast was rewound by 300 ms.
- Players are now suited characters with sunglasses, stubble, jointed legs and arms, and a subtle idle
  sway. Their tie and mic pack show the player color.
- The wheel cycles only carried weapons, exactly one per notch, and a wheel direction bound to
  another control no longer changes weapon as well.
- The weapon list is gone from the HUD. It shows the rounds left, and the weapon's name briefly
  after switching.
- New firing, impact, hit and headshot sounds, with stronger recoil, flashes and surface impacts.
- Fixed: "Mouse 2" meant the middle button, so right-click did not aim. Mouse 2 is now the right button
  and Mouse 3 the middle one. If you had captured either of them in Controls, capture it again.
- Saved settings from 1.1 that had both jump and aim on Mouse 2 are repaired: jump moves to Left Alt.
- The installer script adds a `sloparena` command and menu entry.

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
