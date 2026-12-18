#include "client/game_app.h"

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

#include "core/fs.h"
#include "core/log.h"
#include "core/rng.h"
#include "networking/net_common.h"
#include "renderer/gl.h"
#include "utilities/png_write.h"
#include "deadair/version.h"

extern char** environ;

namespace da {

namespace {

enum Bind { B_FORWARD, B_BACK, B_LEFT, B_RIGHT, B_JUMP, B_CROUCH, B_W1, B_W2, B_W3, B_NEXTW, B_SCORES, B_CHAT, B_FIRE, B_COUNT };
const char* kBindCvars[B_COUNT] = {"bind_forward", "bind_back",   "bind_left",   "bind_right", "bind_jump",
                                   "bind_crouch",  "bind_weapon1", "bind_weapon2", "bind_weapon3", "bind_nextweapon",
                                   "bind_scores",  "bind_chat",   "bind_fire"};
const char* kBindDefaults[B_COUNT] = {"W", "S", "A", "D", "Space", "Left Ctrl", "1", "2", "3", "Q", "Tab", "T", ""};
const char* kBindLabels[B_COUNT] = {"FORWARD", "BACK", "STRAFE LEFT", "STRAFE RIGHT", "JUMP", "CROUCH", "NOISE CARBINE",
                                    "SIGNAL MORTAR", "BROADCAST RIFLE", "NEXT WEAPON", "ROSTER", "CHAT", "FIRE (KEY)"};

// Surreal loading-screen copy. Original text.
const char* kStandBy[] = {
    "PLEASE STAND BY. YOUR PARTICIPATION HAS BEEN SCHEDULED.",
    "THE STUDIO IS BEING FLOODED WITH LIGHT. THIS IS NORMAL.",
    "DO NOT LOOK DIRECTLY AT THE CEILING PANELS.",
    "SUBLEVEL 9 THANKS YOU FOR YOUR CONTINUED ATTENDANCE.",
    "THE AUDIENCE IS ASLEEP. PERFORM ANYWAY.",
    "YOUR DESK HAS BEEN REASSIGNED TO THE ARENA.",
    "ALL CONTESTANTS ARE EQUAL. SOME ARE LOUDER.",
    "SIGNAL STRENGTH IS A STATE OF MIND.",
    "IF YOU CAN HEAR THE HUM, THE HUM CAN HEAR YOU.",
    "REMAIN SEATED UNTIL YOU ARE TOLD TO RUN.",
};

std::vector<std::string> listMaps() {
    std::vector<std::string> out;
    for (std::string f : fsListDir(fsDataPath("maps"), ".dam")) out.push_back(f.substr(0, f.size() - 4));
    if (out.empty()) out.push_back("sublevel9");
    return out;
}

void defaults(Config& c) {
    auto def = [&](const char* k, const char* v) {
        if (!c.has(k)) c.set(k, v);
    };
    def("cl_name", "VIEWER");
    def("cl_sensitivity", "2.2");
    def("cl_invert", "0");
    def("cl_fov", "100");
    def("cl_crosshair", "1");
    def("cl_bob", "1");
    def("cl_roll", "1");
    def("cl_drawgun", "1");
    def("cl_netgraph", "1");
    def("cl_interp", "100");
    def("cl_last_address", "127.0.0.1:27960");
    def("cl_favorites", "");
    def("r_resolution", "1280x720");
    def("r_fullscreen", "0");
    def("r_vsync", "1");
    def("fps_max", "144");
    def("r_scale", "0.5");
    def("r_quality", "1");
    def("r_nearest", "1");
    def("r_affine", "1");
    def("r_vertex_snap", "1");
    def("r_exposure", "1.0");
    def("r_shader_reload", "1");
    def("fx_grade", "1");
    def("fx_grade_strength", "1.0");
    def("fx_chroma", "1");
    def("fx_chroma_amount", "0.5");
    def("fx_vhs", "1");
    def("fx_vhs_amount", "0.5");
    def("fx_noise", "1");
    def("fx_noise_amount", "0.4");
    def("fx_distortion", "1");
    def("fx_distortion_amount", "0.35");
    def("fx_persistence", "1");
    def("fx_persistence_amount", "0.3");
    def("fx_crt", "1");
    def("fx_scanlines", "0.45");
    def("fx_curvature", "1");
    def("fx_interlace", "1");
    def("fx_vignette", "0.5");
    def("snd_master", "0.8");
    def("snd_sfx", "1.0");
    def("snd_ambience", "0.7");
    def("snd_ui", "0.8");
    def("sp_bots", "3");
    def("sp_skill", "2");
    def("sp_timelimit", "10");
    def("sp_fraglimit", "20");
    def("sp_map", "sublevel9");
    def("host_name", "DEAD AIR LISTENING POST");
    def("host_port", "27960");
    def("host_maxplayers", "8");
    def("host_bots", "2");
    def("host_skill", "3");
    def("host_timelimit", "10");
    def("host_fraglimit", "30");
    def("host_map", "sublevel9");
    for (int b = 0; b < B_COUNT; ++b) def(kBindCvars[b], kBindDefaults[b]);
}

std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        std::string t = trim(s.substr(a, b - a));
        if (!t.empty()) out.push_back(t);
        a = b + 1;
    }
    return out;
}

}  // namespace

GameApp::GameApp() = default;
GameApp::~GameApp() { shutdown(); }

// ------------------------------------------------------------------------------------ setup

void GameApp::loadConfig(int argc, char** argv) {
    // shipped defaults, then the user's saved settings, then the command line
    cfg_.loadFile(fsDataPath("config/client.cfg"));
    cfg_.loadFile(fsUserDir() + "/client.cfg");
    fileCfg_ = cfg_;
    argCfg_.applyArgs(argc, argv);
    cfg_.applyArgs(argc, argv);
    defaults(cfg_);
}

void GameApp::saveConfig() {
    Config out;
    for (const auto& [k, v] : cfg_.all()) {
        // launch-only / automation arguments are never persisted
        static const char* kTransient[] = {"autostart", "connect", "screenshot", "screenshot_at", "quit_after", "log", "log_debug", "data", "config"};
        if (std::find(std::begin(kTransient), std::end(kTransient), k) != std::end(kTransient)) continue;
        // a command-line override that was not changed in the menus applies to this run only
        if (argCfg_.has(k) && argCfg_.getString(k) == v) {
            if (fileCfg_.has(k)) out.set(k, fileCfg_.getString(k));
            continue;
        }
        out.set(k, v);
    }
    if (!out.saveFile(fsUserDir() + "/client.cfg")) LOGW("could not save %s/client.cfg", fsUserDir().c_str());
}

bool GameApp::createWindow() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    int w = 1280, h = 720;
    std::sscanf(cfg_.getString("r_resolution").c_str(), "%dx%d", &w, &h);
    w = std::clamp(w, 320, 7680);
    h = std::clamp(h, 240, 4320);
    window_ = SDL_CreateWindow("DEAD AIR", w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        bootError_ = std::string("window creation failed: ") + SDL_GetError();
        return false;
    }
    gl_ = SDL_GL_CreateContext(window_);
    if (!gl_) {
        bootError_ = std::string("OpenGL 3.3 core context unavailable: ") + SDL_GetError();
        return false;
    }
    SDL_GL_MakeCurrent(window_, gl_);
    const char* missing = nullptr;
    if (!gl::load([](const char* n) { return (void*)SDL_GL_GetProcAddress(n); }, &missing)) {
        bootError_ = std::string("missing OpenGL entry point: ") + (missing ? missing : "?");
        return false;
    }
    SDL_GetWindowSizeInPixels(window_, &winW_, &winH_);
    return true;
}

