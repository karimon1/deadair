// DEAD AIR - client application: SDL3 window + OpenGL 3.3 core context, main loop, menus,
// single player (in-process authoritative server on loopback), hosting (spawns a dedicated
// server process), joining, server browser, settings persistence.
#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string>

#include "audio/audio.h"
#include "client/client_session.h"
#include "client/game_view.h"
#include "client/weapon_input.h"
#include "core/config.h"
#include "networking/discovery.h"
#include "renderer/renderer.h"
#include "server/server.h"
#include "ui/hud.h"
#include "ui/menu.h"
#include "ui/ui_draw.h"
#include "utilities/process.h"

namespace da {

enum class AppState { Boot, Menu, Connecting, Loading, InGame };
enum class SessionKind { None, SinglePlayer, Hosted, Joined };

class GameApp {
public:
    GameApp();
    ~GameApp();
    int run(int argc, char** argv);

private:
    bool init(int argc, char** argv);
    void shutdown();
    void loadConfig(int argc, char** argv);
    void saveConfig();
    bool createWindow();
    void applyVideo();
    void applyAll();

    void frame(double dt);
    void handleEvent(const SDL_Event& e);
    void handleKey(SDL_Scancode sc, bool down, bool repeat);
    InputSample gatherInput();
    bool bindingDown(int binding) const;
    bool acceptsInput() const { return state_ == AppState::InGame && !menuOpen_ && !chatting_ && focused_; }
    bool adsHeld() const;
    bool fireHeld() const;
    void selectWeapon(int w);
    void pressGameBind(int code);
    void onWheel(const SDL_MouseWheelEvent& e);
    void openGamepad(SDL_JoystickID id);
    void updateMouseCapture();

    // sessions
    void startSinglePlayer();
    void startHost();
    void joinAddress(const std::string& addr);
    void beginConnect(const std::string& host, uint16_t port);
    void endSession(const std::string& reason);
    void stopLocalServer();
    void updateSession(double dt);

    // rendering
    void renderAttract(float t);
    void renderGame(float t);
    void renderLoading(const std::string& title, const std::string& detail, float progress);
    void drawOverlayTexts(float t);
    void present(const PostFrameFx& fx);
    void screenshot();

    // menus
    void openMainMenu();
    void openInGameMenu();
    void closeMenu();
    std::shared_ptr<MenuPage> mainPage();
    std::shared_ptr<MenuPage> singlePlayerPage();
    std::shared_ptr<MenuPage> multiplayerPage();
    std::shared_ptr<MenuPage> hostPage();
    std::shared_ptr<MenuPage> joinPage();
    std::shared_ptr<MenuPage> browserPage();  // server_browser.cpp
    std::shared_ptr<MenuPage> settingsPage();
    std::shared_ptr<MenuPage> videoPage();
    std::shared_ptr<MenuPage> effectsPage();
    std::shared_ptr<MenuPage> audioPage();
    std::shared_ptr<MenuPage> controlsPage();
    std::shared_ptr<MenuPage> inGamePage();
    std::shared_ptr<MenuPage> confirmQuitPage();
    void setStatus(const std::string& s);

    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_ = nullptr;
    SDL_Gamepad* gamepad_ = nullptr;
    int winW_ = 1280, winH_ = 720;
    bool running_ = true;
    bool focused_ = true;

    Config cfg_;
    Config fileCfg_;  // values before command-line overrides (args are not persisted)
    Config argCfg_;   // the command-line overrides themselves
    Renderer renderer_;
    UIDraw ui_;
    Audio audio_;
    Menu menu_{cfg_};
    GameView view_;
    ClientSession session_;
    ServerBrowser browser_;

    AppState state_ = AppState::Boot;
    SessionKind kind_ = SessionKind::None;
    std::unique_ptr<Server> localServer_;
    ChildProcess hostProc_;
    uint16_t hostPort_ = 0;
    double hostWait_ = 0;
    bool waitingForHost_ = false;  // hosted server spawned, not answering queries yet
    std::shared_ptr<MapData> attractMap_;
    std::shared_ptr<MapData> activeMap_;
    std::string pendingHost_;
    uint16_t pendingPort_ = 0;
    double connectingFor_ = 0;

    // input / view
    float yaw_ = 0, pitch_ = 0;
    float appliedAimRecoil_ = 0;
    int wishWeapon_ = 0;
    int wheelPulse_ = 0;        // wheel direction acting as a held control...
    float wheelPulseLeft_ = 0;  // ...for this long, so that a simulation tick always sees it
    WheelNotches wheel_;
    bool chatting_ = false;
    std::string chatBuf_;
    bool showScores_ = false;
    bool menuOpen_ = false;
    int binds_[24] = {};

    // timing / stats
    double time_ = 0;
    float frameDt_ = 1.0f / 60.0f;
    double fpsTimer_ = 0;
    int fpsFrames_ = 0;
    float fps_ = 0, frameMs_ = 0;
    std::string bootError_;
    float bootTime_ = 0;

    // automation (testing / screenshots)
    double autoShotAt_ = -1, autoQuitAt_ = -1;
    double debugMuzzleAt_ = -1;
    std::string autoShotPath_;
    bool autoShotDone_ = false;
    bool debugMuzzleDone_ = false;
};

}  // namespace da
