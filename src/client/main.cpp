// DEAD AIR - graphical client entry point.
//
// Usage: deadair [--key=value ...] [+key value ...]
//   --autostart=sp           jump straight into single player
//   --connect=host:port      join a server on launch
//   --screenshot_at=SECONDS --screenshot=FILE.bmp --quit_after=SECONDS   (automation)
// Any client.cfg setting can be overridden on the command line, e.g. --r_scale=0.5.
#include "client/game_app.h"

#include <SDL3/SDL_main.h>  // provides WinMain on Windows (GUI subsystem); no-op elsewhere

int main(int argc, char** argv) {
    da::GameApp app;
    return app.run(argc, argv);
}