void GameApp::applyVideo() {
    if (!window_) return;
    int mode = cfg_.getInt("r_fullscreen", 0);
    if (mode == 0) {
        SDL_SetWindowFullscreen(window_, false);
        int w = 1280, h = 720;
        std::sscanf(cfg_.getString("r_resolution").c_str(), "%dx%d", &w, &h);
        SDL_SetWindowSize(window_, std::clamp(w, 320, 7680), std::clamp(h, 240, 4320));
    } else if (mode == 1) {
        SDL_SetWindowFullscreenMode(window_, nullptr);  // borderless desktop
        SDL_SetWindowFullscreen(window_, true);
    } else {
        int w = 1280, h = 720;
        std::sscanf(cfg_.getString("r_resolution").c_str(), "%dx%d", &w, &h);
        SDL_DisplayMode dm;
        if (SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(window_), w, h, 0.0f, true, &dm))
            SDL_SetWindowFullscreenMode(window_, &dm);
        SDL_SetWindowFullscreen(window_, true);
    }
    int vs = cfg_.getInt("r_vsync", 1);
    if (vs == 2 && !SDL_GL_SetSwapInterval(-1)) vs = 1;  // adaptive if available
    if (vs != 2) SDL_GL_SetSwapInterval(vs ? 1 : 0);
}

void GameApp::applyAll() {
    renderer_.applyConfig(cfg_);
    audio_.master = clampf(cfg_.getFloat("snd_master", 0.8f), 0, 1);
    audio_.bus[(int)AudioBus::Sfx] = clampf(cfg_.getFloat("snd_sfx", 1.0f), 0, 1);
    audio_.bus[(int)AudioBus::Ambience] = clampf(cfg_.getFloat("snd_ambience", 0.7f), 0, 1);
    audio_.bus[(int)AudioBus::Ui] = clampf(cfg_.getFloat("snd_ui", 0.8f), 0, 1);
    audio_.update();
    session_.interpMs = clampf(cfg_.getFloat("cl_interp", 100.0f), 50.0f, 300.0f);
    for (int b = 0; b < B_COUNT; ++b) {
        std::string k = cfg_.getString(kBindCvars[b]);
        binds_[b] = k.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(k.c_str());
    }
}

