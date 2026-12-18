# Shader guide

All rendering in DEAD AIR uses the custom GLSL 3.30 core programs in `shaders/`. Each program
is a `<name>.vert` / `<name>.frag` pair. A program with no `.vert` file uses
`common/fullscreen.vert`, a fullscreen triangle built from `gl_VertexID`.

```
shaders/
  common/  fullscreen.vert, noise.glsl, fog.glsl, lighting.glsl, retro.glsl   (include-only helpers)
  world/   world (level geometry), sky, sludge
  fx/      model (props, characters, items, viewmodel), particle, shadow
  ui/      ui (menus, HUD, text)
  post/    grade, chroma, vhs, persist, crt, copy
```

## Includes

`#include "common/noise.glsl"` is expanded by the engine's preprocessor (`ShaderManager`).
- Paths are relative to `shaders/`.
- Includes may nest, up to a fixed depth.
- `#version 330 core` must be the first line of every `.vert`/`.frag` file, never of an
  include.
- The validator test expands includes the same way and compiles every stage with
  `glslangValidator`.

## Vertex attribute contract

The engine binds attribute names to fixed locations before linking, so any shader can declare
any subset of them:

| Location | Name | Used by |
|---|---|---|
| 0 | `aPos` | all |
| 1 | `aNormal` | world, model |
| 2 | `aUV` | world, model, particle, ui, shadow |
| 3 | `aColor` | model (rgb + emissive class in alpha), particle, ui |
| 4 | `aLight` | world: baked steady vertex light |
| 5 | `aStyled` | world: per-channel weight of the flicker / buzz / pulse light styles |
| 6 | `aStyleColor` | world: color of the styled light |
| 7 | `aLayer` | world: texture-array layer (material id) |

## Common uniforms

| Uniform | Meaning |
|---|---|
| `uViewProj`, `uModel` | camera and object matrices (column-major) |
| `uCamPos`, `uTime` | camera position, seconds since start |
| `uFogColor`, `uFogDensity` | from the map; see `common/fog.glsl` |
| `uDynPos[8]`, `uDynColor[8]`, `uDynCount` | dynamic point lights (xyz + radius); see `common/lighting.glsl` |
| `uStyle` | current intensities of the 3 light styles (world) |
| `uAffine`, `uSnap` | retro switches: affine UV blend 0..1, vertex snap grid (0 = off) |

Post passes receive:
- `uSrc` (unit 0), `uNoise` (unit 1), `uHistory` (unit 2, persistence only)
- `uResolution`, `uSrcResolution`, `uTime`, `uFrame`
- `uSignalLoss` and `uGlitch`, which are driven by gameplay

## The post chain

```
scene (render scale, nearest upscale) → grade → chroma → vhs → persist → [UI drawn here] → crt | copy → window
```

1. **grade**:
   - crushed blacks and per-channel gamma
   - green-blue shadows and jaundiced highlights
   - desaturation and blown highlights
   - damage and flash overlays

   It always runs, because it also upscales from the internal resolution.
2. **chroma**: radial chromatic aberration plus a constant horizontal channel misregistration.
3. **vhs**:
   - line jitter and a rolling tracking band (*distortion*)
   - YIQ chroma bleed (*vhs*)
   - grain, dropouts and head-switching noise (*noise*)
   - full static when the signal is lost
4. **persist**: bright pixels linger (phosphor-style frame persistence).
5. UI is drawn at window resolution after the analog passes. Text stays readable, and the final
   CRT pass still makes it feel like part of the picture.
6. **crt**: barrel curvature, scanlines, aperture grille, interlaced fields, halation and
   vignette. If `fx_crt = 0`, **copy** runs instead.

Each stage has its own enable switch and strength (`fx_*`). A disabled stage is skipped
completely and costs no GPU time. The chain never makes the game unreadable: the defaults are
tuned so that enemies, items and the crosshair stay clear, and every effect can be turned down.

## Hot reload and errors

* `ShaderManager` records the modification time of each program's files and includes. With
  `r_shader_reload = 1` it polls about twice a second and rebuilds changed programs. F9 forces a
  full reload.
* If a compile or link fails, the driver log (labelled with program and stage) goes to
  the console and the HUD, and **the previous working program stays active**. A typo never
  blacks out the screen.
* All programs are compiled at startup, so a broken file is reported immediately.

## Validating

```sh
tests/validate_shaders.sh glslangValidator     # or: ctest --test-dir build -R shader
```

## Writing a new effect

1. Add `shaders/post/myfx.frag` with `#version 330 core`, `in vec2 vUV;`, `uniform sampler2D
   uSrc;` and `out vec4 fragColor;`.
2. In `PostFX::process` (`src/renderer/postfx.cpp`), add a stage: `Shader* s = sm.get("post/myfx");`,
   call `common(s)`, set your uniforms, then call `pass(s, *src, *dst); next();`.
3. Add a setting to `PostSettings`, read it in `Renderer::applyConfig`, and expose it on the
   SIGNAL EFFECTS page in `GameApp::effectsPage`.
