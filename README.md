# SLOPARENA

![SLOPARENA: six suited characters in the LONGWAVE yard](docs/images/banner.jpg)

*A continuous broadcast from Sublevel 9.*

SLOPARENA is a fast multiplayer arena shooter for Linux. It's native C++20 with OpenGL 3.3
core, SDL3, OpenAL Soft and ENet, and has no engine or web runtime. It's set in a surreal
low-budget future that looks like a late-90s institutional broadcast: brutalist office
interiors, harsh fluorescent light, sickly green-yellow and cold blue, crushed shadows, analog
video artifacts, and hostile teletext typography. All art, sound, text, models and maps are
original and procedurally generated in this repository.

## Screenshots

![SLOPARENA title screen](docs/images/title-screen.jpg)

| | |
|---|---|
| ![SIGNOFF sniper scope](docs/images/signoff-scope.jpg) SIGNOFF, 4.5x scope | ![DROPOUT red-dot sight](docs/images/dropout-red-dot.jpg) DROPOUT, red dot |
| ![HARDLINE in the LONGWAVE yard](docs/images/longwave-yard.jpg) HARDLINE on LONGWAVE | ![BLACKOUT mortar on SUBLEVEL 9](docs/images/blackout-mortar.jpg) BLACKOUT on SUBLEVEL 9 |

All frames were rendered by the game, with characters posed for the camera. The name was added to
the banner and the four weapon shots afterwards.

## Quick start

Version 1.3.0 adds headshots, a scoped sniper rifle, a rebuilt red-dot sight and animated
characters. Multiplayer now uses protocol version 5: 1.3.0 and 1.2.0 (or older) cannot play
together in either direction, so all players and servers must update.

```sh
./run_game.sh        # builds on first run, then launches the client
./run_server.sh      # dedicated server using config/server.cfg (type 'help' for the console)
```

To install the `sloparena` command and a menu entry for your user (no root needed), run
`packaging/install_desktop_entry.sh`.

### Windows

Download `SLOPARENA-windows-x64.zip` from the
[latest release](https://github.com/karimon1/sloparena/releases/latest), extract it and run
`deadair.exe`. Windows and Linux players can join each other's servers: the network protocol is
identical. The Windows build is produced by GitHub Actions (MSYS2 / MinGW-w64, see
`.github/workflows/build.yml`). Published releases can be older than this branch; check that both
sides run the same version. Every build of `main` also has a Windows artifact under Actions.

Requirements and installation steps for other distributions are in
[DEVELOPMENT_ENVIRONMENT.md](DEVELOPMENT_ENVIRONMENT.md).

## Playing

| Input | Action |
|---|---|
| Mouse | look |
| Xbox controller | left stick move, right stick look, A jump, B crouch, RT fire, LT aim, bumpers change weapon, Start menu |
| W A S D | move |
| Space | jump. Hold to bunny-hop: speed is kept on landing |
| Left Ctrl | crouch |
| Mouse1 / Mouse2 | fire / aim (red dot on DROPOUT, scope on SIGNOFF) |
| 1 2 3 4 5 | select a weapon |
| Wheel up / down | previous / next carried weapon, wrapping around; missing weapons are skipped |
| Q | next carried weapon |
| Tab | roster (scoreboard) |
| T | chat (multiplayer) |
| Esc | menu. Single player pauses |
| F9 / F11 / F12 | reload shaders, fullscreen, screenshot (`~/.config/deadair/screenshots/`) |

**Movement.** Movement is Quake-style. You can gain speed beyond the run speed by strafe-jumping
(turn the mouse smoothly while holding a strafe key in the air) and by bunny-hopping. Air control
lets you curve mid-flight. Stairs and ledges up to 18 units step automatically. Jump pads launch
you to the upper levels, and the mortar's splash knocks you back, so you can mortar-jump (at
half self-damage).

**Weapons.** Damage is for body hits. Player health is 100.

| Weapon | Role | Damage | Headshot | Rate |
|---|---|---|---|---|
| **DROPOUT** | red-dot carbine, your starting weapon | 15 | x2 | 600 RPM |
| **BLACKOUT** | splash mortar with knockback | 100 direct / splash | - | 75 RPM |
| **SIGNOFF** | scoped bolt-action sniper rifle | 80 | x2.5 (200) | 46 RPM |
| **HARDLINE** | heavy automatic rifle, accurate at mid range | 21 | x2 | 600 RPM |
| **CROSSTALK** | compact automatic for close range | 15 | x2 | 800 RPM |

Hold Mouse2 (or Xbox LT) with DROPOUT for about 2.2x magnification through its red dot, or with
SIGNOFF for a 4.5x scope. Shots go exactly where the dot or reticle points once the sight is up
(under 0.2 s); from the hip both weapons spread, SIGNOFF heavily. Look sensitivity scales with the
magnification.

**Headshots.** The server tests a separate head volume. A SIGNOFF headshot kills a full-health
player even through 100 armor. Headshots have their own gold hit marker, sound and kill-feed tag.
Armor takes half of all damage until it runs out.

Open **Settings → Controls** and click or select a binding to capture a key, mouse button or
wheel direction. A wheel direction bound there does only that and stops cycling weapons. The new assignment is saved as soon as it is captured; Escape cancels, and
Backspace/Delete clears it.

**Items.** VITAL FLUID (+25), MEGA DOSE (+100, up to 200), CORPORATE ARMOR (+50), PLATE (+5)
and ammo.