bool GameApp::init(int argc, char** argv) {
    fsInit(argv[0]);
    logSetTag("client");
    LOGI("DEAD AIR %s \"%s\"", DEADAIR_VERSION_STRING, DEADAIR_CODENAME);
    loadConfig(argc, argv);
    if (!cfg_.getString("log").empty()) logSetFile(cfg_.getString("log"));
    if (cfg_.getBool("log_debug")) logSetLevel(LogLevel::Debug);

    autoShotAt_ = cfg_.getFloat("screenshot_at", -1);
    autoShotPath_ = cfg_.getString("screenshot", "");
    autoQuitAt_ = cfg_.getFloat("quit_after", -1);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        LOGE("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    if (!createWindow()) {
        LOGE("%s", bootError_.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DEAD AIR", bootError_.c_str(), window_);
        return false;
    }
    if (!renderer_.init(winW_, winH_)) {
        // keep going: the HUD shows the shader fault and F9 reloads after fixing the file
        LOGE("renderer started with shader errors");
    }
    if (!ui_.init(fsDataPath("assets/fonts/DejaVuSansMono-Bold.ttf"))) {
        bootError_ = "font missing (assets/fonts/DejaVuSansMono-Bold.ttf)";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DEAD AIR", bootError_.c_str(), window_);
        return false;
    }
    audio_.init();
    view_.init(&renderer_, &audio_, &cfg_);
    menu_.sound.move = [this] { audio_.play2D(SND_UI_MOVE, 0.6f, 1.0f, AudioBus::Ui); };
    menu_.sound.select = [this] { audio_.play2D(SND_UI_SELECT, 0.7f, 1.0f, AudioBus::Ui); };
    menu_.sound.back = [this] { audio_.play2D(SND_UI_BACK, 0.7f, 1.0f, AudioBus::Ui); };
    applyAll();
    applyVideo();

    // attract-mode backdrop: the menu floats over a slow tour of the default arena
    renderLoading("WARMING UP THE TRANSMITTER", "BAKING VERTEX LIGHT", 0.3f);
    std::string err;
    attractMap_ = loadMap(cfg_.getString("sp_map", "sublevel9"), err);
    if (!attractMap_) attractMap_ = loadMap("sublevel9", err);
    if (attractMap_) {
        renderer_.setMap(attractMap_);
        view_.onMapLoaded(*attractMap_);
    } else {
        LOGW("attract map failed: %s", err.c_str());
    }
    state_ = AppState::Boot;
    bootTime_ = 0;

    std::string autostart = cfg_.getString("autostart");
    if (autostart == "sp") startSinglePlayer();
    else if (autostart == "host") startHost();
    else if (!cfg_.getString("connect").empty()) joinAddress(cfg_.getString("connect"));
    return true;
}

void GameApp::shutdown() {
    if (!window_ && !gl_) return;
    saveConfig();
    session_.disconnect();
    stopLocalServer();
    view_.stopAmbience();
    browser_.close();
    ui_.destroy();
    renderer_.shutdown();
    audio_.shutdown();
    if (gl_) SDL_GL_DestroyContext(gl_);
    if (window_) SDL_DestroyWindow(window_);
    gl_ = nullptr;
    window_ = nullptr;
    SDL_Quit();
}

int GameApp::run(int argc, char** argv) {
    if (!init(argc, argv)) {
        shutdown();
        return 1;
    }
    uint64_t last = SDL_GetTicksNS(), runStart = last;
    uint64_t frames = 0;
    while (running_) {
        ++frames;
        uint64_t start = SDL_GetTicksNS();
        double dt = (double)(start - last) / 1e9;
        last = start;
        dt = std::min(dt, 0.1);
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        frame(dt);

        // frame limiter (independent of vsync); throttled hard when unfocused
        int cap = cfg_.getInt("fps_max", 144);
        if (!focused_ && state_ != AppState::InGame) cap = 30;
        if (cap > 0) {
            uint64_t target = 1000000000ull / (uint64_t)std::clamp(cap, 15, 1000);
            uint64_t spent = SDL_GetTicksNS() - start;
            if (spent < target) SDL_DelayPrecise(target - spent);
        }
    }
    double secs = (double)(SDL_GetTicksNS() - runStart) / 1e9;
    LOGI("session: %llu frames in %.1f s (avg %.1f fps)", (unsigned long long)frames, secs, frames / std::max(secs, 1e-3));
    shutdown();
    return 0;
}

// ------------------------------------------------------------------------------------ input

void GameApp::updateMouseCapture() {
    bool capture = state_ == AppState::InGame && !menuOpen_ && !chatting_ && focused_;
    SDL_SetWindowRelativeMouseMode(window_, capture);
}

void GameApp::handleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_QUIT: running_ = false; break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            winW_ = e.window.data1;
            winH_ = e.window.data2;
            renderer_.resize(winW_, winH_);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            focused_ = false;
            updateMouseCapture();
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            focused_ = true;
            updateMouseCapture();
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            LOGD("key %s %s%s", SDL_GetScancodeName(e.key.scancode), e.type == SDL_EVENT_KEY_DOWN ? "down" : "up", e.key.repeat ? " (repeat)" : "");
            handleKey(e.key.scancode, e.type == SDL_EVENT_KEY_DOWN, e.key.repeat);
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (chatting_) {
                for (const char* c = e.text.text; *c; ++c)
                    if ((unsigned char)*c >= 32 && (unsigned char)*c < 127 && chatBuf_.size() < 100) chatBuf_ += *c;
            } else if (menuOpen_) {
                menu_.textInput(e.text.text);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (menuOpen_) {
                menu_.mouseMove(e.motion.x * winW_ / std::max(1.0f, (float)winW_), e.motion.y);
            } else if (state_ == AppState::InGame && !chatting_) {
                float sens = cfg_.getFloat("cl_sensitivity", 2.2f) * 0.022f;
                yaw_ = angleNormalize180(yaw_ + e.motion.xrel * sens);
                pitch_ -= e.motion.yrel * sens * (cfg_.getBool("cl_invert") ? -1.0f : 1.0f);
                pitch_ = clampf(pitch_, -89.0f, 89.0f);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (menuOpen_) {
                // mouse coords are in window points; UI is in pixels
                int ww, wh;
                SDL_GetWindowSize(window_, &ww, &wh);
                float sx = (float)winW_ / std::max(1, ww), sy = (float)winH_ / std::max(1, wh);
                menu_.mouseClick(e.button.x * sx, e.button.y * sy, e.button.button == SDL_BUTTON_RIGHT);
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (menuOpen_) {
                menu_.wheel(e.wheel.y > 0 ? 1 : (e.wheel.y < 0 ? -1 : 0));
            } else if (state_ == AppState::InGame) {
                uint8_t mask = session_.lastSnapshot().weaponMask;
                int dir = e.wheel.y > 0 ? -1 : 1;
                for (int i = 1; i <= WP_COUNT; ++i) {
                    int w = ((wishWeapon_ + dir * i) % WP_COUNT + WP_COUNT) % WP_COUNT;
                    if (mask & (1 << w)) {
                        wishWeapon_ = w;
                        break;
                    }
                }
            }
            break;
        default: break;
    }
}

void GameApp::handleKey(SDL_Scancode sc, bool down, bool repeat) {
    // global keys
    if (down && !repeat) {
        if (sc == SDL_SCANCODE_F11) {
            cfg_.setInt("r_fullscreen", cfg_.getInt("r_fullscreen") ? 0 : 1);
            applyVideo();
            return;
        }
        if (sc == SDL_SCANCODE_F12) {
            screenshot();
            return;
        }
        if (sc == SDL_SCANCODE_F9) {
            int n = renderer_.shaders.reloadAll();
            view_.addChat("*** SHADERS RELOADED: " + std::to_string(n) + (renderer_.shaders.lastError().empty() ? "" : " (ERRORS)"));
            return;
        }
    }
    if (state_ == AppState::Boot) {
        if (down && !repeat) {
            LOGD("boot skipped by key %s", SDL_GetScancodeName(sc));
            state_ = AppState::Menu;
            openMainMenu();
        }
        return;
    }
    if (chatting_) {
        if (!down) return;
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
            if (!chatBuf_.empty()) session_.sendChat(chatBuf_);
            chatBuf_.clear();
            chatting_ = false;
            SDL_StopTextInput(window_);
        } else if (sc == SDL_SCANCODE_ESCAPE) {
            chatBuf_.clear();
            chatting_ = false;
            SDL_StopTextInput(window_);
        } else if (sc == SDL_SCANCODE_BACKSPACE && !chatBuf_.empty()) {
            chatBuf_.pop_back();
        }
        updateMouseCapture();
        return;
    }
    if (menuOpen_) {
        if (!down) return;
        bool wasEditing = menu_.editing();
        switch (sc) {
            case SDL_SCANCODE_UP: menu_.keyUp(); break;
            case SDL_SCANCODE_DOWN: menu_.keyDown(); break;
            case SDL_SCANCODE_LEFT: menu_.keyLeft(); break;
            case SDL_SCANCODE_RIGHT: menu_.keyRight(); break;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER: menu_.keyEnter(); break;
            case SDL_SCANCODE_BACKSPACE: menu_.keyBackspace(); break;
            case SDL_SCANCODE_ESCAPE:
                if (!repeat) {
                    if (!wasEditing && state_ == AppState::InGame && menu_.depth() <= 1) closeMenu();
                    else menu_.keyBack();
                }
                break;
            default:
                if (!wasEditing) {
                    if (sc == SDL_SCANCODE_W) menu_.keyUp();
                    if (sc == SDL_SCANCODE_S) menu_.keyDown();
                    if (sc == SDL_SCANCODE_A) menu_.keyLeft();
                    if (sc == SDL_SCANCODE_D) menu_.keyRight();
                }
                break;
        }
        if (menu_.editing() != wasEditing) {
            if (menu_.editing()) SDL_StartTextInput(window_);
            else SDL_StopTextInput(window_);
        }
        return;
    }
    if (state_ == AppState::InGame || state_ == AppState::Connecting || state_ == AppState::Loading) {
        if (down && !repeat && sc == SDL_SCANCODE_ESCAPE) {
            openInGameMenu();
            return;
        }
        if (state_ != AppState::InGame) return;
        if (sc == binds_[B_SCORES]) showScores_ = down;
        if (!down || repeat) return;
        uint8_t mask = session_.lastSnapshot().weaponMask;
        if (sc == binds_[B_W1]) wishWeapon_ = WP_NOISE;
        if (sc == binds_[B_W2] && (mask & (1 << WP_LAUNCHER))) wishWeapon_ = WP_LAUNCHER;
        if (sc == binds_[B_W3] && (mask & (1 << WP_RIFLE))) wishWeapon_ = WP_RIFLE;
        if (sc == binds_[B_NEXTW]) {
            for (int i = 1; i <= WP_COUNT; ++i) {
                int w = (wishWeapon_ + i) % WP_COUNT;
                if (mask & (1 << w)) {
                    wishWeapon_ = w;
                    break;
                }
            }
        }
        if (sc == binds_[B_CHAT] && kind_ != SessionKind::SinglePlayer) {
            chatting_ = true;
            chatBuf_.clear();
            SDL_StartTextInput(window_);
            updateMouseCapture();
        }
    } else if (state_ == AppState::Menu && down && !repeat && sc == SDL_SCANCODE_ESCAPE && !menuOpen_) {
        openMainMenu();
    }
}

InputSample GameApp::gatherInput() {
    InputSample in;
    in.yaw = yaw_;
    in.pitch = pitch_;
    in.weapon = (uint8_t)wishWeapon_;
    if (state_ != AppState::InGame || menuOpen_ || chatting_ || !focused_) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    auto held = [&](Bind b) { return binds_[b] != SDL_SCANCODE_UNKNOWN && k[binds_[b]]; };
    in.forward = (held(B_FORWARD) ? 1.0f : 0.0f) - (held(B_BACK) ? 1.0f : 0.0f);
    in.right = (held(B_RIGHT) ? 1.0f : 0.0f) - (held(B_LEFT) ? 1.0f : 0.0f);
    if (held(B_JUMP)) in.buttons |= BTN_JUMP;
    if (held(B_CROUCH)) in.buttons |= BTN_CROUCH;
    SDL_MouseButtonFlags mb = SDL_GetMouseState(nullptr, nullptr);
    if ((mb & SDL_BUTTON_LMASK) || held(B_FIRE)) in.buttons |= BTN_ATTACK;
    if (mb & SDL_BUTTON_RMASK) in.buttons |= BTN_JUMP;  // classic right-click jump
    return in;
}

// ------------------------------------------------------------------------------------ sessions

void GameApp::setStatus(const std::string& s) {
    menu_.statusLine = s;
    menu_.statusAge = 0;
    LOGI("%s", s.c_str());
}

void GameApp::stopLocalServer() {
    if (localServer_) {
        localServer_->stop();
        localServer_.reset();
    }
    if (hostPid_ > 0) {
        kill(hostPid_, SIGTERM);
        int status = 0;
        for (int i = 0; i < 40; ++i) {  // up to 2 s for a clean shutdown
            if (waitpid(hostPid_, &status, WNOHANG) == hostPid_) {
                hostPid_ = -1;
                break;
            }
            SDL_Delay(50);
        }
        if (hostPid_ > 0) {
            kill(hostPid_, SIGKILL);
            waitpid(hostPid_, &status, 0);
        }
        hostPid_ = -1;
    }
}

void GameApp::endSession(const std::string& reason) {
    session_.disconnect();
    stopLocalServer();
    kind_ = SessionKind::None;
    waitingForHost_ = false;
    state_ = AppState::Menu;
    chatting_ = false;
    showScores_ = false;
    view_.reset();
    if (attractMap_ && renderer_.map() != attractMap_.get()) {
        renderLoading("RETURNING TO THE LOBBY", "PLEASE REMAIN SEATED", 0.6f);
        renderer_.setMap(attractMap_);
        view_.onMapLoaded(*attractMap_);
    }
    activeMap_ = attractMap_;
    openMainMenu();
    if (!reason.empty()) setStatus(reason);
    updateMouseCapture();
}

void GameApp::beginConnect(const std::string& host, uint16_t port) {
    std::string err;
    view_.reset();
    std::string name = sanitizeName(cfg_.getString("cl_name", "VIEWER"));
    if (name.empty()) name = "VIEWER";
    session_.timeoutSec = kind_ == SessionKind::SinglePlayer ? 10.0f : 3.0f;
    if (!session_.connect(host, port, name, err)) {
        endSession("CONNECTION FAILED: " + err);
        return;
    }
    state_ = AppState::Connecting;
    connectingFor_ = 0;
    menuOpen_ = false;
    menu_.clear();
    yaw_ = pitch_ = 0;
    wishWeapon_ = 0;
    updateMouseCapture();
}

void GameApp::startSinglePlayer() {
    endSession("");
    ServerConfig sc;
    sc.name = "LOCAL LOOP";
    sc.bindAddress = "127.0.0.1";
    sc.maxPlayers = 8;
    sc.bots = std::clamp(cfg_.getInt("sp_bots", 3), 1, 7);
    sc.botSkill = std::clamp(cfg_.getInt("sp_skill", 2), 1, 5);
    sc.timeLimitSec = std::clamp(cfg_.getInt("sp_timelimit", 10), 0, 60) * 60;
    sc.fragLimit = std::clamp(cfg_.getInt("sp_fraglimit", 20), 0, 200);
    sc.map = cfg_.getString("sp_map", "sublevel9");
    sc.allowClientRestart = true;
    sc.allowPause = true;
    renderLoading("TUNING TO THE LOCAL LOOP", "MAPPING CORRIDORS FOR THE MACHINES", 0.5f);
    // pick a free loopback port
    localServer_ = std::make_unique<Server>();
    std::string err;
    bool ok = false;
    for (uint16_t p = 27990; p < 28010 && !ok; ++p) {
        sc.port = p;
        ok = localServer_->start(sc, err);
    }
    if (!ok) {
        localServer_.reset();
        endSession("LOCAL SERVER FAILED: " + err);
        return;
    }
    kind_ = SessionKind::SinglePlayer;
    beginConnect("127.0.0.1", sc.port);
}

void GameApp::startHost() {
    endSession("");
    std::string exe = fsExeDir() + "/deadair_server";
    if (!fsExists(exe)) {
        endSession("CANNOT FIND deadair_server NEXT TO THE CLIENT");
        return;
    }
    hostPort_ = (uint16_t)std::clamp(cfg_.getInt("host_port", 27960), 1024, 65535);
    std::vector<std::string> args = {exe,
                                     "--sv_name=" + cfg_.getString("host_name"),
                                     "--sv_port=" + std::to_string(hostPort_),
                                     "--sv_maxplayers=" + std::to_string(std::clamp(cfg_.getInt("host_maxplayers", 8), 2, kMaxPlayers)),
                                     "--sv_bots=" + std::to_string(std::clamp(cfg_.getInt("host_bots", 2), 0, 15)),
                                     "--sv_botskill=" + std::to_string(std::clamp(cfg_.getInt("host_skill", 3), 1, 5)),
                                     "--sv_timelimit=" + std::to_string(std::clamp(cfg_.getInt("host_timelimit", 10), 0, 120) * 60),
                                     "--sv_fraglimit=" + std::to_string(std::clamp(cfg_.getInt("host_fraglimit", 30), 0, 500)),
                                     "--sv_map=" + cfg_.getString("host_map", "sublevel9")};
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    std::string logPath = fsUserDir() + "/hosted_server.out";
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, STDOUT_FILENO, STDERR_FILENO);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, exe.c_str(), &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) {
        endSession("FAILED TO LAUNCH SERVER PROCESS");
        return;
    }
    hostPid_ = pid;
    kind_ = SessionKind::Hosted;
    hostWait_ = 0;
    waitingForHost_ = true;
    state_ = AppState::Loading;  // wait until the server answers a browser query
    menuOpen_ = false;
    menu_.clear();
    browser_.open();
    browser_.refresh({"127.0.0.1:" + std::to_string(hostPort_)}, hostPort_, 1);
    LOGI("hosting: spawned dedicated server pid %d on port %u", (int)pid, hostPort_);
}

