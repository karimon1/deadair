# Development environment

## Audited system (the machine this was developed and tested on)

| Item | Detected |
|---|---|
| Distribution | Manjaro Linux (Arch-based), package manager `pacman` (+ `yay`) |
| Kernel | Linux 6.18 x86_64 |
| CPU / RAM | Intel Core i5-5350U (2C/4T), 7.7 GB |
| GPU / driver | Intel HD Graphics 6000 (Broadwell GT3), Mesa 26.2, OpenGL 4.6 core |
| Display | X11 session |
| Compiler | GCC 16.2.1 (clang also present) |
| SDL | SDL3 3.4 (sdl2-compat also installed) |
| Audio | OpenAL Soft 1.25, PulseAudio API on PipeWire |
| Shader tools | glslangValidator 16.6 |
| Missing at audit | cmake, ninja, enet, glm |

### How the missing pieces were handled (no root required)

`sudo` needs an interactive password, so nothing was installed system-wide:

* **CMake 4.2.1.** The official Kitware binary was unpacked to
  `~/.local/opt/cmake-4.2.1-linux-x86_64`. `cmake`, `ctest` and `cpack` are symlinked into
  `~/.local/bin`, which is on `PATH`. To remove it, delete that folder and the three links.
* **ENet 1.3.18 (MIT).** Vendored in `third_party/enet` and built as a static library by CMake.
* **stb_truetype (public domain).** Vendored in `third_party/stb`.
* **glm.** Not used. The engine has its own small math library (`src/core/math.h`).
* **ninja.** Optional. CMake's default Makefile generator is used.

No system configuration, bootloader, kernel, partition or security settings were touched.

## Requirements

* C++20 compiler (GCC ≥ 11 or Clang ≥ 14)
* CMake ≥ 3.20
* SDL3 development files (client only)
* OpenGL 3.3 core capable driver (client only)
* OpenAL Soft development files (client only)
* pkg-config
* Optional: `glslangValidator`, which runs the shader validation test

The dedicated server (`-DDEADAIR_BUILD_CLIENT=OFF`) needs only a compiler and CMake.

### Package commands by distribution

Arch / Manjaro / EndeavourOS:

```sh
sudo pacman -S --needed base-devel cmake pkgconf sdl3 openal glslang
```

Fedora:

```sh
sudo dnf install gcc-c++ cmake pkgconf-pkg-config SDL3-devel openal-soft-devel glslang
```

Debian 13 / Ubuntu 25.04 and newer (SDL3 is packaged):

```sh
sudo apt install build-essential cmake pkg-config libsdl3-dev libopenal-dev glslang-tools
```

openSUSE Tumbleweed:

```sh
sudo zypper install gcc-c++ cmake pkg-config SDL3-devel openal-soft-devel glslang-devel
```

Where SDL3 isn't packaged, build it from source:

```sh
git clone https://github.com/libsdl-org/SDL
cmake -S SDL -B SDL/build -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build SDL/build -j && cmake --install SDL/build
export CMAKE_PREFIX_PATH=$HOME/.local
```

## Build, test, run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./run_game.sh
```

`ctest` runs three suites:

1. `unit_and_integration`: physics, protocol fuzzing, config, gameplay rules, bots, in-process
   client/server sync, reconnect and malformed-packet handling.
2. `shader_validation`: every GLSL file is compiled by `glslangValidator` after `#include`
   expansion. It's skipped if the tool is absent.
3. `multiprocess_multiplayer`: one dedicated server process and three headless client
   processes, with a forced disconnect/reconnect. It checks state agreement between processes.

### Data files

Executables locate `shaders/`, `maps/`, `assets/` and `config/` in this order:
`$DEADAIR_DATA`, the executable's directory, its parent, `../share/deadair`, and finally the
working directory. The run scripts set `DEADAIR_DATA` to the checkout.

### Useful developer switches

```sh
./run_game.sh --autostart=sp                         # straight into single player
./run_game.sh --connect=127.0.0.1:27960              # join on launch
./run_game.sh --screenshot_at=8 --screenshot=/tmp/a.png --quit_after=9   # automated capture
./run_game.sh --autostart=sp --debug_weapon=2 --debug_ads=1   # hold weapon 0-4 (-1: carry all), optic up (local loop only)
./run_game.sh --autostart=sp --debug_lineup=110      # character poses 110 units ahead
#   also --debug_fire=1, --debug_aim=YAW,PITCH, --debug_muzzle_at=SECONDS
SDL_VIDEODRIVER=offscreen ALSOFT_DRIVERS=null ./run_game.sh --fps_max=60 ...   # capture without a window or sound
./run_game.sh --log_debug=1 --log=/tmp/client.log
./run_server.sh --log_debug=1 --console=1
```

* **Shader hot reload.** Shaders reload automatically when a file in `shaders/` is saved
  (`r_shader_reload = 1`). F9 forces a reload.
* **Shader errors.** A compile error is shown on the HUD. The last good program stays in use.