### Single player
In MENU → SINGLE PLAYER you choose:
- 1–7 bots
- difficulty, from INTERN to OWNER
- time limit, frag limit and arena

The match runs on an in-process authoritative server over the loopback interface, so it uses the
same code paths as online play. Esc pauses and the pause menu can restart the match.

### Multiplayer
- **Server browser.** Finds LAN servers by UDP broadcast and queries your favorites directly
  (internet servers), showing ping, map and player counts.
- **Join by address.** Accepts `host`, `host:port` or `ip:port`. The default port is 27960/UDP.
- **Host a server.** Starts `deadair_server` as a separate process with the settings you choose,
  then joins it. Other players connect to your IP and port. For internet play, forward the UDP
  port on your router.
- **Dedicated server.** Run `./run_server.sh` or `deadair_server --sv_port=27960 ...`. Bots
  leave one at a time as humans arrive.
- **Connection loss.** When the link drops, the HUD shows SIGNAL LOST and the client
  reconnects automatically (up to 15 attempts). Your score is restored if you return within
  `sv_reconnect_grace` seconds.

## Building manually

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release        # -DDEADAIR_BUILD_CLIENT=OFF for a server-only build
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure            # unit, integration, shader and multi-process tests
cmake --install build --prefix ~/.local               # optional install (bin/ incl. `sloparena`, share/deadair, .desktop, icon)
```

Built executables:

| Binary | Purpose |
|---|---|
| `deadair` | graphical client |
| `deadair_server` | dedicated server (no GPU, audio or SDL needed) |
| `deadair_headless` | scriptable bot-less network client, used by the multi-process test |
| `deadair_assetgen` | regenerates `assets/models/*.obj` and `packaging/deadair.png` |
| `deadair_tests` | test suite |

## Configuration

- **Client.** Shipped defaults are in `config/client.cfg`. Your settings are saved to
  `~/.config/deadair/client.cfg`. Any key can be overridden for a single run, e.g.
  `./run_game.sh --r_scale=0.75 --connect=10.0.0.5`. These overrides are not saved.
- **Server.** Settings are in `config/server.cfg` (all keys are documented there) and accept the
  same `--key=value` / `+key value` overrides.
- **Graphics.** Every remaining signal effect (grade, chroma, VHS bleed, noise, distortion and
  persistence) can be toggled and tuned independently. Use
  MENU → SETTINGS → SIGNAL EFFECTS, or the `fx_*` keys.
- **Older GPUs.** Lower `r_scale` (internal resolution), set `r_quality = 0`, set
  `fps_max = 60`, or turn off `fx_persistence`.

Measured on an Intel HD Graphics 6000 (Broadwell iGPU, Mesa 26) at 1440×847 with vsync off,
with all remaining effects on and 3 bots: about 110–150 FPS on average. Bandwidth is about 5–7 KB/s
downstream and about 5 KB/s upstream per client. The HUD telemetry shows live FPS, latency,
bandwidth, packet loss, snapshot rate and prediction error.

## Project layout

| Path | Contents |
|---|---|
| `src/core` | math, logging, config (cvars), filesystem / data-root discovery, RNG |
| `src/physics` | brush collision (swept AABB traces, grid broadphase), player movement (`pmove`) |
| `src/gameplay` | map format and loader, authoritative game simulation, weapons, items, match flow |
| `src/networking` | wire protocol, bounds-checked serialization, ENet helpers, LAN discovery |
| `src/server` | dedicated / embedded server: connections, validation, lag compensation, snapshots |
| `src/client` | network session (prediction, reconciliation, interpolation), app, game view, browser |
| `src/bots` | navigation graph (validated by simulating movement), A*, bot brains |
| `src/renderer` | GL loader, shader manager with hot reload, textures, world/model/particle rendering, post chain |
| `src/ui` | font baking, 2D batch, Windows-era server browser style menu framework, HUD |
| `src/audio` | procedural sound synthesis, OpenAL spatial playback and ambience |
| `src/assets` | procedural meshes (props, characters), OBJ I/O |
| `src/utilities` | small standalone helpers (PNG encoder) |
| `include/deadair` | public headers (version) |
| `shaders/` | modular GLSL: `common/` includes, `world/`, `fx/`, `ui/`, `post/` |
| `maps/` | arenas (`.dam` text format): `sublevel9`, `longwave` |
| `assets/` | generated models and the bundled font (DejaVu Sans Mono, see its LICENSE) |
| `config/` | example client/server configuration |
| `tests/` | test suite, shader validation, multi-process multiplayer test |
| `docs/` | [NETWORKING.md](docs/NETWORKING.md), [SHADER_GUIDE.md](docs/SHADER_GUIDE.md), [MAP_FORMAT.md](docs/MAP_FORMAT.md) |
| `third_party/` | ENet 1.3.18 (MIT), stb_truetype (public domain), Khronos GL headers (MIT), vendored |

## Credits and licenses

All game code, shaders, maps, models, textures, sounds and text are original to this project.
Vendored third-party code:
- ENet: MIT license, `third_party/enet/LICENSE`.
- stb_truetype: public domain / MIT.
- DejaVu Sans Mono Bold: Bitstream Vera / DejaVu license, `assets/fonts/DejaVu-LICENSE.txt`.

The visual direction is inspired by the general aesthetic of late-90s surreal broadcast media.
No footage, logos, characters or assets from any existing work are used.