void GameApp::joinAddress(const std::string& addr) {
    std::string host;
    uint16_t port = 0;
    if (!parseHostPort(addr, host, port, kDefaultPort)) {
        setStatus("INVALID ADDRESS: " + addr);
        return;
    }
    endSession("");
    cfg_.set("cl_last_address", addr);
    kind_ = SessionKind::Joined;
    beginConnect(host, port);
}

void GameApp::updateSession(double dt) {
    if (localServer_) localServer_->update(dt);
    if (kind_ == SessionKind::Hosted && waitingForHost_) {
        hostWait_ += dt;
        int status = 0;
        if (hostPid_ > 0 && waitpid(hostPid_, &status, WNOHANG) == hostPid_) {
            hostPid_ = -1;
            endSession("SERVER PROCESS EXITED (PORT IN USE?) - SEE " + fsUserDir() + "/hosted_server.out");
            return;
        }
        browser_.update();
        bool up = false;
        for (const BrowserEntry& e : browser_.entries())
            if (e.responded && e.port == hostPort_) up = true;
        if (up) {
            waitingForHost_ = false;
            beginConnect("127.0.0.1", hostPort_);
        } else if (browser_.sinceRefresh() > 0.3) {
            browser_.refresh({"127.0.0.1:" + std::to_string(hostPort_)}, hostPort_, 1);
        }
        if (hostWait_ > 20) endSession("SERVER PROCESS DID NOT RESPOND");
        return;
    }
    if (kind_ == SessionKind::None) return;

    session_.frozen = kind_ == SessionKind::SinglePlayer && menuOpen_;
    session_.update(dt, gatherInput());

    switch (session_.state()) {
        case ConnState::Rejected: endSession("REJECTED: " + session_.statusMessage()); return;
        case ConnState::Disconnected:
            endSession(session_.statusMessage().empty() ? "DISCONNECTED" : session_.statusMessage());
            return;
        default: break;
    }
    // map arrival / change
    auto map = session_.map();
    if (map && map != activeMap_) {
        state_ = AppState::Loading;
        renderLoading("RECEIVING PROGRAM: " + map->name, kStandBy[hash32((uint32_t)time_) % 10], 0.8f);
        renderer_.setMap(map);
        view_.onMapLoaded(*map);
        activeMap_ = map;
    }
    if (session_.inGame()) {
        if (state_ != AppState::InGame) {
            state_ = AppState::InGame;
            updateMouseCapture();
        }
        if (session_.spawnedSinceLastQuery()) {
            yaw_ = session_.spawnYaw();
            pitch_ = 0;
            wishWeapon_ = session_.lastSnapshot().weapon;
        }
        // drop the wish if the weapon was lost (death)
        if (!(session_.lastSnapshot().weaponMask & (1 << wishWeapon_))) wishWeapon_ = session_.lastSnapshot().weapon;
    } else if (state_ == AppState::Connecting) {
        connectingFor_ += dt;
    }
}

// ------------------------------------------------------------------------------------ frame

