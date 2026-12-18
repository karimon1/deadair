# Map format (`maps/<name>.dam`)

Maps are plain text, one directive per line. `#` starts a comment. Coordinates are in game units
(about 1 inch), with +Y up. The player hull is 30×56×30, the eye height is 48, the step height
is 18 and the jump apex is about 45.

| Directive | Arguments |
|---|---|
| `name` | `"DISPLAY NAME"` |
| `ambient` | `r g b`: base light added everywhere |
| `fog` | `r g b density`: exponential fog |
| `sky` | `r g b`: tint for sky surfaces and sludge reflections |
| `box` | `x0 y0 z0 x1 y1 z1 MATERIALS [flags]` |
| `wedge` | `x0 y0 z0 x1 y1 z1 DIR MATERIALS [flags]`: a ramp rising toward `DIR` (`+x -x +z -z`) |
| `light` | `x y z r g b radius [steady\|flicker\|buzz\|pulse]` |
| `spawn` | `x y z yaw` |
| `item` | `TYPE x y z`, where TYPE is one of `health mega armor shard launcher rifle ammo_launcher ammo_rifle ammo_noise` |
| `pad` | `x0 y0 z0 x1 y1 z1 vx vy vz`: jump-pad trigger volume and launch velocity |
| `prop` | `MODEL x y z yaw scale`, where MODEL is one of `desk crt chair cabinet cooler plant head camera speaker totem` |
| `hurt` | `x0 y0 z0 x1 y1 z1 dps`: damage volume |

**Materials.**
- `MATERIALS` is `SIDES`, `SIDES/TOP` or `SIDES/TOP/BOTTOM`.
- Available materials: `concrete tile_green ceiling carpet grate hazard woodpanel rust crtwall
  lightpanel sludge sky tile_blue block poster padmat checker drywall`.

**Brush flags.**
- `solid` (default)
- `clip`: player-only and invisible
- `sludge`: liquid volume
- `nodraw`
- `scale=N`: texture scale

**Lighting.** Lighting is baked per vertex when a map loads, using shadow rays. Styled lights
animate at runtime.

**Bots.** Bot navigation is generated automatically: walkable brush tops are sampled, and each
link is validated by simulating real movement (walking, dropping, jumping, pads). No manual
waypoints are needed.

**Validation.** Run `deadair_tests` to check that a new map loads, that every spawn is clear,
and that items are reachable by the navigation graph. The gameplay tests do this for
`sublevel9`.