void GameApp::frame(double dt) {
    time_ += dt;
    menu_.statusAge += (float)dt;
    ui_.time = (float)time_;
    fpsFrames_++;
    fpsTimer_ += dt;
    if (fpsTimer_ >= 0.5) {
        fps_ = (float)(fpsFrames_ / fpsTimer_);
        frameMs_ = (float)(fpsTimer_ * 1000.0 / fpsFrames_);
        fpsFrames_ = 0;
        fpsTimer_ = 0;
    }
    updateSession(dt);
    audio_.update();
    renderer_.updateStyles((float)time_);
    float t = (float)time_;

    if (state_ == AppState::Boot) {
        bootTime_ += (float)dt;
        if (bootTime_ > 4.5f) {
            state_ = AppState::Menu;
            if (kind_ == SessionKind::None) openMainMenu();
        }
    }

    if (state_ == AppState::InGame) {
        renderGame(t);
    } else if (state_ == AppState::Connecting || state_ == AppState::Loading) {
        std::string title = waitingForHost_ ? "STARTING TRANSMITTER" : "ACQUIRING SIGNAL";
        std::string detail = session_.state() == ConnState::SignalLost ? session_.statusMessage() : kStandBy[(int)(time_ / 4) % 10];
        renderLoading(title, detail, std::fmod(t * 0.3f, 1.0f));
        if (connectingFor_ > 12.0) endSession("NO CARRIER: SERVER DID NOT ANSWER");
    } else {
        renderAttract(t);
    }

    if (autoShotAt_ >= 0 && !autoShotDone_ && time_ >= autoShotAt_) {
        screenshot();
        autoShotDone_ = true;
    }
    if (autoQuitAt_ >= 0 && time_ >= autoQuitAt_) running_ = false;
}

void GameApp::present(const PostFrameFx& fx) {
    renderer_.present(fx, (float)time_);
    SDL_GL_SwapWindow(window_);
}

void GameApp::renderAttract(float t) {
    // slow drift between spawn points, looking toward the next one
    SceneView v;
    v.time = t;
    if (attractMap_ && !attractMap_->spawns.empty()) {
        size_t n = attractMap_->spawns.size();
        float seg = t / 12.0f;
        size_t i = (size_t)seg % n, j = (i + 1) % n;
        float k = seg - std::floor(seg);
        k = k * k * (3 - 2 * k);
        Vec3 a = attractMap_->spawns[i].pos + Vec3{0, 70, 0}, b = attractMap_->spawns[j].pos + Vec3{0, 70, 0};
        v.cam.pos = a + (b - a) * k;
        float yawA = attractMap_->spawns[i].yaw, yawB = attractMap_->spawns[j].yaw;
        v.cam.yaw = yawA + angleNormalize180(yawB - yawA) * k + std::sin(t * 0.2f) * 20.0f;
        v.cam.pitch = -8.0f + std::sin(t * 0.13f) * 6.0f;
    }
    v.cam.fovY = Camera::vfovFromHfov43(100.0f);
    v.cam.aspect = (float)winW_ / std::max(1, winH_);
    v.drawProps = true;
    audio_.setListener(v.cam.pos, v.cam.forward(), {});
    renderer_.particles.update(1.0f / 60.0f);
    renderer_.renderScene(v);

    PostFrameFx fx;
    if (state_ == AppState::Boot) {
        fx.signalLoss = std::clamp(1.2f - bootTime_ * 0.5f, 0.0f, 1.0f);
        fx.glitch = std::clamp(1.0f - bootTime_ * 0.3f, 0.0f, 1.0f);
    } else {
        fx.glitch = std::fmod(t, 7.0f) < 0.12f ? 0.7f : 0.0f;
    }
    renderer_.beginUI(fx, t);
    ui_.begin(renderer_.post.windowWidth(), renderer_.post.windowHeight());
    float W = (float)ui_.width(), H = (float)ui_.height();
    float s = std::clamp(H / 720.0f, 0.75f, 2.2f);
    if (state_ == AppState::Boot) {
        // station ident
        ui_.rect(0, 0, W, H, {0, 0, 0, std::clamp(0.7f - bootTime_ * 0.1f, 0.2f, 0.7f)});
        ui_.text(W / 2, H * 0.34f, "DEAD AIR", 110 * s, {0.95f, 0.95f, 0.85f, 1}, TXT_CENTER | TXT_CHROMA | TXT_ITALIC, 1.1f);
        ui_.text(W / 2, H * 0.34f + 120 * s, "A CONTINUOUS BROADCAST FROM SUBLEVEL 9", 18 * s, {0.5f, 1.0f, 0.5f, 1}, TXT_CENTER);
        if (std::fmod(t, 1.0f) < 0.6f) ui_.text(W / 2, H * 0.8f, "PRESS ANY KEY", 20 * s, {1, 0.85f, 0.3f, 1}, TXT_CENTER);
    } else if (menuOpen_) {
        menu_.draw(ui_, t, false);
    }
    drawOverlayTexts(t);
    ui_.flush(renderer_.shaders);
    present(fx);
}

void GameApp::renderLoading(const std::string& title, const std::string& detail, float progress) {
    // test card: color bars, a circle grid and the station clock. Drawn entirely in the UI pass
    // so it works before any map is ready.
    renderer_.post.beginScene();
    glClearColor(0.02f, 0.02f, 0.02f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    PostFrameFx fx;
    fx.glitch = 0.3f;
    float t = (float)time_;
    renderer_.beginUI(fx, t);
    ui_.begin(renderer_.post.windowWidth(), renderer_.post.windowHeight());
    float W = (float)ui_.width(), H = (float)ui_.height();
    float s = std::clamp(H / 720.0f, 0.75f, 2.2f);
    static const Vec4 bars[] = {{0.75f, 0.75f, 0.75f, 1}, {0.75f, 0.75f, 0, 1}, {0, 0.75f, 0.75f, 1}, {0, 0.75f, 0, 1},
                                {0.75f, 0, 0.75f, 1},     {0.75f, 0, 0, 1},     {0, 0, 0.75f, 1}};
    float bw = W / 7;
    for (int i = 0; i < 7; ++i) ui_.rect(i * bw, 0, bw + 1, H * 0.62f, bars[i]);
    ui_.rect(0, H * 0.62f, W, H * 0.38f, {0.03f, 0.03f, 0.03f, 1});
    // castellations
    for (int i = 0; i < 28; ++i) ui_.rect(i * W / 28, H * 0.62f, W / 56, 14 * s, (i % 2) ? Vec4{1, 1, 1, 1} : Vec4{0, 0, 0, 1});
    // the central box
    float bx = W / 2 - 300 * s, by = H * 0.2f;
    ui_.rect(bx, by, 600 * s, 150 * s, {0, 0, 0, 0.92f});
    ui_.rectOutline(bx, by, 600 * s, 150 * s, 3, {1, 1, 1, 1});
    ui_.text(W / 2, by + 16 * s, title, 32 * s, {1, 1, 1, 1}, TXT_CENTER | TXT_CHROMA);
    ui_.text(W / 2, by + 64 * s, detail, 14 * s, {1, 0.9f, 0.3f, 1}, TXT_CENTER);
    // progress strip
    float pw = 520 * s;
    ui_.rect(W / 2 - pw / 2, by + 100 * s, pw, 16 * s, {0.15f, 0.15f, 0.15f, 1});
    ui_.rect(W / 2 - pw / 2, by + 100 * s, pw * std::clamp(progress, 0.0f, 1.0f), 16 * s, {0.4f, 1, 0.4f, 1});
    char clock[64];
    time_t now = std::time(nullptr);
    std::strftime(clock, sizeof(clock), "%H:%M:%S", std::localtime(&now));
    ui_.text(W / 2, H * 0.72f, clock, 48 * s, {0.95f, 0.95f, 0.95f, 1}, TXT_CENTER);
    ui_.text(W / 2, H * 0.72f + 60 * s, "DEAD AIR // SUBLEVEL 9 // TEST TRANSMISSION", 14 * s, {0.6f, 0.65f, 0.6f, 1}, TXT_CENTER);
    if (menuOpen_) menu_.draw(ui_, t, true);
    ui_.flush(renderer_.shaders);
    present(fx);
}

void GameApp::renderGame(float t) {
    SceneView v;
    float aspect = (float)winW_ / std::max(1, winH_);
    view_.update((float)std::min(0.1, 1.0 / std::max(1.0f, fps_ > 0 ? fps_ : 60.0f)), t, session_, yaw_, pitch_, wishWeapon_);
    view_.buildScene(v, session_, yaw_, pitch_, t, aspect);
    renderer_.renderScene(v);
    PostFrameFx fx = view_.frameFx(session_);
    renderer_.beginUI(fx, t);
    ui_.begin(renderer_.post.windowWidth(), renderer_.post.windowHeight());
    HudData h;
    view_.fillHud(h, session_, kind_ == SessionKind::SinglePlayer);
    h.fps = fps_;
    h.frameMs = frameMs_;
    h.showScores = showScores_;
    h.netGraph = cfg_.getBool("cl_netgraph", true);
    h.crosshair = cfg_.getInt("cl_crosshair", 1);
    h.chatting = chatting_;
    h.chatInput = chatBuf_;
    h.shaderError = renderer_.shaders.lastError().substr(0, 160);
    drawHud(ui_, h, t);
    if (session_.state() == ConnState::SignalLost) {
        float W = (float)ui_.width(), H = (float)ui_.height(), s = std::clamp(H / 720.0f, 0.75f, 2.2f);
        ui_.rect(0, H * 0.35f, W, 110 * s, {0, 0, 0, 0.75f});
        ui_.text(W / 2, H * 0.35f + 8 * s, "SIGNAL LOST", 56 * s, {1, 0.2f, 0.2f, 1}, TXT_CENTER | TXT_CHROMA | TXT_ITALIC);
        char buf[160];
        snprintf(buf, sizeof(buf), "%s  //  RECONNECTING %d/%d  //  ESC FOR MENU", session_.statusMessage().c_str(),
                 session_.reconnectAttempt(), session_.maxReconnectAttempts());
        ui_.text(W / 2, H * 0.35f + 76 * s, buf, 14 * s, {1, 1, 1, 1}, TXT_CENTER);
    }
    if (menuOpen_) menu_.draw(ui_, t, true);
    drawOverlayTexts(t);
    ui_.flush(renderer_.shaders);
    present(fx);
}

void GameApp::drawOverlayTexts(float t) {
    if (state_ != AppState::InGame && cfg_.getBool("cl_netgraph", true)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.0f FPS", fps_);
        ui_.text((float)ui_.width() - 10, 8, buf, 12, {0.6f, 0.65f, 0.6f, 0.8f}, TXT_RIGHT);
    }
    (void)t;
}

void GameApp::screenshot() {
    int w = winW_, h = winH_;
    std::vector<uint8_t> px((size_t)w * h * 3), flipped((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_FRONT);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glReadBuffer(GL_BACK);
    for (int y = 0; y < h; ++y) std::copy_n(&px[(size_t)(h - 1 - y) * w * 3], (size_t)w * 3, &flipped[(size_t)y * w * 3]);
    std::string path = autoShotPath_;
    if (path.empty() || autoShotDone_) {
        char name[64];
        time_t now = std::time(nullptr);
        std::strftime(name, sizeof(name), "deadair_%Y%m%d_%H%M%S.png", std::localtime(&now));
        std::string dir = fsUserDir() + "/screenshots";
        mkdir(dir.c_str(), 0755);
        path = dir + "/" + name;
    }
    if (writePng(path, w, h, 3, flipped.data())) {
        LOGI("screenshot saved: %s", path.c_str());
        view_.addChat("*** FRAME CAPTURED: " + path);
    } else {
        LOGW("screenshot failed: %s", path.c_str());
    }
}

// ------------------------------------------------------------------------------------ menus

void GameApp::openMainMenu() {
    menu_.clear();
    menu_.push(mainPage());
    menuOpen_ = true;
    updateMouseCapture();
}

void GameApp::openInGameMenu() {
    menu_.clear();
    menu_.push(inGamePage());
    menuOpen_ = true;
    if (kind_ == SessionKind::SinglePlayer) session_.sendCommand(ClientCommand::Pause);
    updateMouseCapture();
}

void GameApp::closeMenu() {
    menuOpen_ = false;
    menu_.clear();
    if (menu_.editing()) SDL_StopTextInput(window_);
    if (kind_ == SessionKind::SinglePlayer) session_.sendCommand(ClientCommand::Unpause);
    saveConfig();
    updateMouseCapture();
}

static MenuItem action(const std::string& label, std::function<void()> f, const std::string& help = "") {
    MenuItem it;
    it.kind = MenuItemKind::Action;
    it.label = label;
    it.action = std::move(f);
    it.help = help;
    return it;
}
static MenuItem toggle(const std::string& label, const std::string& cvar, std::function<void()> f, const std::string& help = "") {
    MenuItem it;
    it.kind = MenuItemKind::Toggle;
    it.label = label;
    it.cvar = cvar;
    it.onChange = std::move(f);
    it.help = help;
    return it;
}
static MenuItem slider(const std::string& label, const std::string& cvar, float mn, float mx, float step, int dec,
                       std::function<void()> f, const std::string& help = "") {
    MenuItem it;
    it.kind = MenuItemKind::Slider;
    it.label = label;
    it.cvar = cvar;
    it.minV = mn;
    it.maxV = mx;
    it.step = step;
    it.decimals = dec;
    it.onChange = std::move(f);
    it.help = help;
    return it;
}
static MenuItem choice(const std::string& label, const std::string& cvar, std::vector<std::string> labels,
                       std::vector<std::string> values, std::function<void()> f, const std::string& help = "") {
    MenuItem it;
    it.kind = MenuItemKind::Choice;
    it.label = label;
    it.cvar = cvar;
    it.choices = std::move(labels);
    it.values = std::move(values);
    it.onChange = std::move(f);
    it.help = help;
    return it;
}
static MenuItem textField(const std::string& label, const std::string& cvar, size_t maxLen, const std::string& allowed,
                          const std::string& help = "") {
    MenuItem it;
    it.kind = MenuItemKind::Text;
    it.label = label;
    it.cvar = cvar;
    it.maxLen = maxLen;
    it.allowed = allowed;
    it.help = help;
    return it;
}
static MenuItem label(const std::string& text, Vec4 c = {0, 0, 0, 0}) {
    MenuItem it;
    it.kind = MenuItemKind::Label;
    it.label = text;
    it.color = c;
    return it;
}
static MenuItem spacer() {
    MenuItem it;
    it.kind = MenuItemKind::Spacer;
    return it;
}
static std::vector<std::string> numbers(int a, int b) {
    std::vector<std::string> v;
    for (int i = a; i <= b; ++i) v.push_back(std::to_string(i));
    return v;
}

std::shared_ptr<MenuPage> GameApp::mainPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "DEAD AIR";
    p->subtitle = "A CONTINUOUS BROADCAST FROM SUBLEVEL 9. YOU ARE THE PROGRAM.";
    p->pageNumber = "P100";
    p->items = {
        action("SINGLE PLAYER", [this] { menu_.push(singlePlayerPage()); }, "PRACTICE AGAINST MACHINE CONTESTANTS"),
        action("MULTIPLAYER", [this] { menu_.push(multiplayerPage()); }, "BROWSE, JOIN OR HOST A BROADCAST"),
        action("SETTINGS", [this] { menu_.push(settingsPage()); }, "VIDEO, SIGNAL EFFECTS, AUDIO, CONTROLS"),
        spacer(),
        action("QUIT", [this] { menu_.push(confirmQuitPage()); }, "END TRANSMISSION"),
        spacer(),
        label("F9 RELOAD SHADERS  F11 FULLSCREEN  F12 CAPTURE FRAME"),
    };
    p->onBack = [] {};
    p->footer = "CH 09";
    return p;
}

std::shared_ptr<MenuPage> GameApp::confirmQuitPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "SIGN OFF?";
    p->subtitle = "THE STATION WILL CONTINUE BROADCASTING WITHOUT YOU.";
    p->pageNumber = "P199";
    p->items = {action("YES, END TRANSMISSION", [this] { running_ = false; }), action("NO, STAY TUNED", [this] { menu_.pop(); })};
    return p;
}

std::shared_ptr<MenuPage> GameApp::singlePlayerPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "LOCAL LOOP";
    p->subtitle = "YOU VERSUS THE MACHINES. NO NETWORK REQUIRED.";
    p->pageNumber = "P200";
    std::vector<std::string> skills, skillVals;
    for (int i = 1; i <= 5; ++i) {
        skills.push_back(botSkillName(i));
        skillVals.push_back(std::to_string(i));
    }
    std::vector<std::string> maps = listMaps();
    p->items = {
        action("BEGIN PROGRAM", [this] { startSinglePlayer(); }, "START THE MATCH"),
        spacer(),
        choice("MACHINE CONTESTANTS", "sp_bots", numbers(1, 7), numbers(1, 7), nullptr, "NUMBER OF BOTS"),
        choice("MACHINE TEMPERAMENT", "sp_skill", skills, skillVals, nullptr, "BOT DIFFICULTY: REACTION, AIM, MOVEMENT"),
        choice("TIME LIMIT (MIN)", "sp_timelimit", {"NONE", "5", "10", "15", "20", "30"}, {"0", "5", "10", "15", "20", "30"}, nullptr),
        choice("FRAG LIMIT", "sp_fraglimit", {"NONE", "10", "20", "30", "50"}, {"0", "10", "20", "30", "50"}, nullptr),
        choice("ARENA", "sp_map", maps, maps, nullptr),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::multiplayerPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "NETWORK";
    p->subtitle = "DEDICATED, SERVER-AUTHORITATIVE BROADCASTS OVER LAN AND INTERNET.";
    p->pageNumber = "P300";
    p->items = {
        textField("CALLSIGN", "cl_name", kMaxNameLen, "", "YOUR PLAYER NAME (ENTER TO EDIT)"),
        spacer(),
        action("SERVER BROWSER", [this] { menu_.push(browserPage()); }, "LAN DISCOVERY + FAVORITES"),
        action("JOIN BY ADDRESS", [this] { menu_.push(joinPage()); }, "CONNECT TO IP:PORT"),
        action("HOST A SERVER", [this] { menu_.push(hostPage()); }, "LAUNCH A DEDICATED SERVER ON THIS MACHINE AND JOIN IT"),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::joinPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "DIRECT LINE";
    p->subtitle = "ENTER AN ADDRESS: HOST, HOST:PORT OR IP:PORT (DEFAULT PORT 27960).";
    p->pageNumber = "P310";
    p->items = {
        textField("ADDRESS", "cl_last_address", 60, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-_[]",
                  "ENTER TO EDIT, ENTER AGAIN TO CONFIRM"),
        action("CONNECT", [this] { joinAddress(cfg_.getString("cl_last_address")); }),
        action("ADD TO FAVORITES",
               [this] {
                   std::string a = cfg_.getString("cl_last_address");
                   auto favs = splitComma(cfg_.getString("cl_favorites"));
                   if (std::find(favs.begin(), favs.end(), a) == favs.end()) favs.push_back(a);
                   std::string joined;
                   for (auto& f : favs) joined += (joined.empty() ? "" : ",") + f;
                   cfg_.set("cl_favorites", joined);
                   setStatus("FAVORITE SAVED: " + a);
               },
               "THE BROWSER QUERIES FAVORITES DIRECTLY (INTERNET SERVERS)"),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::hostPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "TRANSMITTER";
    p->subtitle = "STARTS deadair_server AS A SEPARATE PROCESS. OTHERS JOIN YOUR IP:PORT.";
    p->pageNumber = "P320";
    std::vector<std::string> skills, skillVals;
    for (int i = 1; i <= 5; ++i) {
        skills.push_back(botSkillName(i));
        skillVals.push_back(std::to_string(i));
    }
    std::vector<std::string> maps = listMaps();
    p->items = {
        action("START BROADCAST", [this] { startHost(); }),
        spacer(),
        textField("SERVER NAME", "host_name", 31, ""),
        textField("UDP PORT", "host_port", 5, "0123456789", "FORWARD THIS UDP PORT ON YOUR ROUTER FOR INTERNET PLAY"),
        choice("MAX PLAYERS", "host_maxplayers", numbers(2, 16), numbers(2, 16), nullptr),
        choice("BOTS", "host_bots", numbers(0, 8), numbers(0, 8), nullptr, "BOTS LEAVE AS HUMANS ARRIVE"),
        choice("BOT TEMPERAMENT", "host_skill", skills, skillVals, nullptr),
        choice("TIME LIMIT (MIN)", "host_timelimit", {"NONE", "5", "10", "15", "20", "30"}, {"0", "5", "10", "15", "20", "30"}, nullptr),
        choice("FRAG LIMIT", "host_fraglimit", {"NONE", "10", "20", "30", "50"}, {"0", "10", "20", "30", "50"}, nullptr),
        choice("ARENA", "host_map", maps, maps, nullptr),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::settingsPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "ADJUST YOUR SET";
    p->pageNumber = "P400";
    p->subtitle = "SETTINGS ARE SAVED TO " + fsUserDir() + "/client.cfg";
    p->items = {
        action("VIDEO", [this] { menu_.push(videoPage()); }),
        action("SIGNAL EFFECTS", [this] { menu_.push(effectsPage()); }, "CRT, VHS, NOISE, ABERRATION... EACH SEPARATELY"),
        action("AUDIO", [this] { menu_.push(audioPage()); }),
        action("CONTROLS", [this] { menu_.push(controlsPage()); }),
    };
    p->onBack = [this] {
        saveConfig();
        menu_.pop();
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::videoPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "VIDEO";
    p->pageNumber = "P410";
    auto apply = [this] { applyAll(); };
    auto applyVid = [this] { applyVideo(); };
    std::vector<std::string> res = {"640x480", "800x600", "1024x768", "1280x720", "1366x768", "1600x900", "1920x1080", "2560x1440"};
    p->items = {
        choice("RESOLUTION", "r_resolution", res, res, applyVid, "WINDOW SIZE / EXCLUSIVE FULLSCREEN MODE"),
        choice("DISPLAY MODE", "r_fullscreen", {"WINDOWED", "BORDERLESS", "EXCLUSIVE"}, {"0", "1", "2"}, applyVid),
        choice("VSYNC", "r_vsync", {"OFF", "ON", "ADAPTIVE"}, {"0", "1", "2"}, applyVid),
        choice("FRAME LIMIT", "fps_max", {"30", "60", "75", "120", "144", "240", "UNLIMITED"}, {"30", "60", "75", "120", "144", "240", "0"}, nullptr),
        slider("RENDER SCALE", "r_scale", 0.25f, 1.0f, 0.05f, 2, apply, "INTERNAL RESOLUTION. LOWER = FASTER AND CRUNCHIER"),
        toggle("PIXEL UPSCALE", "r_pixel_upscale", apply, "NEAREST-NEIGHBOUR UPSCALE OF THE INTERNAL IMAGE"),
        choice("QUALITY", "r_quality", {"LOW", "MEDIUM", "HIGH"}, {"0", "1", "2"}, apply, "LIGHTING DENSITY, PARTICLES, BLOB SHADOWS"),
        slider("EXPOSURE", "r_exposure", 0.5f, 1.8f, 0.05f, 2, apply),
        spacer(),
        toggle("NEAREST TEXTURES", "r_nearest", apply, "UNFILTERED LOW-RES TEXELS"),
        toggle("AFFINE TEXTURES", "r_affine", apply, "PERSPECTIVE-INCORRECT TEXTURE WOBBLE"),
        toggle("VERTEX SNAPPING", "r_vertex_snap", apply, "JITTERY LOW-PRECISION GEOMETRY"),
        slider("FIELD OF VIEW", "cl_fov", 70.0f, 130.0f, 5.0f, 0, nullptr, "HORIZONTAL FOV AT 4:3"),
        toggle("SHOW TELEMETRY", "cl_netgraph", nullptr, "FPS, LATENCY, BANDWIDTH, LOSS"),
        toggle("SHADER HOT RELOAD", "r_shader_reload", apply, "WATCH shaders/ FOR CHANGES"),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::effectsPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "SIGNAL EFFECTS";
    p->pageNumber = "P420";
    p->subtitle = "EVERY ARTIFACT CAN BE TUNED OR DISABLED.";
    auto apply = [this] { applyAll(); };
    p->items = {
        toggle("COLOR GRADE", "fx_grade", apply, "SICKLY SPLIT-TONE AND CRUSHED SHADOWS"),
        slider("  STRENGTH", "fx_grade_strength", 0, 1, 0.1f, 1, apply),
        toggle("CHROMATIC ABERRATION", "fx_chroma", apply),
        slider("  AMOUNT", "fx_chroma_amount", 0, 2, 0.1f, 1, apply),
        toggle("VHS CHROMA BLEED", "fx_vhs", apply),
        slider("  AMOUNT", "fx_vhs_amount", 0, 1, 0.1f, 1, apply),
        toggle("ANALOG NOISE", "fx_noise", apply),
        slider("  AMOUNT", "fx_noise_amount", 0, 1, 0.1f, 1, apply),
        toggle("SIGNAL DISTORTION", "fx_distortion", apply, "LINE JITTER AND TRACKING BAND"),
        slider("  AMOUNT", "fx_distortion_amount", 0, 1, 0.05f, 2, apply),
        toggle("FRAME PERSISTENCE", "fx_persistence", apply, "PHOSPHOR GHOSTING"),
        slider("  AMOUNT", "fx_persistence_amount", 0, 0.9f, 0.05f, 2, apply),
        toggle("CRT", "fx_crt", apply, "MASTER SWITCH FOR THE TUBE STAGE"),
        slider("  SCANLINES", "fx_scanlines", 0, 1, 0.05f, 2, apply),
        toggle("  CURVATURE", "fx_curvature", apply),
        toggle("  INTERLACING", "fx_interlace", apply),
        slider("  VIGNETTE", "fx_vignette", 0, 1, 0.1f, 1, apply),
        spacer(),
        action("ALL EFFECTS OFF (CLEAN FEED)",
               [this] {
                   for (const char* k : {"fx_grade", "fx_chroma", "fx_vhs", "fx_noise", "fx_distortion", "fx_persistence", "fx_crt"})
                       cfg_.setBool(k, false);
                   applyAll();
               }),
        action("RESTORE BROADCAST DEFAULTS",
               [this] {
                   for (const char* k : {"fx_grade", "fx_chroma", "fx_vhs", "fx_noise", "fx_distortion", "fx_persistence", "fx_crt",
                                         "fx_curvature", "fx_interlace"})
                       cfg_.setBool(k, true);
                   applyAll();
               }),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::audioPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "AUDIO";
    p->pageNumber = "P430";
    p->subtitle = audio_.available() ? "OPENAL SOFT // ALL SOUNDS SYNTHESIZED AT STARTUP" : "NO AUDIO DEVICE: RUNNING SILENT";
    auto apply = [this] {
        applyAll();
        audio_.play2D(SND_UI_SELECT, 0.7f, 1.0f, AudioBus::Ui);
    };
    p->items = {
        slider("MASTER", "snd_master", 0, 1, 0.05f, 2, apply),
        slider("EFFECTS", "snd_sfx", 0, 1, 0.05f, 2, apply),
        slider("AMBIENCE", "snd_ambience", 0, 1, 0.05f, 2, apply, "FLUORESCENT HUM, FACILITY DRONE"),
        slider("INTERFACE", "snd_ui", 0, 1, 0.05f, 2, apply),
    };
    return p;
}

std::shared_ptr<MenuPage> GameApp::controlsPage() {
    auto p = std::make_shared<MenuPage>();
    p->title = "CONTROLS";
    p->pageNumber = "P440";
    p->subtitle = "KEY NAMES USE SDL SCANCODE NAMES (E.G. 'W', 'SPACE', 'LEFT SHIFT').";
    auto apply = [this] { applyAll(); };
    p->items = {
        slider("MOUSE SENSITIVITY", "cl_sensitivity", 0.2f, 10.0f, 0.1f, 1, nullptr),
        toggle("INVERT MOUSE", "cl_invert", nullptr),
        choice("CROSSHAIR", "cl_crosshair", {"NONE", "CROSS", "DOT", "BOX"}, {"0", "1", "2", "3"}, nullptr),
        toggle("VIEW BOB", "cl_bob", nullptr),
        toggle("SHOW WEAPON", "cl_drawgun", nullptr),
        slider("INTERP DELAY (MS)", "cl_interp", 50, 300, 10, 0, apply, "HIGHER = SMOOTHER ON BAD CONNECTIONS, MORE DELAY"),
        spacer(),
    };
    for (int b = 0; b < B_COUNT; ++b) {
        MenuItem it = textField(kBindLabels[b], kBindCvars[b], 20, "", "ENTER, TYPE THE KEY NAME, ENTER");
        it.onChange = apply;
        p->items.push_back(it);
    }
    p->items.push_back(label("MOUSE1 FIRE  MOUSE2 JUMP  WHEEL WEAPONS  HOLD JUMP TO BUNNY-HOP"));
    return p;
}

std::shared_ptr<MenuPage> GameApp::inGamePage() {
    auto p = std::make_shared<MenuPage>();
    p->title = kind_ == SessionKind::SinglePlayer ? "PAUSED" : "INTERMISSION";
    p->pageNumber = "P500";
    p->subtitle = kind_ == SessionKind::SinglePlayer ? "THE LOCAL LOOP IS FROZEN." : "THE BROADCAST CONTINUES WHILE YOU ARE IN THIS MENU.";
    p->items.push_back(action("RESUME", [this] { closeMenu(); }));
    if (kind_ == SessionKind::SinglePlayer || session_.welcome().allowRestart)
        p->items.push_back(action("RESTART MATCH", [this] {
            session_.sendCommand(ClientCommand::Restart);
            closeMenu();
        }));
    if (kind_ != SessionKind::SinglePlayer)
        p->items.push_back(action("SELF-CANCEL (RESPAWN)", [this] {
            session_.sendCommand(ClientCommand::Suicide);
            closeMenu();
        }));
    p->items.push_back(action("SETTINGS", [this] { menu_.push(settingsPage()); }));
    p->items.push_back(spacer());
    p->items.push_back(action(kind_ == SessionKind::Hosted ? "STOP BROADCAST" : "LEAVE", [this] {
        menuOpen_ = false;
        endSession("");
    }));
    p->items.push_back(action("QUIT", [this] { menu_.push(confirmQuitPage()); }));
    p->onBack = [this] { closeMenu(); };
    if (kind_ == SessionKind::Hosted) p->footer = "PORT " + std::to_string(hostPort_);
    return p;
}

}  // namespace da
